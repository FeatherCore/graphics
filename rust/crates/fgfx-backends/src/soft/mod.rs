#![forbid(unsafe_code)]

use fgfx_core::{
    command_kind_id, AlphaMode, Backend, BarrierPlan, Blend, CacheClass, CachePolicy,
    CachePriority, Caps, Color, ColorWriteMask, Command, CompareFunc, CornerRadii, CostEstimate,
    Cull, DepthClipMode, DepthFunc, Diagnostics, DisplayList, FallbackCacheHint, FallbackKind,
    FallbackSurface, Filter, Format, FramePlan, FramePlanLimits, LightType, Material, MaterialMode,
    MaterialShading, PlanOutcomeCounts, Point, Primitive, Rect, RenderPass, RenderPassKind,
    RenderState2d, RenderState3d, SamplerState, StencilOp, StencilState, StrokeCap, StrokeJoin,
    StrokeStyle, Surface, SurfaceState, TextureWrap, TilePolicy, Transform2d, Transform3d, Vertex,
    FGFX_LAYER_STACK_MAX, FGFX_STATE_STACK_MAX,
};

const NEAR_CLIP_EPSILON: f32 = 0.000_001;
const CLIP_DISTANCE_EPSILON: f32 = 0.000_001;

#[derive(Clone, Copy, Debug)]
enum ClipPlane {
    WMin,
    Left,
    Right,
    Bottom,
    Top,
    NearZ,
    FarZ,
}

const CLIP_PLANES: [ClipPlane; 7] = [
    ClipPlane::WMin,
    ClipPlane::Left,
    ClipPlane::Right,
    ClipPlane::Bottom,
    ClipPlane::Top,
    ClipPlane::NearZ,
    ClipPlane::FarZ,
];

mod fallback;
mod frame_graph;
mod render;

#[cfg(test)]
mod generated_vector_tests;
#[cfg(test)]
mod tests;

pub use fallback::{ExecutorStats, FallbackCache, FallbackCacheEntry, PlannedRenderError};
pub use frame_graph::{
    FrameGraph, FrameGraphAccessKind, FrameGraphBarrierPlan, FrameGraphHazard,
    FrameGraphHazardKind, FrameGraphHazardReport, FrameGraphPass, FrameGraphPassCallback,
    FrameGraphPassPlan, FrameGraphPlan, FrameGraphPlanStats, FrameGraphResourceAccess,
    FrameGraphResourceTransition, FrameGraphStats, FrameTarget,
};

#[derive(Default)]
pub struct SoftBackend;

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct LayerWorkspace {
    pub byte_capacity: usize,
    pub used: usize,
    pub high_watermark: usize,
    pub overflow: bool,
}

impl LayerWorkspace {
    pub fn new(byte_capacity: usize) -> Self {
        Self {
            byte_capacity,
            used: 0,
            high_watermark: 0,
            overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.used = 0;
        self.high_watermark = 0;
        self.overflow = false;
    }

    fn reserve(&mut self, bytes: usize) -> Result<usize, &'static str> {
        let mark = self.used;
        let Some(next) = self.used.checked_add(bytes) else {
            self.overflow = true;
            return Err("layer workspace overflow");
        };
        if next > self.byte_capacity {
            self.overflow = true;
            return Err("layer workspace too small");
        }
        self.used = next;
        self.high_watermark = self.high_watermark.max(self.used);
        Ok(mark)
    }

    fn rewind(&mut self, mark: usize) {
        self.used = mark.min(self.used);
    }
}

#[derive(Clone, Copy)]
struct ClipVertex {
    x: f32,
    y: f32,
    z: f32,
    w: f32,
    u: f32,
    v: f32,
    color: Color,
    light: Color,
}

#[derive(Clone, Copy)]
struct SoftVertex {
    x: f32,
    y: f32,
    z: f32,
    z01: f32,
    inv_w: f32,
    u: f32,
    v: f32,
    color: Color,
    light: Color,
}

#[derive(Clone, Copy, Debug)]
struct SoftState {
    state: RenderState2d,
    inverse: Transform2d,
    invertible: bool,
}

impl SoftState {
    fn new(target: &Surface) -> Self {
        Self {
            state: RenderState2d {
                clip: target.bounds(),
                transform: Transform2d::identity(),
                opacity: 255,
            },
            inverse: Transform2d::identity(),
            invertible: true,
        }
    }

    fn apply(
        &mut self,
        command: &Command,
        target: &Surface,
        stack: &mut Vec<SoftState>,
    ) -> Result<(), &'static str> {
        match command {
            Command::PushState => {
                if stack.len() >= FGFX_STATE_STACK_MAX {
                    return Err("state stack overflow");
                }
                stack.push(*self);
            }
            Command::PopState => {
                let Some(restored) = stack.pop() else {
                    return Err("state stack underflow");
                };
                *self = restored;
            }
            Command::ClipRect { rect } => {
                let clip = self
                    .state
                    .transform
                    .rect_bounds(*rect)
                    .intersection(target.bounds());
                self.state.clip = self.state.clip.intersection(clip);
            }
            Command::SetTransform { transform } => {
                self.state.transform = *transform;
                self.inverse = transform.invert().unwrap_or_default();
                self.invertible = transform.invert().is_some();
            }
            Command::ConcatTransform { transform } => {
                self.state.transform = self.state.transform.multiply(*transform);
                self.inverse = self.state.transform.invert().unwrap_or_default();
                self.invertible = self.state.transform.invert().is_some();
            }
            Command::ResetTransform => {
                self.state.transform = Transform2d::identity();
                self.inverse = Transform2d::identity();
                self.invertible = true;
            }
            Command::SetOpacity { opacity } => {
                self.state.opacity = *opacity;
            }
            _ => {}
        }
        Ok(())
    }
}

fn is_state_command(command: &Command) -> bool {
    matches!(
        command,
        Command::PushState
            | Command::PopState
            | Command::ClipRect { .. }
            | Command::SetTransform { .. }
            | Command::ConcatTransform { .. }
            | Command::ResetTransform
            | Command::SetOpacity { .. }
    )
}

fn clamp_u8(value: i32) -> u8 {
    value.clamp(0, 255) as u8
}

pub fn read_pixel(surface: &Surface, x: i32, y: i32) -> Color {
    if !surface.is_valid()
        || x < 0
        || y < 0
        || x >= surface.width as i32
        || y >= surface.height as i32
    {
        return Color::default();
    }

    let bpp = surface.format.bytes_per_pixel();
    let offset = y as usize * surface.stride as usize + x as usize * bpp;
    match surface.format {
        Format::Rgba8888 => Color::rgba(
            surface.pixels[offset],
            surface.pixels[offset + 1],
            surface.pixels[offset + 2],
            surface.pixels[offset + 3],
        ),
        Format::Argb8888 => Color::rgba(
            surface.pixels[offset + 1],
            surface.pixels[offset + 2],
            surface.pixels[offset + 3],
            surface.pixels[offset],
        ),
        Format::Rgb565 => {
            let raw = surface.pixels[offset] as u16 | ((surface.pixels[offset + 1] as u16) << 8);
            Color::rgba(
                (((raw >> 11) & 0x1f) as u32 * 255 / 31) as u8,
                (((raw >> 5) & 0x3f) as u32 * 255 / 63) as u8,
                ((raw & 0x1f) as u32 * 255 / 31) as u8,
                255,
            )
        }
        Format::A8 => Color::rgba(255, 255, 255, surface.pixels[offset]),
    }
}

pub fn write_pixel_raw(surface: &mut Surface, x: i32, y: i32, color: Color) {
    if !surface.is_valid()
        || x < 0
        || y < 0
        || x >= surface.width as i32
        || y >= surface.height as i32
    {
        return;
    }

    let bpp = surface.format.bytes_per_pixel();
    let offset = y as usize * surface.stride as usize + x as usize * bpp;
    match surface.format {
        Format::Rgba8888 => {
            surface.pixels[offset] = color.r;
            surface.pixels[offset + 1] = color.g;
            surface.pixels[offset + 2] = color.b;
            surface.pixels[offset + 3] = color.a;
        }
        Format::Argb8888 => {
            surface.pixels[offset] = color.a;
            surface.pixels[offset + 1] = color.r;
            surface.pixels[offset + 2] = color.g;
            surface.pixels[offset + 3] = color.b;
        }
        Format::Rgb565 => {
            let raw = (((color.r as u16 * 31 + 127) / 255) << 11)
                | (((color.g as u16 * 63 + 127) / 255) << 5)
                | ((color.b as u16 * 31 + 127) / 255);
            surface.pixels[offset] = (raw & 0xff) as u8;
            surface.pixels[offset + 1] = (raw >> 8) as u8;
        }
        Format::A8 => {
            surface.pixels[offset] = color.a;
        }
    }
}

fn blend_pixel(src: Color, dst: Color, blend: Blend, alpha_mode: AlphaMode) -> Color {
    match blend {
        Blend::Replace => src,
        Blend::Add => Color::rgba(
            dst.r.saturating_add(src.r),
            dst.g.saturating_add(src.g),
            dst.b.saturating_add(src.b),
            dst.a.saturating_add(src.a),
        ),
        Blend::SrcOver => {
            let sa = src.a as i32;
            let inv_sa = 255 - sa;
            let (r, g, b) = if alpha_mode == AlphaMode::Premultiplied {
                (
                    src.r as i32 + (dst.r as i32 * inv_sa + 127) / 255,
                    src.g as i32 + (dst.g as i32 * inv_sa + 127) / 255,
                    src.b as i32 + (dst.b as i32 * inv_sa + 127) / 255,
                )
            } else {
                (
                    (src.r as i32 * sa + dst.r as i32 * inv_sa + 127) / 255,
                    (src.g as i32 * sa + dst.g as i32 * inv_sa + 127) / 255,
                    (src.b as i32 * sa + dst.b as i32 * inv_sa + 127) / 255,
                )
            };

            Color::rgba(
                clamp_u8(r),
                clamp_u8(g),
                clamp_u8(b),
                clamp_u8(sa + (dst.a as i32 * inv_sa + 127) / 255),
            )
        }
    }
}

fn write_pixel(
    surface: &mut Surface,
    x: i32,
    y: i32,
    color: Color,
    blend: Blend,
    alpha: AlphaMode,
) {
    if blend == Blend::Replace {
        write_pixel_raw(surface, x, y, color);
    } else {
        let dst = read_pixel(surface, x, y);
        write_pixel_raw(surface, x, y, blend_pixel(color, dst, blend, alpha));
    }
}

fn translation_transform(x: i32, y: i32) -> Transform2d {
    Transform2d {
        m00: 1 << 16,
        m01: 0,
        m02: x << 16,
        m10: 0,
        m11: 1 << 16,
        m12: y << 16,
    }
}

fn layer_bounds_for_command_state(command: &Command, target: &Surface, state: &SoftState) -> Rect {
    if let Command::BeginLayer { bounds, .. } = command {
        clip_rect_state(state.state.transform.rect_bounds(*bounds), target, state)
    } else {
        Rect::default()
    }
}

fn layer_state_prefix(state: &SoftState, bounds: Rect) -> Vec<Command> {
    let mut commands = Vec::new();
    let full = Rect::new(0, 0, bounds.w, bounds.h);
    let shifted_clip = Rect::new(
        state.state.clip.x - bounds.x,
        state.state.clip.y - bounds.y,
        state.state.clip.w,
        state.state.clip.h,
    )
    .intersection(full);
    let shifted_transform =
        translation_transform(-bounds.x, -bounds.y).multiply(state.state.transform);

    if shifted_clip != full {
        commands.push(Command::ClipRect { rect: shifted_clip });
    }
    if shifted_transform != Transform2d::identity() {
        commands.push(Command::SetTransform {
            transform: shifted_transform,
        });
    }
    if state.state.opacity != 255 {
        commands.push(Command::SetOpacity {
            opacity: state.state.opacity,
        });
    }
    commands
}

fn command_draws_pixels(command: &Command) -> bool {
    !is_state_command(command) && !matches!(command, Command::BeginLayer { .. } | Command::EndLayer)
}

fn command_list_has_draw(commands: &[Command]) -> bool {
    commands.iter().any(command_draws_pixels)
}

fn composite_layer(parent: &mut Surface, layer: &Surface, bounds: Rect, opacity: u8, blend: Blend) {
    let bounds = bounds.normalize();
    for y in 0..layer.height as i32 {
        for x in 0..layer.width as i32 {
            let mut color = read_pixel(layer, x, y);
            if opacity != 255 {
                color.a = ((color.a as u16 * opacity as u16 + 127) / 255) as u8;
            }
            if color.a == 0 && blend != Blend::Replace {
                continue;
            }
            write_pixel(
                parent,
                bounds.x + x,
                bounds.y + y,
                color,
                blend,
                AlphaMode::Straight,
            );
        }
    }
}

fn find_matching_layer_end(commands: &[Command], begin: usize) -> Result<usize, &'static str> {
    let mut depth = 0usize;
    for (index, command) in commands.iter().enumerate().skip(begin) {
        match command {
            Command::BeginLayer { .. } => {
                depth += 1;
                if depth > FGFX_LAYER_STACK_MAX {
                    return Err("layer stack overflow");
                }
            }
            Command::EndLayer => {
                if depth == 0 {
                    return Err("layer stack underflow");
                }
                depth -= 1;
                if depth == 0 {
                    return Ok(index);
                }
            }
            _ => {}
        }
    }
    Err("unclosed layer")
}

fn point_in_rect(x: i32, y: i32, rect: Rect) -> bool {
    x >= rect.x && y >= rect.y && x < rect.x + rect.w && y < rect.y + rect.h
}

fn apply_opacity(mut color: Color, opacity: u8, blend: Blend, alpha: AlphaMode) -> Color {
    if opacity == 255 {
        return color;
    }
    if blend == Blend::Add || alpha == AlphaMode::Premultiplied {
        color.r = ((color.r as u16 * opacity as u16 + 127) / 255) as u8;
        color.g = ((color.g as u16 * opacity as u16 + 127) / 255) as u8;
        color.b = ((color.b as u16 * opacity as u16 + 127) / 255) as u8;
    }
    color.a = ((color.a as u16 * opacity as u16 + 127) / 255) as u8;
    color
}

fn write_pixel_state(
    surface: &mut Surface,
    state: &SoftState,
    x: i32,
    y: i32,
    color: Color,
    blend: Blend,
    alpha: AlphaMode,
) {
    if !point_in_rect(x, y, state.state.clip) {
        return;
    }
    write_pixel(
        surface,
        x,
        y,
        apply_opacity(color, state.state.opacity, blend, alpha),
        blend,
        alpha,
    );
}

fn write_pixel_masked(
    surface: &mut Surface,
    x: i32,
    y: i32,
    color: Color,
    blend: Blend,
    mask: ColorWriteMask,
) {
    if mask == ColorWriteMask::ALL {
        write_pixel(surface, x, y, color, blend, AlphaMode::Straight);
        return;
    }

    let dst = read_pixel(surface, x, y);
    let mut out = blend_pixel(color, dst, blend, AlphaMode::Straight);
    if mask.0 & ColorWriteMask::R.0 == 0 {
        out.r = dst.r;
    }
    if mask.0 & ColorWriteMask::G.0 == 0 {
        out.g = dst.g;
    }
    if mask.0 & ColorWriteMask::B.0 == 0 {
        out.b = dst.b;
    }
    if mask.0 & ColorWriteMask::A.0 == 0 {
        out.a = dst.a;
    }
    write_pixel_raw(surface, x, y, out);
}

fn unpremul_channel(value: u8, alpha: u8) -> u8 {
    if alpha == 0 {
        return 0;
    }

    ((value as u32 * 255 + alpha as u32 / 2) / alpha as u32).min(255) as u8
}

fn unpremultiply_surface(surface: &mut Surface) {
    match surface.format {
        Format::Rgba8888 => {
            for y in 0..surface.height as usize {
                for x in 0..surface.width as usize {
                    let offset = y * surface.stride as usize + x * 4;
                    let alpha = surface.pixels[offset + 3];
                    surface.pixels[offset] = unpremul_channel(surface.pixels[offset], alpha);
                    surface.pixels[offset + 1] =
                        unpremul_channel(surface.pixels[offset + 1], alpha);
                    surface.pixels[offset + 2] =
                        unpremul_channel(surface.pixels[offset + 2], alpha);
                }
            }
        }
        Format::Argb8888 => {
            for y in 0..surface.height as usize {
                for x in 0..surface.width as usize {
                    let offset = y * surface.stride as usize + x * 4;
                    let alpha = surface.pixels[offset];
                    surface.pixels[offset + 1] =
                        unpremul_channel(surface.pixels[offset + 1], alpha);
                    surface.pixels[offset + 2] =
                        unpremul_channel(surface.pixels[offset + 2], alpha);
                    surface.pixels[offset + 3] =
                        unpremul_channel(surface.pixels[offset + 3], alpha);
                }
            }
        }
        Format::Rgb565 | Format::A8 => {}
    }
}

fn clip_rect(rect: Rect, target: &Surface) -> Rect {
    let x0 = rect.x.max(0);
    let y0 = rect.y.max(0);
    let x1 = (rect.x + rect.w).min(target.width as i32).max(x0);
    let y1 = (rect.y + rect.h).min(target.height as i32).max(y0);
    Rect {
        x: x0,
        y: y0,
        w: x1 - x0,
        h: y1 - y0,
    }
}

fn clip_rect_state(rect: Rect, target: &Surface, state: &SoftState) -> Rect {
    clip_rect(rect, target).intersection(state.state.clip)
}

fn fixed_center_x(transform: Transform2d, x: i32, y: i32) -> i64 {
    let px = ((x as i64) << 16) + 0x8000;
    let py = ((y as i64) << 16) + 0x8000;
    ((transform.m00 as i64 * px) >> 16) + ((transform.m01 as i64 * py) >> 16) + transform.m02 as i64
}

fn fixed_center_y(transform: Transform2d, x: i32, y: i32) -> i64 {
    let px = ((x as i64) << 16) + 0x8000;
    let py = ((y as i64) << 16) + 0x8000;
    ((transform.m10 as i64 * px) >> 16) + ((transform.m11 as i64 * py) >> 16) + transform.m12 as i64
}

fn fixed_center_to_pixel(value: i64) -> i32 {
    ((value - 0x8000) >> 16) as i32
}

fn fill_rect_state(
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

fn clamp_shape_radius(rect: Rect, radius: i32) -> i32 {
    let rect = rect.normalize();
    radius.max(0).min(rect.w.min(rect.h) / 2)
}

fn center_inside_rounded_rect(x: i64, y: i64, rect: Rect, radius: i32) -> bool {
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

fn center_inside_ellipse(x: i64, y: i64, rect: Rect) -> bool {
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

fn inset_rect(rect: Rect, inset: i32) -> Rect {
    Rect::new(
        rect.x + inset,
        rect.y + inset,
        rect.w - inset * 2,
        rect.h - inset * 2,
    )
    .normalize()
}

fn rounded_rect_state(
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

fn ellipse_state(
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

fn clamp_corner_radii(rect: Rect, radii: CornerRadii) -> CornerRadii {
    radii.normalized(rect.normalize())
}

fn center_inside_rounded_rect_radii(x: i64, y: i64, rect: Rect, radii: CornerRadii) -> bool {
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

fn rounded_rect_radii_state(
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

fn stroke_pattern_length(style: StrokeStyle) -> f32 {
    style
        .dash
        .iter()
        .take(style.dash_count)
        .map(|length| *length as f32)
        .sum()
}

fn stroke_dash_on(style: StrokeStyle, distance: f32) -> bool {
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

fn stroke_segment_length(a: Point, b: Point) -> f32 {
    let dx = (b.x - a.x) as f32;
    let dy = (b.y - a.y) as f32;
    (dx * dx + dy * dy).sqrt()
}

fn stroke_segment_covers(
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

fn transform_point_state(state: Option<&SoftState>, point: Point) -> Point {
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

fn stroke_polyline_state(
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

fn styled_points(points: &[Point], state: &SoftState) -> Option<Vec<Point>> {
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

fn line_styled_state(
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

fn stroke_path_styled_state(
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

fn stroke_rect_styled_state(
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

fn append_point_unique(points: &mut Vec<Point>, point: Point) {
    if points.last().copied() != Some(point) {
        points.push(point);
    }
}

fn append_arc(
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

fn rounded_rect_radii_points(rect: Rect, radii: CornerRadii) -> Vec<Point> {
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

fn stroke_rounded_rect_radii_styled_state(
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

fn stroke_ellipse_styled_state(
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

fn line_3d(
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

fn line_state(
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

fn lerp_color(a: Color, b: Color, num: i32, den: i32) -> Color {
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

fn sample_nearest(surface: &Surface, u: f32, v: f32) -> Color {
    let x = (u + 0.5).floor() as i32;
    let y = (v + 0.5).floor() as i32;
    read_pixel(
        surface,
        x.clamp(0, surface.width as i32 - 1),
        y.clamp(0, surface.height as i32 - 1),
    )
}

fn sample_bilinear(surface: &Surface, u: f32, v: f32) -> Color {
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

fn sample(surface: &Surface, u: f32, v: f32, filter: Filter) -> Color {
    match filter {
        Filter::Nearest => sample_nearest(surface, u, v),
        Filter::Bilinear => sample_bilinear(surface, u, v),
    }
}

fn wrap_coord(coord: i32, size: i32, wrap: TextureWrap) -> i32 {
    if size <= 0 {
        return 0;
    }
    match wrap {
        TextureWrap::Repeat => coord.rem_euclid(size),
        TextureWrap::Clamp => coord.clamp(0, size - 1),
    }
}

fn sample_nearest_sampler(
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

fn sample_bilinear_sampler(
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

fn center_inside_rect(sx_center: i64, sy_center: i64, rect: Rect) -> bool {
    let min_x = (rect.x as i64) << 16;
    let min_y = (rect.y as i64) << 16;
    let max_x = ((rect.x + rect.w) as i64) << 16;
    let max_y = ((rect.y + rect.h) as i64) << 16;

    sx_center >= min_x && sx_center < max_x && sy_center >= min_y && sy_center < max_y
}

fn point_in_path(points: &[Point], x: i32, y: i32) -> bool {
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

fn fill_path(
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

fn effective_viewport(target: &Surface, state: &RenderState3d) -> Rect {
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

fn effective_3d_clip(target: &Surface, state_2d: &SoftState, state_3d: &RenderState3d) -> Rect {
    effective_viewport(target, state_3d).intersection(state_2d.state.clip)
}

fn normalize3(mut x: f32, mut y: f32, mut z: f32) -> (f32, f32, f32) {
    let len = (x * x + y * y + z * z).sqrt();
    if len <= 0.000_001 {
        return (0.0, 0.0, 0.0);
    }
    x /= len;
    y /= len;
    z /= len;
    (x, y, z)
}

fn draw_command_state(command: &Command) -> &RenderState3d {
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

fn draw_command_transform(command: &Command) -> Option<&Transform3d> {
    match command {
        Command::DrawVerticesTransform { transform, .. }
        | Command::DrawVerticesMaterialTransform { transform, .. }
        | Command::DrawVertexArrayTransform { transform, .. }
        | Command::DrawVertexArrayMaterialTransform { transform, .. } => Some(transform),
        _ => None,
    }
}

fn transform3d_position(transform: &Transform3d, src: &Vertex) -> (f32, f32, f32) {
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

fn transform3d_normal(transform: &Transform3d, nx: f32, ny: f32, nz: f32) -> (f32, f32, f32) {
    let Some(matrix) = transform.normal_matrix else {
        return (nx, ny, nz);
    };
    (
        matrix[0] * nx + matrix[3] * ny + matrix[6] * nz,
        matrix[1] * nx + matrix[4] * ny + matrix[7] * nz,
        matrix[2] * nx + matrix[5] * ny + matrix[8] * nz,
    )
}

fn vertex_light_color(command: &Command, src: &Vertex) -> Color {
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

fn make_clip_vertex(command: &Command, src: &Vertex) -> ClipVertex {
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

fn clip_plane_distance(vertex: ClipVertex, plane: ClipPlane) -> f32 {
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

fn clip_vertex_projectable(vertex: ClipVertex) -> bool {
    vertex.w >= NEAR_CLIP_EPSILON
}

fn clip_vertex_inside_plane(vertex: ClipVertex, plane: ClipPlane) -> bool {
    match plane {
        ClipPlane::WMin => clip_vertex_projectable(vertex),
        _ => clip_plane_distance(vertex, plane) >= -CLIP_DISTANCE_EPSILON,
    }
}

fn clip_plane_enabled(plane: ClipPlane, mode: DepthClipMode) -> bool {
    !matches!(plane, ClipPlane::NearZ | ClipPlane::FarZ) || mode == DepthClipMode::Canonical
}

fn clip_vertex_inside_frustum(vertex: ClipVertex, mode: DepthClipMode) -> bool {
    CLIP_PLANES
        .iter()
        .filter(|plane| clip_plane_enabled(**plane, mode))
        .all(|plane| clip_vertex_inside_plane(vertex, *plane))
}

fn lerp_clip_vertex(a: ClipVertex, b: ClipVertex, t: f32) -> ClipVertex {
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

fn project_clip_vertex(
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

fn transform_vertex(command: &Command, src: &Vertex, target: &Surface) -> Option<SoftVertex> {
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

fn clip_segment_plane(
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

fn clip_line_frustum(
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

fn clip_polygon_plane(input: &[ClipVertex], plane: ClipPlane) -> Vec<ClipVertex> {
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

fn clip_triangle_frustum(input: [ClipVertex; 3], mode: DepthClipMode) -> Vec<ClipVertex> {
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

fn edge(ax: f32, ay: f32, bx: f32, by: f32, px: f32, py: f32) -> f32 {
    (px - ax) * (by - ay) - (py - ay) * (bx - ax)
}

fn depth_pass(target: &Surface, x: i32, y: i32, z: f32, func: DepthFunc) -> bool {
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

fn write_depth(target: &mut Surface, x: i32, y: i32, z: f32) {
    if let Some(depth) = &mut target.depth {
        depth[y as usize * target.width as usize + x as usize] = z;
    }
}

fn compare_u8(left: u8, right: u8, func: CompareFunc) -> bool {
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

fn stencil_pass(target: &Surface, x: i32, y: i32, state: &StencilState) -> bool {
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

fn stencil_apply_op(current: u8, reference: u8, write_mask: u8, op: StencilOp) -> u8 {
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

fn stencil_update(target: &mut Surface, x: i32, y: i32, state: &StencilState, op: StencilOp) {
    if !state.enabled {
        return;
    }

    let Some(stencil) = &mut target.stencil else {
        return;
    };

    let idx = y as usize * target.width as usize + x as usize;
    stencil[idx] = stencil_apply_op(stencil[idx], state.reference, state.write_mask, op);
}

fn shade(command: &Command, tri: &[SoftVertex; 3], w0: f32, w1: f32, w2: f32) -> Color {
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

fn draw_command_material(command: &Command) -> Option<&Material> {
    match command {
        Command::DrawVerticesMaterial { material, .. }
        | Command::DrawVerticesMaterialTransform { material, .. }
        | Command::DrawVertexArrayMaterial { material, .. }
        | Command::DrawVertexArrayMaterialTransform { material, .. } => Some(material),
        _ => None,
    }
}

fn draw_command_texture_and_sampler(command: &Command) -> Option<(&Surface, SamplerState)> {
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

fn shade_material_color(material: &Material, vertex_color: Color) -> Color {
    match material.mode {
        MaterialMode::VertexColor => vertex_color,
        MaterialMode::SolidColor | MaterialMode::Textured => material.base_color,
        MaterialMode::TexturedVertexColor => multiply_color(vertex_color, material.base_color),
    }
}

fn multiply_color(left: Color, right: Color) -> Color {
    Color::rgba(
        ((left.r as u16 * right.r as u16 + 127) / 255) as u8,
        ((left.g as u16 * right.g as u16 + 127) / 255) as u8,
        ((left.b as u16 * right.b as u16 + 127) / 255) as u8,
        ((left.a as u16 * right.a as u16 + 127) / 255) as u8,
    )
}

fn shade_point(command: &Command, vertex: SoftVertex) -> Color {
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

fn raster_triangle(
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
            if !stencil_pass(target, x, y, &state.stencil) {
                stencil_update(target, x, y, &state.stencil, state.stencil.fail_op);
                continue;
            }
            let z = tri[0].z * w0 + tri[1].z * w1 + tri[2].z * w2;
            if !depth_pass(target, x, y, z, state.depth_func) {
                stencil_update(target, x, y, &state.stencil, state.stencil.depth_fail_op);
                continue;
            }
            let color = shade(command, &tri, w0, w1, w2);
            write_pixel_masked(target, x, y, color, state.blend, state.color_write_mask);
            if state.depth_write {
                write_depth(target, x, y, z);
            }
            stencil_update(target, x, y, &state.stencil, state.stencil.pass_op);
            diag.pixels_touched += 1;
        }
    }
}

fn draw_triangle(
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

fn fetch_index(indices: &[u32], i: usize) -> usize {
    if indices.is_empty() {
        i
    } else {
        indices[i] as usize
    }
}

fn render_draw_vertices_command(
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
                    write_pixel_masked(
                        target,
                        x,
                        y,
                        shade_point(command, v),
                        state.blend,
                        state.color_write_mask,
                    );
                    diag.pixels_touched += 1;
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
                    line_3d(
                        target,
                        effective_3d_clip(target, render_state, state),
                        va.x.round() as i32,
                        va.y.round() as i32,
                        vb.x.round() as i32,
                        vb.y.round() as i32,
                        shade_point(command, va),
                        state.blend,
                        state.color_write_mask,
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
