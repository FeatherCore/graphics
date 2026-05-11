use super::*;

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

    pub(super) fn reserve(&mut self, bytes: usize) -> FgfxResult<usize> {
        let mark = self.used;
        let Some(next) = self.used.checked_add(bytes) else {
            self.overflow = true;
            return Err(FgfxError::from_static("layer workspace overflow"));
        };
        if next > self.byte_capacity {
            self.overflow = true;
            return Err(FgfxError::from_static("layer workspace too small"));
        }
        self.used = next;
        self.high_watermark = self.high_watermark.max(self.used);
        Ok(mark)
    }

    pub(super) fn rewind(&mut self, mark: usize) {
        self.used = mark.min(self.used);
    }
}

#[derive(Clone, Copy, Debug)]
pub(super) struct SoftState {
    pub(super) state: RenderState2d,
    pub(super) inverse: Transform2d,
    pub(super) invertible: bool,
}

impl SoftState {
    pub(super) fn new(target: &Surface) -> Self {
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

    pub(super) fn apply(
        &mut self,
        command: &Command,
        target: &Surface,
        stack: &mut Vec<SoftState>,
    ) -> FgfxResult<()> {
        match command {
            Command::PushState => {
                if stack.len() >= FGFX_STATE_STACK_MAX {
                    return Err(FgfxError::from_static("state stack overflow"));
                }
                stack.push(*self);
            }
            Command::PopState => {
                let Some(restored) = stack.pop() else {
                    return Err(FgfxError::from_static("state stack underflow"));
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

pub(super) fn is_state_command(command: &Command) -> bool {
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

pub(super) fn clamp_u8(value: i32) -> u8 {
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

pub(super) fn blend_pixel(src: Color, dst: Color, blend: Blend, alpha_mode: AlphaMode) -> Color {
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

pub(super) fn write_pixel(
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

pub(super) fn translation_transform(x: i32, y: i32) -> Transform2d {
    Transform2d {
        m00: 1 << 16,
        m01: 0,
        m02: x << 16,
        m10: 0,
        m11: 1 << 16,
        m12: y << 16,
    }
}

pub(super) fn layer_bounds_for_command_state(
    command: &Command,
    target: &Surface,
    state: &SoftState,
) -> Rect {
    if let Command::BeginLayer { bounds, .. } = command {
        clip_rect_state(state.state.transform.rect_bounds(*bounds), target, state)
    } else {
        Rect::default()
    }
}

pub(super) fn layer_state_prefix(state: &SoftState, bounds: Rect) -> Vec<Command> {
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

pub(super) fn command_draws_pixels(command: &Command) -> bool {
    !is_state_command(command) && !matches!(command, Command::BeginLayer { .. } | Command::EndLayer)
}

pub(super) fn command_list_has_draw(commands: &[Command]) -> bool {
    commands.iter().any(command_draws_pixels)
}

pub(super) fn composite_layer(
    parent: &mut Surface,
    layer: &Surface,
    bounds: Rect,
    opacity: u8,
    blend: Blend,
) {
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

pub(super) fn find_matching_layer_end(commands: &[Command], begin: usize) -> FgfxResult<usize> {
    let mut depth = 0usize;
    for (index, command) in commands.iter().enumerate().skip(begin) {
        match command {
            Command::BeginLayer { .. } => {
                depth += 1;
                if depth > FGFX_LAYER_STACK_MAX {
                    return Err(FgfxError::from_static("layer stack overflow"));
                }
            }
            Command::EndLayer => {
                if depth == 0 {
                    return Err(FgfxError::from_static("layer stack underflow"));
                }
                depth -= 1;
                if depth == 0 {
                    return Ok(index);
                }
            }
            _ => {}
        }
    }
    Err(FgfxError::from_static("unclosed layer"))
}

pub(super) fn point_in_rect(x: i32, y: i32, rect: Rect) -> bool {
    x >= rect.x && y >= rect.y && x < rect.x + rect.w && y < rect.y + rect.h
}

pub(super) fn apply_opacity(
    mut color: Color,
    opacity: u8,
    blend: Blend,
    alpha: AlphaMode,
) -> Color {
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

pub(super) fn write_pixel_state(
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

pub(super) fn write_pixel_masked(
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

pub(super) fn unpremul_channel(value: u8, alpha: u8) -> u8 {
    if alpha == 0 {
        return 0;
    }

    ((value as u32 * 255 + alpha as u32 / 2) / alpha as u32).min(255) as u8
}

pub(super) fn unpremultiply_surface(surface: &mut Surface) {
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

pub(super) fn clip_rect(rect: Rect, target: &Surface) -> Rect {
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

pub(super) fn clip_rect_state(rect: Rect, target: &Surface, state: &SoftState) -> Rect {
    clip_rect(rect, target).intersection(state.state.clip)
}

pub(super) fn fixed_center_x(transform: Transform2d, x: i32, y: i32) -> i64 {
    let px = ((x as i64) << 16) + 0x8000;
    let py = ((y as i64) << 16) + 0x8000;
    ((transform.m00 as i64 * px) >> 16) + ((transform.m01 as i64 * py) >> 16) + transform.m02 as i64
}

pub(super) fn fixed_center_y(transform: Transform2d, x: i32, y: i32) -> i64 {
    let px = ((x as i64) << 16) + 0x8000;
    let py = ((y as i64) << 16) + 0x8000;
    ((transform.m10 as i64 * px) >> 16) + ((transform.m11 as i64 * py) >> 16) + transform.m12 as i64
}

pub(super) fn fixed_center_to_pixel(value: i64) -> i32 {
    ((value - 0x8000) >> 16) as i32
}
