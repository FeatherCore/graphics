//! Register/value command-list stream builder for NEMAP.
//! NEMAP register/value command-list 流构造器。

use fgfx_core::{
    AlphaMode, Blend, Color, CornerRadii, FgfxError, FgfxResult, Filter, Format, Rect, StrokeCap,
    StrokeJoin, StrokeStyle, Surface, Transform2d,
};

use super::platform::NemapPlatform;
use super::regs;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct NemapRegisterWrite {
    pub reg: u32,
    pub value: u32,
}

impl NemapRegisterWrite {
    pub const fn offset(self) -> u32 {
        regs::reg_offset(self.reg)
    }

    pub const fn has_hold(self) -> bool {
        regs::reg_has_hold(self.reg)
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct NemapCommandStream {
    pub writes: Vec<NemapRegisterWrite>,
    pub capacity: usize,
    pub overflow: bool,
}

impl NemapCommandStream {
    pub fn new(capacity: usize) -> Self {
        Self {
            writes: Vec::with_capacity(capacity),
            capacity,
            overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.writes.clear();
        self.overflow = false;
    }

    pub fn write(&mut self, reg: u32, value: u32) -> FgfxResult<()> {
        if self.overflow || self.writes.len() >= self.capacity {
            self.overflow = true;
            return Err(FgfxError::overflow("nemap command stream overflow"));
        }

        self.writes.push(NemapRegisterWrite { reg, value });
        Ok(())
    }

    pub fn write_hold(&mut self, reg: u32, value: u32) -> FgfxResult<()> {
        self.write(regs::reg_with_hold(reg), value)
    }

    pub fn set_clip(&mut self, rect: Rect) -> FgfxResult<()> {
        self.write_clip(regs::REG_CLIPMIN, regs::REG_CLIPMAX, rect)
    }

    pub fn set_clip2(&mut self, rect: Rect) -> FgfxResult<()> {
        self.write_clip(regs::REG_CLIPMIN1, regs::REG_CLIPMAX1, rect)
    }

    pub fn set_clid(&mut self, clid: u32) -> FgfxResult<()> {
        self.write(regs::REG_CLID, clid)
    }

    pub fn request_completion_interrupt(&mut self) -> FgfxResult<()> {
        self.write(regs::REG_INTERRUPT, regs::INTERRUPT_CL_COMPLETE)
    }

    pub fn bind_surface_desc(
        &mut self,
        slot: u32,
        bus_addr: usize,
        width: u32,
        height: u32,
        format: Format,
        stride: u32,
        filter: Filter,
    ) -> FgfxResult<()> {
        if width == 0 || height == 0 {
            return Err(FgfxError::invalid("nemap surface dimensions are empty"));
        }

        let (base, base_h) = texture_regs(slot)?;
        let format = regs::format_from_fgfx(format)?;
        let mode = regs::filter_from_fgfx(filter) | regs::TEX_CLAMP;
        self.write(base, bus_addr as u32)?;
        self.write(base + 4, regs::pack_fstride(format, mode, stride))?;
        self.write(base + 8, regs::pack_resxy(width, height))?;

        let high = ((bus_addr as u64) >> 32) as u32;
        if high != 0 {
            self.write(base_h, high)?;
        }
        Ok(())
    }

    pub fn bind_surface(
        &mut self,
        slot: u32,
        bus_addr: usize,
        surface: &Surface,
        filter: Filter,
    ) -> FgfxResult<()> {
        self.bind_surface_desc(
            slot,
            bus_addr,
            surface.width,
            surface.height,
            surface.format,
            surface.stride,
            filter,
        )
    }

    pub fn bind_target(&mut self, bus_addr: usize, target: &Surface) -> FgfxResult<()> {
        self.bind_surface(0, bus_addr, target, Filter::Nearest)
    }

    pub fn set_tex_color(&mut self, color: Color) -> FgfxResult<()> {
        self.write(regs::REG_TEX1_COLOR, regs::pack_rgba(color))
    }

    pub fn set_const_color(&mut self, index: u32, color: Color) -> FgfxResult<()> {
        if index > 3 {
            return Err(FgfxError::invalid(
                "nemap constant color index is out of range",
            ));
        }

        self.write(regs::REG_C0 + (index * 4), regs::pack_rgba(color))
    }

    pub fn matmul_bypass(&mut self, enable: bool) -> FgfxResult<()> {
        self.write(
            regs::REG_MATMULT,
            if enable { regs::MATMULT_BYPASS } else { 0 },
        )
    }

    pub fn set_frag_ptr(&mut self, ptr: u32) -> FgfxResult<()> {
        self.write(regs::REG_CODEPTR, ptr)
    }

    pub fn load_frag_shader(&mut self, instruction_words: &[u32], codeptr: u32) -> FgfxResult<()> {
        if instruction_words.len() % 2 != 0 {
            return Err(FgfxError::invalid(
                "nemap fragment shader instructions need word pairs",
            ));
        }

        self.write(regs::REG_IMEM_ADDR, codeptr)?;
        for words in instruction_words.chunks_exact(2) {
            self.write(regs::REG_IMEM_DATA_LOW, words[0])?;
            self.write(regs::REG_IMEM_DATA_HIGH, words[1])?;
        }
        Ok(())
    }

    pub fn bootstrap_pipeline(&mut self) -> FgfxResult<()> {
        let pass_shader = [0u32, 0u32];
        let draw_color_shader = [0x0800_0002u32, 0x8000_0009u32];

        for codeptr in (regs::PRELOAD_ADDR - 7)..regs::PRELOAD_ADDR {
            self.load_frag_shader(&pass_shader, codeptr)?;
        }
        self.load_frag_shader(&draw_color_shader, regs::PRELOAD_ADDR)?;
        self.write(regs::REG_ROPBLENDER_BLEND_MODE, regs::BL_SRC)
    }

    pub fn fill_rect_basic(&mut self, rect: Rect, color: Color, blend: Blend) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() {
            return Err(FgfxError::invalid("nemap fill rectangle is empty"));
        }

        self.write(
            regs::REG_ROPBLENDER_BLEND_MODE,
            regs::blend_from_fgfx(blend)?,
        )?;
        self.write(regs::REG_DRAW_COLOR, regs::pack_rgba(color))?;
        self.draw_box(rect)
    }

    pub fn fill_rect_transformed_basic(
        &mut self,
        rect: Rect,
        transform: Transform2d,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() {
            return Err(FgfxError::invalid(
                "nemap transformed fill rectangle is empty",
            ));
        }

        let x0 = (rect.x as i64) << 16;
        let y0 = (rect.y as i64) << 16;
        let x1 = ((rect.x + rect.w) as i64) << 16;
        let y1 = ((rect.y + rect.h) as i64) << 16;
        let (p0x, p0y) = transform_fixed_point(transform, x0, y0);
        let (p1x, p1y) = transform_fixed_point(transform, x1, y0);
        let (p2x, p2y) = transform_fixed_point(transform, x1, y1);
        let (p3x, p3y) = transform_fixed_point(transform, x0, y1);

        self.write(
            regs::REG_ROPBLENDER_BLEND_MODE,
            regs::blend_from_fgfx(blend)?,
        )?;
        self.write(regs::REG_DRAW_COLOR, regs::pack_rgba(color))?;
        self.draw_quad((p0x, p0y), (p1x, p1y), (p2x, p2y), (p3x, p3y))
    }

    pub fn gradient_rect_basic(
        &mut self,
        rect: Rect,
        c0: Color,
        c1: Color,
        vertical: bool,
        blend: Blend,
    ) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() {
            return Err(FgfxError::invalid("nemap gradient rectangle is empty"));
        }

        let den = if vertical { rect.h - 1 } else { rect.w - 1 };
        if den <= 0 {
            return self.fill_rect_basic(rect, c0, blend);
        }

        let blend = regs::blend_from_fgfx(blend)?;
        let r_delta = f2fx((c1.r as f32 - c0.r as f32) / den as f32);
        let g_delta = f2fx((c1.g as f32 - c0.g as f32) / den as f32);
        let b_delta = f2fx((c1.b as f32 - c0.b as f32) / den as f32);
        let a_delta = f2fx((c1.a as f32 - c0.a as f32) / den as f32);

        self.write(regs::REG_RED_INIT, (c0.r as u32) << 16)?;
        self.write(regs::REG_GRE_INIT, (c0.g as u32) << 16)?;
        self.write(regs::REG_BLU_INIT, (c0.b as u32) << 16)?;
        self.write(regs::REG_ALF_INIT, (c0.a as u32) << 16)?;
        self.write(regs::REG_RED_DX, if vertical { 0 } else { r_delta })?;
        self.write(regs::REG_RED_DY, if vertical { r_delta } else { 0 })?;
        self.write(regs::REG_GRE_DX, if vertical { 0 } else { g_delta })?;
        self.write(regs::REG_GRE_DY, if vertical { g_delta } else { 0 })?;
        self.write(regs::REG_BLU_DX, if vertical { 0 } else { b_delta })?;
        self.write(regs::REG_BLU_DY, if vertical { b_delta } else { 0 })?;
        self.write(regs::REG_ALF_DX, if vertical { 0 } else { a_delta })?;
        self.write(regs::REG_ALF_DY, if vertical { a_delta } else { 0 })?;
        self.write(regs::REG_ROPBLENDER_BLEND_MODE, blend)?;
        self.draw_box_flags(rect, regs::DRAW_FLAG_GRADIENT)
    }

    pub fn gradient_rect_transformed_basic(
        &mut self,
        rect: Rect,
        transform: Transform2d,
        c0: Color,
        c1: Color,
        vertical: bool,
        blend: Blend,
    ) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() {
            return Err(FgfxError::invalid(
                "nemap transformed gradient rectangle is empty",
            ));
        }

        let den = if vertical { rect.h - 1 } else { rect.w - 1 };
        if den <= 0 {
            return self.fill_rect_transformed_basic(rect, transform, c0, blend);
        }

        let inverse = transform.invert().ok_or_else(|| {
            FgfxError::unsupported("nemap transformed gradient requires invertible transform")
        })?;
        let x0 = (rect.x as i64) << 16;
        let y0 = (rect.y as i64) << 16;
        let x1 = ((rect.x + rect.w) as i64) << 16;
        let y1 = ((rect.y + rect.h) as i64) << 16;
        let p0 = transform_fixed_point(transform, x0, y0);
        let p1 = transform_fixed_point(transform, x1, y0);
        let p2 = transform_fixed_point(transform, x1, y1);
        let p3 = transform_fixed_point(transform, x0, y1);
        let (start_x, start_y) = quad_start(p0, p1, p2, p3);
        let (local_x, local_y) =
            transform_fixed_point(inverse, (start_x as i64) << 16, (start_y as i64) << 16);
        let local_axis = if vertical {
            local_y as i32
        } else {
            local_x as i32
        };
        let rect_axis = if vertical { rect.y } else { rect.x };
        let local_offset = (local_axis as i64 - ((rect_axis as i64) << 16)) as f32 / 65_536.0;
        let axis_dx = if vertical { inverse.m10 } else { inverse.m00 };
        let axis_dy = if vertical { inverse.m11 } else { inverse.m01 };

        self.write_gradient(
            gradient_channel_init(c0.r, c1.r, local_offset, den),
            gradient_channel_init(c0.g, c1.g, local_offset, den),
            gradient_channel_init(c0.b, c1.b, local_offset, den),
            gradient_channel_init(c0.a, c1.a, local_offset, den),
            gradient_channel_delta(c0.r, c1.r, axis_dx, den),
            gradient_channel_delta(c0.r, c1.r, axis_dy, den),
            gradient_channel_delta(c0.g, c1.g, axis_dx, den),
            gradient_channel_delta(c0.g, c1.g, axis_dy, den),
            gradient_channel_delta(c0.b, c1.b, axis_dx, den),
            gradient_channel_delta(c0.b, c1.b, axis_dy, den),
            gradient_channel_delta(c0.a, c1.a, axis_dx, den),
            gradient_channel_delta(c0.a, c1.a, axis_dy, den),
        )?;
        self.write(
            regs::REG_ROPBLENDER_BLEND_MODE,
            regs::blend_from_fgfx(blend)?,
        )?;
        self.draw_quad_flags(p0, p1, p2, p3, regs::DRAW_FLAG_GRADIENT)
    }

    pub fn stroke_rect_basic(
        &mut self,
        rect: Rect,
        thickness: i32,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() || thickness <= 0 {
            return Err(FgfxError::invalid("nemap stroke rectangle is empty"));
        }

        if thickness >= rect.w - thickness || thickness >= rect.h - thickness {
            return self.fill_rect_basic(rect, color, blend);
        }

        self.fill_rect_basic(Rect::new(rect.x, rect.y, rect.w, thickness), color, blend)?;
        self.fill_rect_basic(
            Rect::new(rect.x, rect.y + rect.h - thickness, rect.w, thickness),
            color,
            blend,
        )?;
        self.fill_rect_basic(
            Rect::new(
                rect.x,
                rect.y + thickness,
                thickness,
                rect.h - (thickness * 2),
            ),
            color,
            blend,
        )?;
        self.fill_rect_basic(
            Rect::new(
                rect.x + rect.w - thickness,
                rect.y + thickness,
                thickness,
                rect.h - (thickness * 2),
            ),
            color,
            blend,
        )
    }

    pub fn stroke_rect_transformed_basic(
        &mut self,
        rect: Rect,
        thickness: i32,
        transform: Transform2d,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() || thickness <= 0 {
            return Err(FgfxError::invalid(
                "nemap transformed stroke rectangle is empty",
            ));
        }

        if thickness >= rect.w - thickness || thickness >= rect.h - thickness {
            return self.fill_rect_transformed_basic(rect, transform, color, blend);
        }

        self.fill_rect_transformed_basic(
            Rect::new(rect.x, rect.y, rect.w, thickness),
            transform,
            color,
            blend,
        )?;
        self.fill_rect_transformed_basic(
            Rect::new(rect.x, rect.y + rect.h - thickness, rect.w, thickness),
            transform,
            color,
            blend,
        )?;
        self.fill_rect_transformed_basic(
            Rect::new(
                rect.x,
                rect.y + thickness,
                thickness,
                rect.h - (thickness * 2),
            ),
            transform,
            color,
            blend,
        )?;
        self.fill_rect_transformed_basic(
            Rect::new(
                rect.x + rect.w - thickness,
                rect.y + thickness,
                thickness,
                rect.h - (thickness * 2),
            ),
            transform,
            color,
            blend,
        )
    }

    pub fn fill_rounded_rect_basic(
        &mut self,
        rect: Rect,
        radius: i32,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() {
            return Err(FgfxError::invalid("nemap rounded rectangle is empty"));
        }

        let radius = clamped_radius(rect, radius);
        if radius <= 0 {
            return self.fill_rect_basic(rect, color, blend);
        }

        self.set_draw_color_blend(color, blend)?;
        for row in 0..rect.h {
            let Some((x0, x1)) = rounded_rect_span(rect, radius, row) else {
                continue;
            };
            self.draw_span(rect.y + row, x0, x1)?;
        }
        Ok(())
    }

    pub fn fill_rounded_rect_radii_basic(
        &mut self,
        rect: Rect,
        radii: CornerRadii,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() {
            return Err(FgfxError::invalid(
                "nemap rounded rectangle radii fill is empty",
            ));
        }

        let radii = radii.normalized(rect);
        if radii.top_left == radii.top_right
            && radii.top_left == radii.bottom_right
            && radii.top_left == radii.bottom_left
        {
            return self.fill_rounded_rect_basic(rect, radii.top_left, color, blend);
        }

        self.set_draw_color_blend(color, blend)?;
        for row in 0..rect.h {
            let Some((x0, x1)) = rounded_rect_radii_span(rect, radii, row) else {
                continue;
            };
            self.draw_span(rect.y + row, x0, x1)?;
        }
        Ok(())
    }

    pub fn stroke_rounded_rect_basic(
        &mut self,
        rect: Rect,
        radius: i32,
        thickness: i32,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() || thickness <= 0 {
            return Err(FgfxError::invalid(
                "nemap rounded rectangle stroke is empty",
            ));
        }

        let radius = clamped_radius(rect, radius);
        let inner = inset_rect(rect, thickness);
        if inner.is_empty() {
            return self.fill_rounded_rect_basic(rect, radius, color, blend);
        }

        let inner_radius = clamped_radius(inner, radius - thickness);
        self.set_draw_color_blend(color, blend)?;
        for row in 0..rect.h {
            let y = rect.y + row;
            let Some((outer_x0, outer_x1)) = rounded_rect_span(rect, radius, row) else {
                continue;
            };

            let inner_span = if y >= inner.y && y < inner.y + inner.h {
                rounded_rect_span(inner, inner_radius, y - inner.y)
            } else {
                None
            };

            if let Some((inner_x0, inner_x1)) = inner_span {
                self.draw_span(y, outer_x0, inner_x0 - 1)?;
                self.draw_span(y, inner_x1 + 1, outer_x1)?;
            } else {
                self.draw_span(y, outer_x0, outer_x1)?;
            }
        }
        Ok(())
    }

    pub fn stroke_rounded_rect_radii_basic(
        &mut self,
        rect: Rect,
        radii: CornerRadii,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        if style.thickness <= 0 {
            return Err(FgfxError::invalid(
                "nemap rounded rectangle radii stroke has invalid thickness",
            ));
        }
        if style.cap != StrokeCap::Butt || style.join != StrokeJoin::Bevel {
            return Err(FgfxError::unsupported(
                "nemap rounded rectangle radii stroke supports only butt/bevel",
            ));
        }

        let rect = rect.normalize();
        if rect.is_empty() {
            if style.has_dash() {
                return Ok(());
            }
            return Err(FgfxError::invalid(
                "nemap rounded rectangle radii stroke is empty",
            ));
        }

        let radii = radii.normalized(rect);
        if style.has_dash() {
            let mut points = [(0i32, 0i32); 64];
            let count = Self::rounded_rect_radii_styled_points(rect, radii, &mut points);
            return self.polyline_styled_dashed_basic(&points[..count], true, style, color, blend);
        }

        if radii.top_left == radii.top_right
            && radii.top_left == radii.bottom_right
            && radii.top_left == radii.bottom_left
        {
            return self.stroke_rounded_rect_basic(
                rect,
                radii.top_left,
                style.thickness,
                color,
                blend,
            );
        }

        let inner = inset_rect(rect, style.thickness);
        if inner.is_empty() {
            return self.fill_rounded_rect_radii_basic(rect, radii, color, blend);
        }

        let inner_radii = CornerRadii {
            top_left: radii.top_left - style.thickness,
            top_right: radii.top_right - style.thickness,
            bottom_right: radii.bottom_right - style.thickness,
            bottom_left: radii.bottom_left - style.thickness,
        }
        .normalized(inner);

        self.set_draw_color_blend(color, blend)?;
        for row in 0..rect.h {
            let y = rect.y + row;
            let Some((outer_x0, outer_x1)) = rounded_rect_radii_span(rect, radii, row) else {
                continue;
            };

            let inner_span = if y >= inner.y && y < inner.y + inner.h {
                rounded_rect_radii_span(inner, inner_radii, y - inner.y)
            } else {
                None
            };

            if let Some((inner_x0, inner_x1)) = inner_span {
                self.draw_span(y, outer_x0, inner_x0 - 1)?;
                self.draw_span(y, inner_x1 + 1, outer_x1)?;
            } else {
                self.draw_span(y, outer_x0, outer_x1)?;
            }
        }
        Ok(())
    }

    pub fn fill_ellipse_basic(&mut self, rect: Rect, color: Color, blend: Blend) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() {
            return Err(FgfxError::invalid("nemap ellipse is empty"));
        }

        self.set_draw_color_blend(color, blend)?;
        for y in rect.y..rect.y + rect.h {
            let Some((x0, x1)) = ellipse_span(rect, y) else {
                continue;
            };
            self.draw_span(y, x0, x1)?;
        }
        Ok(())
    }

    pub fn stroke_ellipse_basic(
        &mut self,
        rect: Rect,
        thickness: i32,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() || thickness <= 0 {
            return Err(FgfxError::invalid("nemap ellipse stroke is empty"));
        }

        let inner = inset_rect(rect, thickness);
        if inner.is_empty() {
            return self.fill_ellipse_basic(rect, color, blend);
        }

        self.set_draw_color_blend(color, blend)?;
        for y in rect.y..rect.y + rect.h {
            let Some((outer_x0, outer_x1)) = ellipse_span(rect, y) else {
                continue;
            };

            if let Some((inner_x0, inner_x1)) = ellipse_span(inner, y) {
                self.draw_span(y, outer_x0, inner_x0 - 1)?;
                self.draw_span(y, inner_x1 + 1, outer_x1)?;
            } else {
                self.draw_span(y, outer_x0, outer_x1)?;
            }
        }
        Ok(())
    }

    pub fn stroke_ellipse_styled_basic(
        &mut self,
        rect: Rect,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        if style.thickness <= 0 {
            return Err(FgfxError::invalid("nemap styled ellipse stroke is empty"));
        }
        if style.cap != StrokeCap::Butt || style.join != StrokeJoin::Bevel {
            return Err(FgfxError::unsupported(
                "nemap styled ellipse only supports butt/bevel strokes",
            ));
        }
        if style.has_dash() {
            let rect = rect.normalize();
            if rect.is_empty() {
                return Ok(());
            }
            let mut points = [(0i32, 0i32); 64];
            let count = Self::ellipse_styled_points(rect, &mut points);
            return self.polyline_styled_dashed_basic(&points[..count], true, style, color, blend);
        }

        self.stroke_ellipse_basic(rect, style.thickness, color, blend)
    }

    pub fn line_basic(
        &mut self,
        x0: i32,
        y0: i32,
        x1: i32,
        y1: i32,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        self.write(
            regs::REG_ROPBLENDER_BLEND_MODE,
            regs::blend_from_fgfx(blend)?,
        )?;
        self.write(regs::REG_DRAW_COLOR, regs::pack_rgba(color))?;
        self.draw_line(x0, y0, x1, y1)
    }

    fn line_styled_solid_basic(
        &mut self,
        x0: i32,
        y0: i32,
        x1: i32,
        y1: i32,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        if style.thickness <= 0 {
            return Err(FgfxError::invalid(
                "nemap styled line has invalid thickness",
            ));
        }
        if style.has_dash() {
            return Err(FgfxError::unsupported(
                "nemap styled line supports only solid caps",
            ));
        }

        let dx = (x1 - x0) as f64;
        let dy = (y1 - y0) as f64;
        let len = (dx * dx + dy * dy).sqrt();
        if len <= 0.0 {
            if style.cap == StrokeCap::Round {
                let r = style.thickness / 2;
                return self.fill_ellipse_basic(
                    Rect::new(x0 - r, y0 - r, style.thickness, style.thickness),
                    color,
                    blend,
                );
            }

            return Ok(());
        }

        let half = style.thickness as f64 * 0.5;
        let nx = -dy * half / len;
        let ny = dx * half / len;
        let (ex, ey) = if style.cap == StrokeCap::Square {
            (dx * half / len, dy * half / len)
        } else {
            (0.0, 0.0)
        };
        let sx = x0 as f64 - ex;
        let sy = y0 as f64 - ey;
        let tx = x1 as f64 + ex;
        let ty = y1 as f64 + ey;
        let to_fx = |value: f64| -> u32 {
            let value = (value * 65_536.0).round();
            value.clamp(i32::MIN as f64, i32::MAX as f64) as i32 as u32
        };

        self.write(
            regs::REG_ROPBLENDER_BLEND_MODE,
            regs::blend_from_fgfx(blend)?,
        )?;
        self.write(regs::REG_DRAW_COLOR, regs::pack_rgba(color))?;
        self.draw_quad(
            (to_fx(sx + nx), to_fx(sy + ny)),
            (to_fx(tx + nx), to_fx(ty + ny)),
            (to_fx(tx - nx), to_fx(ty - ny)),
            (to_fx(sx - nx), to_fx(sy - ny)),
        )?;
        if style.cap != StrokeCap::Round {
            return Ok(());
        }

        let r = style.thickness / 2;
        self.fill_ellipse_basic(
            Rect::new(x0 - r, y0 - r, style.thickness, style.thickness),
            color,
            blend,
        )?;
        self.fill_ellipse_basic(
            Rect::new(x1 - r, y1 - r, style.thickness, style.thickness),
            color,
            blend,
        )
    }

    fn dash_pattern_length(style: StrokeStyle) -> f64 {
        if style.dash_count == 0 || style.dash_count > style.dash.len() {
            return 0.0;
        }

        let mut total = 0.0;
        for length in style.dash.iter().take(style.dash_count) {
            if *length <= 0 {
                return 0.0;
            }
            total += *length as f64;
        }
        total
    }

    fn point_distance(x0: i32, y0: i32, x1: i32, y1: i32) -> f64 {
        let dx = (x1 - x0) as f64;
        let dy = (y1 - y0) as f64;
        (dx * dx + dy * dy).sqrt()
    }

    fn append_point_unique(points: &mut [(i32, i32)], count: usize, point: (i32, i32)) -> usize {
        if count > 0 && points[count - 1] == point {
            return count;
        }
        if count < points.len() {
            points[count] = point;
            return count + 1;
        }
        count
    }

    fn append_arc_points(
        points: &mut [(i32, i32)],
        mut count: usize,
        cx: f64,
        cy: f64,
        radius: f64,
        start: f64,
        end: f64,
        steps: usize,
    ) -> usize {
        if radius <= 0.0 {
            return count;
        }

        for i in 0..=steps {
            let t = start + (end - start) * (i as f64 / steps as f64);
            count = Self::append_point_unique(
                points,
                count,
                (
                    (cx + t.cos() * radius).round() as i32,
                    (cy + t.sin() * radius).round() as i32,
                ),
            );
        }
        count
    }

    fn rounded_rect_radii_styled_points(
        rect: Rect,
        radii: CornerRadii,
        points: &mut [(i32, i32)],
    ) -> usize {
        let pi = core::f64::consts::PI;
        let rect = rect.normalize();
        let radii = radii.normalized(rect);
        let mut count = 0usize;

        count = Self::append_point_unique(points, count, (rect.x + radii.top_left, rect.y));
        count =
            Self::append_point_unique(points, count, (rect.x + rect.w - radii.top_right, rect.y));
        count = Self::append_arc_points(
            points,
            count,
            (rect.x + rect.w - radii.top_right) as f64,
            (rect.y + radii.top_right) as f64,
            radii.top_right as f64,
            -pi * 0.5,
            0.0,
            5,
        );
        count = Self::append_point_unique(
            points,
            count,
            (rect.x + rect.w, rect.y + rect.h - radii.bottom_right),
        );
        count = Self::append_arc_points(
            points,
            count,
            (rect.x + rect.w - radii.bottom_right) as f64,
            (rect.y + rect.h - radii.bottom_right) as f64,
            radii.bottom_right as f64,
            0.0,
            pi * 0.5,
            5,
        );
        count =
            Self::append_point_unique(points, count, (rect.x + radii.bottom_left, rect.y + rect.h));
        count = Self::append_arc_points(
            points,
            count,
            (rect.x + radii.bottom_left) as f64,
            (rect.y + rect.h - radii.bottom_left) as f64,
            radii.bottom_left as f64,
            pi * 0.5,
            pi,
            5,
        );
        count = Self::append_point_unique(points, count, (rect.x, rect.y + radii.top_left));
        Self::append_arc_points(
            points,
            count,
            (rect.x + radii.top_left) as f64,
            (rect.y + radii.top_left) as f64,
            radii.top_left as f64,
            pi,
            pi * 1.5,
            5,
        )
    }

    fn ellipse_styled_points(rect: Rect, points: &mut [(i32, i32)]) -> usize {
        let cx = rect.x as f64 + rect.w as f64 * 0.5;
        let cy = rect.y as f64 + rect.h as f64 * 0.5;
        let rx = rect.w as f64 * 0.5;
        let ry = rect.h as f64 * 0.5;
        let mut count = 0usize;
        for i in 0..40 {
            let t = i as f64 / 40.0 * 2.0 * core::f64::consts::PI;
            count = Self::append_point_unique(
                points,
                count,
                (
                    (cx + t.cos() * rx).round() as i32,
                    (cy + t.sin() * ry).round() as i32,
                ),
            );
        }
        count
    }

    fn line_styled_dashed_phase_basic(
        &mut self,
        x0: i32,
        y0: i32,
        x1: i32,
        y1: i32,
        style: StrokeStyle,
        dash_phase: f64,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        if style.thickness <= 0 {
            return Err(FgfxError::invalid(
                "nemap styled line has invalid thickness",
            ));
        }
        if style.cap != StrokeCap::Butt
            || style.dash_count == 0
            || style.dash_count > style.dash.len()
            || (style.dash_count & 1) != 0
        {
            return Err(FgfxError::unsupported(
                "nemap dashed styled line supports only butt caps",
            ));
        }

        let total = Self::dash_pattern_length(style);
        if total <= 0.0 {
            return Err(FgfxError::invalid("nemap styled line has invalid dash"));
        }

        let dx = (x1 - x0) as f64;
        let dy = (y1 - y0) as f64;
        let len = (dx * dx + dy * dy).sqrt();
        if len <= 0.0 {
            return Ok(());
        }

        let mut pattern_pos = dash_phase % total;
        if pattern_pos < 0.0 {
            pattern_pos += total;
        }

        let mut index = 0usize;
        while pattern_pos >= style.dash[index] as f64 {
            pattern_pos -= style.dash[index] as f64;
            index = (index + 1) % style.dash_count;
        }

        let mut remaining = style.dash[index] as f64 - pattern_pos;
        let mut solid_style = style;
        solid_style.dash_count = 0;
        let mut pos = 0.0;
        while pos < len {
            let mut next = pos + remaining;
            if next > len {
                next = len;
            }

            if (index & 1) == 0 && next > pos {
                let t0 = pos / len;
                let t1 = next / len;
                self.line_styled_solid_basic(
                    (x0 as f64 + dx * t0).round() as i32,
                    (y0 as f64 + dy * t0).round() as i32,
                    (x0 as f64 + dx * t1).round() as i32,
                    (y0 as f64 + dy * t1).round() as i32,
                    solid_style,
                    color,
                    blend,
                )?;
            }

            pos = next;
            if pos >= len {
                break;
            }

            index = (index + 1) % style.dash_count;
            remaining = style.dash[index] as f64;
        }

        Ok(())
    }

    fn line_styled_dashed_basic(
        &mut self,
        x0: i32,
        y0: i32,
        x1: i32,
        y1: i32,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        self.line_styled_dashed_phase_basic(
            x0,
            y0,
            x1,
            y1,
            style,
            style.dash_phase as f64,
            color,
            blend,
        )
    }

    fn polyline_styled_dashed_basic(
        &mut self,
        points: &[(i32, i32)],
        closed: bool,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        if points.len() < 2 {
            return Ok(());
        }
        if style.cap != StrokeCap::Butt || !style.has_dash() || style.join != StrokeJoin::Bevel {
            return Err(FgfxError::unsupported(
                "nemap dashed polyline supports only butt/bevel strokes",
            ));
        }

        let segment_count = if closed {
            points.len()
        } else {
            points.len() - 1
        };
        let mut phase = style.dash_phase as f64;
        for i in 0..segment_count {
            let next = (i + 1) % points.len();
            self.line_styled_dashed_phase_basic(
                points[i].0,
                points[i].1,
                points[next].0,
                points[next].1,
                style,
                phase,
                color,
                blend,
            )?;
            phase += Self::point_distance(points[i].0, points[i].1, points[next].0, points[next].1);
        }
        Ok(())
    }

    pub fn line_styled_basic(
        &mut self,
        x0: i32,
        y0: i32,
        x1: i32,
        y1: i32,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        if style.thickness <= 0 {
            return Err(FgfxError::invalid(
                "nemap styled line has invalid thickness",
            ));
        }
        if style.has_dash() {
            return self.line_styled_dashed_basic(x0, y0, x1, y1, style, color, blend);
        }

        self.line_styled_solid_basic(x0, y0, x1, y1, style, color, blend)
    }

    pub fn stroke_rect_styled_basic(
        &mut self,
        rect: Rect,
        transform: Transform2d,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        if style.thickness <= 0 {
            return Err(FgfxError::invalid(
                "nemap styled rectangle has invalid thickness",
            ));
        }
        if style.join != StrokeJoin::Bevel
            || (style.has_dash() && style.cap != StrokeCap::Butt)
            || (!style.has_dash() && style.cap == StrokeCap::Round)
        {
            return Err(FgfxError::unsupported(
                "nemap styled rectangle supports only solid butt/square or dashed butt bevel strokes",
            ));
        }

        let rect = rect.normalize();
        if rect.is_empty() {
            return Ok(());
        }

        let x0 = rect.x as i64;
        let y0 = rect.y as i64;
        let x1 = rect.x as i64 + rect.w as i64;
        let y1 = rect.y as i64 + rect.h as i64;
        let points = [
            transform_fixed_point(transform, x0 << 16, y0 << 16),
            transform_fixed_point(transform, x1 << 16, y0 << 16),
            transform_fixed_point(transform, x1 << 16, y1 << 16),
            transform_fixed_point(transform, x0 << 16, y1 << 16),
        ]
        .map(|p| (fixed_round_to_i32(p.0), fixed_round_to_i32(p.1)));

        if style.has_dash() {
            let mut phase = style.dash_phase as f64;
            self.line_styled_dashed_phase_basic(
                points[0].0,
                points[0].1,
                points[1].0,
                points[1].1,
                style,
                phase,
                color,
                blend,
            )?;
            phase += Self::point_distance(points[0].0, points[0].1, points[1].0, points[1].1);
            self.line_styled_dashed_phase_basic(
                points[1].0,
                points[1].1,
                points[2].0,
                points[2].1,
                style,
                phase,
                color,
                blend,
            )?;
            phase += Self::point_distance(points[1].0, points[1].1, points[2].0, points[2].1);
            self.line_styled_dashed_phase_basic(
                points[2].0,
                points[2].1,
                points[3].0,
                points[3].1,
                style,
                phase,
                color,
                blend,
            )?;
            phase += Self::point_distance(points[2].0, points[2].1, points[3].0, points[3].1);
            return self.line_styled_dashed_phase_basic(
                points[3].0,
                points[3].1,
                points[0].0,
                points[0].1,
                style,
                phase,
                color,
                blend,
            );
        }

        self.line_styled_basic(
            points[0].0,
            points[0].1,
            points[1].0,
            points[1].1,
            style,
            color,
            blend,
        )?;
        self.line_styled_basic(
            points[1].0,
            points[1].1,
            points[2].0,
            points[2].1,
            style,
            color,
            blend,
        )?;
        self.line_styled_basic(
            points[2].0,
            points[2].1,
            points[3].0,
            points[3].1,
            style,
            color,
            blend,
        )?;
        self.line_styled_basic(
            points[3].0,
            points[3].1,
            points[0].0,
            points[0].1,
            style,
            color,
            blend,
        )
    }

    pub fn blit_basic(
        &mut self,
        src_rect: Rect,
        dst_rect: Rect,
        blend: Blend,
        alpha_mode: AlphaMode,
        opacity: u8,
    ) -> FgfxResult<()> {
        let src_rect = src_rect.normalize();
        let dst_rect = dst_rect.normalize();
        if src_rect.is_empty() || dst_rect.is_empty() {
            return Err(FgfxError::invalid("nemap blit rectangle is empty"));
        }

        let scale_x = src_rect.w as f32 / dst_rect.w as f32;
        let scale_y = src_rect.h as f32 / dst_rect.h as f32;
        let translate_x = -(dst_rect.x as f32 * scale_x) + src_rect.x as f32;
        let translate_y = -(dst_rect.y as f32 * scale_y) + src_rect.y as f32;

        self.write_matrix2x3(scale_x, 0.0, translate_x, 0.0, scale_y, translate_y)?;
        self.texture_opacity_blend(blend, alpha_mode, opacity)?;
        self.draw_box(dst_rect)
    }

    pub fn blit_affine_basic(
        &mut self,
        dst_to_src: Transform2d,
        dst_rect: Rect,
        blend: Blend,
        alpha_mode: AlphaMode,
        opacity: u8,
    ) -> FgfxResult<()> {
        let dst_rect = dst_rect.normalize();
        if dst_rect.is_empty() {
            return Err(FgfxError::invalid("nemap affine blit rectangle is empty"));
        }

        self.write_matrix2x3(
            fixed16_to_float(dst_to_src.m00),
            fixed16_to_float(dst_to_src.m01),
            fixed16_to_float(dst_to_src.m02),
            fixed16_to_float(dst_to_src.m10),
            fixed16_to_float(dst_to_src.m11),
            fixed16_to_float(dst_to_src.m12),
        )?;
        self.texture_opacity_blend(blend, alpha_mode, opacity)?;
        self.draw_box(dst_rect)
    }

    pub fn mask_blend_basic(
        &mut self,
        mask_rect: Rect,
        dst_rect: Rect,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        let mask_rect = mask_rect.normalize();
        let dst_rect = dst_rect.normalize();
        if mask_rect.is_empty() || dst_rect.is_empty() {
            return Err(FgfxError::invalid("nemap mask blend rectangle is empty"));
        }

        let scale_x = mask_rect.w as f32 / dst_rect.w as f32;
        let scale_y = mask_rect.h as f32 / dst_rect.h as f32;
        let translate_x = -(dst_rect.x as f32 * scale_x) + mask_rect.x as f32;
        let translate_y = -(dst_rect.y as f32 * scale_y) + mask_rect.y as f32;

        self.write_matrix2x3(scale_x, 0.0, translate_x, 0.0, scale_y, translate_y)?;
        self.set_tex_color(color)?;
        self.write(
            regs::REG_ROPBLENDER_BLEND_MODE,
            regs::mask_blend_from_fgfx(blend)?,
        )?;
        self.draw_box(dst_rect)
    }

    pub fn mask_blend_transformed_basic(
        &mut self,
        target_to_mask: Transform2d,
        dst_rect: Rect,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        let dst_rect = dst_rect.normalize();
        if dst_rect.is_empty() {
            return Err(FgfxError::invalid(
                "nemap transformed mask blend rectangle is empty",
            ));
        }

        self.write_matrix2x3(
            fixed16_to_float(target_to_mask.m00),
            fixed16_to_float(target_to_mask.m01),
            fixed16_to_float(target_to_mask.m02),
            fixed16_to_float(target_to_mask.m10),
            fixed16_to_float(target_to_mask.m11),
            fixed16_to_float(target_to_mask.m12),
        )?;
        self.set_tex_color(color)?;
        self.write(
            regs::REG_ROPBLENDER_BLEND_MODE,
            regs::mask_blend_from_fgfx(blend)?,
        )?;
        self.draw_box(dst_rect)
    }

    pub fn byte_len(&self) -> FgfxResult<usize> {
        self.writes
            .len()
            .checked_mul(2)
            .and_then(|words| words.checked_mul(std::mem::size_of::<u32>()))
            .ok_or_else(|| FgfxError::invalid("nemap command stream byte length overflow"))
    }

    pub fn to_le_bytes(&self) -> FgfxResult<Vec<u8>> {
        if self.overflow {
            return Err(FgfxError::overflow("nemap command stream overflow"));
        }

        let mut bytes = vec![0u8; self.byte_len()?];
        for (index, write) in self.writes.iter().enumerate() {
            let base = index * 8;
            bytes[base..base + 4].copy_from_slice(&write.reg.to_le_bytes());
            bytes[base + 4..base + 8].copy_from_slice(&write.value.to_le_bytes());
        }
        Ok(bytes)
    }

    pub fn submit<P: NemapPlatform>(
        &self,
        platform: &mut P,
        wait_completion: bool,
        timeout_ms: u32,
    ) -> FgfxResult<()> {
        let encoded = self.to_le_bytes()?;
        if encoded.is_empty() {
            return Ok(());
        }

        let mut memory = platform.cmd_alloc(encoded.len())?;
        if memory.bytes.len() < encoded.len() {
            return Err(FgfxError::invalid("nemap command memory is too small"));
        }

        memory.bytes[..encoded.len()].copy_from_slice(&encoded);
        platform.cmd_upload(&memory, encoded.len())?;
        platform.cache_clean(memory.bytes.as_ptr(), encoded.len())?;
        platform.submit(memory.bus_addr, encoded.len())?;
        if wait_completion {
            platform.wait(timeout_ms)?;
        }
        Ok(())
    }

    fn write_clip(&mut self, min_reg: u32, max_reg: u32, rect: Rect) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() {
            return Err(FgfxError::invalid("nemap clip rectangle is empty"));
        }

        let x0 = rect.x.max(0);
        let y0 = rect.y.max(0);
        self.write(min_reg, regs::pack_xy(x0, y0))?;
        self.write(max_reg, regs::pack_xy(rect.x + rect.w, rect.y + rect.h))
    }

    fn draw_box_flags(&mut self, rect: Rect, flags: u32) -> FgfxResult<()> {
        let rect = rect.normalize();
        if rect.is_empty() {
            return Err(FgfxError::invalid("nemap draw rectangle is empty"));
        }

        self.write(regs::REG_DRAW_STARTXY, regs::pack_xy(rect.x, rect.y))?;
        self.write(
            regs::REG_DRAW_ENDXY,
            regs::pack_xy(rect.x + rect.w, rect.y + rect.h),
        )?;
        self.write_hold(regs::REG_DRAW_CMD_NOHOLD, flags | regs::DRAW_BOX)
    }

    fn draw_box(&mut self, rect: Rect) -> FgfxResult<()> {
        self.draw_box_flags(rect, 0)
    }

    fn draw_quad_flags(
        &mut self,
        p0: (u32, u32),
        p1: (u32, u32),
        p2: (u32, u32),
        p3: (u32, u32),
        flags: u32,
    ) -> FgfxResult<()> {
        self.write(regs::REG_DRAW_PT0_X, p0.0)?;
        self.write(regs::REG_DRAW_PT0_Y, p0.1)?;
        self.write(regs::REG_DRAW_PT1_X, p1.0)?;
        self.write(regs::REG_DRAW_PT1_Y, p1.1)?;
        self.write(regs::REG_DRAW_PT2_X, p2.0)?;
        self.write(regs::REG_DRAW_PT2_Y, p2.1)?;
        self.write(regs::REG_DRAW_PT3_X, p3.0)?;
        self.write(regs::REG_DRAW_PT3_Y, p3.1)?;
        self.write_hold(regs::REG_DRAW_CMD_NOHOLD, flags | regs::DRAW_QUAD)
    }

    fn draw_quad(
        &mut self,
        p0: (u32, u32),
        p1: (u32, u32),
        p2: (u32, u32),
        p3: (u32, u32),
    ) -> FgfxResult<()> {
        self.draw_quad_flags(p0, p1, p2, p3, 0)
    }

    #[allow(clippy::too_many_arguments)]
    fn write_gradient(
        &mut self,
        r_init: i32,
        g_init: i32,
        b_init: i32,
        a_init: i32,
        r_dx: i32,
        r_dy: i32,
        g_dx: i32,
        g_dy: i32,
        b_dx: i32,
        b_dy: i32,
        a_dx: i32,
        a_dy: i32,
    ) -> FgfxResult<()> {
        self.write(regs::REG_RED_INIT, r_init as u32)?;
        self.write(regs::REG_GRE_INIT, g_init as u32)?;
        self.write(regs::REG_BLU_INIT, b_init as u32)?;
        self.write(regs::REG_ALF_INIT, a_init as u32)?;
        self.write(regs::REG_RED_DX, r_dx as u32)?;
        self.write(regs::REG_RED_DY, r_dy as u32)?;
        self.write(regs::REG_GRE_DX, g_dx as u32)?;
        self.write(regs::REG_GRE_DY, g_dy as u32)?;
        self.write(regs::REG_BLU_DX, b_dx as u32)?;
        self.write(regs::REG_BLU_DY, b_dy as u32)?;
        self.write(regs::REG_ALF_DX, a_dx as u32)?;
        self.write(regs::REG_ALF_DY, a_dy as u32)
    }

    fn texture_opacity_blend(
        &mut self,
        blend: Blend,
        alpha_mode: AlphaMode,
        opacity: u8,
    ) -> FgfxResult<()> {
        let nemap_blend = regs::blend_from_fgfx(blend)?;
        if opacity == 255 {
            return self.write(regs::REG_ROPBLENDER_BLEND_MODE, nemap_blend);
        }

        self.set_const_color(1, Color::rgba(opacity, opacity, opacity, opacity))?;
        self.write(regs::REG_ROPBLENDER_BLEND_MODE, nemap_blend)?;
        self.matmul_bypass(false)?;

        let r1 = if blend == Blend::Add || alpha_mode == AlphaMode::Premultiplied {
            17u32
        } else {
            29u32
        };
        let a1 = 12u32;
        let a_mul = 3u32;
        let shader = [
            0x080c_0000u32 | 2u32,
            0x0000_2004u32 | 0x8000_0000u32 | (r1 << 14) | (a1 << 5) | a_mul,
        ];
        self.load_frag_shader(&shader, 0)?;
        self.set_frag_ptr(regs::TEXTURE_OPACITY_CODEPTR)
    }

    fn draw_line(&mut self, x0: i32, y0: i32, x1: i32, y1: i32) -> FgfxResult<()> {
        self.write(regs::REG_DRAW_STARTXY, regs::pack_xy(x0, y0))?;
        self.write(regs::REG_DRAW_ENDXY, regs::pack_xy(x1, y1))?;
        self.write_hold(regs::REG_DRAW_CMD_NOHOLD, regs::DRAW_LINE)
    }

    fn draw_span(&mut self, y: i32, x0: i32, x1: i32) -> FgfxResult<()> {
        if x1 < x0 {
            return Ok(());
        }

        self.draw_line(x0, y, x1, y)
    }

    fn set_draw_color_blend(&mut self, color: Color, blend: Blend) -> FgfxResult<()> {
        self.write(
            regs::REG_ROPBLENDER_BLEND_MODE,
            regs::blend_from_fgfx(blend)?,
        )?;
        self.write(regs::REG_DRAW_COLOR, regs::pack_rgba(color))
    }

    fn write_matrix2x3(
        &mut self,
        m00: f32,
        m01: f32,
        m02: f32,
        m10: f32,
        m11: f32,
        m12: f32,
    ) -> FgfxResult<()> {
        self.write(regs::REG_MM12, m12.to_bits())?;
        self.write(regs::REG_MM02, m02.to_bits())?;
        self.write(regs::REG_MM00, m00.to_bits())?;
        self.write(regs::REG_MM01, m01.to_bits())?;
        self.write(regs::REG_MM10, m10.to_bits())?;
        self.write(regs::REG_MM11, m11.to_bits())
    }
}

fn fixed16_to_float(value: i32) -> f32 {
    value as f32 / 65_536.0
}

fn f2fx(value: f32) -> u32 {
    (value * 65_536.0 + 0.5) as i32 as u32
}

fn f2fx_i32(value: f32) -> i32 {
    let bias = if value >= 0.0 { 0.5 } else { -0.5 };
    (value * 65_536.0 + bias) as i32
}

fn fixed_round_to_i32(value: u32) -> i32 {
    ((value as i32 as i64 + 0x8000) >> 16) as i32
}

fn quad_start(p0: (u32, u32), p1: (u32, u32), p2: (u32, u32), p3: (u32, u32)) -> (i32, i32) {
    let points = [p0, p1, p2, p3].map(|p| (fixed_round_to_i32(p.0), fixed_round_to_i32(p.1)));
    let mut best = points[0];
    for point in points.iter().skip(1) {
        if point.1 < best.1 || (point.1 == best.1 && point.0 < best.0) {
            best = *point;
        }
    }
    (best.0.max(0), best.1.max(0))
}

fn gradient_channel_init(c0: u8, c1: u8, local_offset: f32, den: i32) -> i32 {
    let span = c1 as f32 - c0 as f32;
    f2fx_i32(c0 as f32 + span * local_offset / den as f32)
}

fn gradient_channel_delta(c0: u8, c1: u8, axis_step: i32, den: i32) -> i32 {
    let span = c1 as f32 - c0 as f32;
    f2fx_i32(span * fixed16_to_float(axis_step) / den as f32)
}

fn clamp_i64_to_i32(value: i64) -> i32 {
    value.clamp(i32::MIN as i64, i32::MAX as i64) as i32
}

fn transform_fixed_point(transform: Transform2d, x: i64, y: i64) -> (u32, u32) {
    let out_x = ((transform.m00 as i64 * x) >> 16)
        + ((transform.m01 as i64 * y) >> 16)
        + transform.m02 as i64;
    let out_y = ((transform.m10 as i64 * x) >> 16)
        + ((transform.m11 as i64 * y) >> 16)
        + transform.m12 as i64;
    (
        clamp_i64_to_i32(out_x) as u32,
        clamp_i64_to_i32(out_y) as u32,
    )
}

fn inset_rect(rect: Rect, inset: i32) -> Rect {
    let rect = rect.normalize();
    Rect::new(
        rect.x + inset,
        rect.y + inset,
        rect.w - (inset * 2),
        rect.h - (inset * 2),
    )
}

fn clamped_radius(rect: Rect, radius: i32) -> i32 {
    radius.max(0).min(rect.w.min(rect.h) / 2)
}

fn corner_inset(radius: i32, distance_from_edge: i32) -> i32 {
    if radius <= 0 || distance_from_edge < 0 || distance_from_edge >= radius {
        return 0;
    }

    let center = radius as f32 - 0.5;
    let dy = center - (distance_from_edge as f32 + 0.5);
    let arc = (center * center - dy * dy).max(0.0);
    let dx = arc.sqrt();
    (center - dx).ceil().max(0.0).min(radius as f32) as i32
}

fn rounded_rect_inset(radius: i32, row: i32, height: i32) -> i32 {
    if row < radius {
        corner_inset(radius, row)
    } else if row >= height - radius {
        corner_inset(radius, height - 1 - row)
    } else {
        0
    }
}

fn rounded_rect_span(rect: Rect, radius: i32, row: i32) -> Option<(i32, i32)> {
    if row < 0 || row >= rect.h {
        return None;
    }

    let inset = rounded_rect_inset(radius, row, rect.h);
    let x0 = rect.x + inset;
    let x1 = rect.x + rect.w - 1 - inset;
    (x0 <= x1).then_some((x0, x1))
}

fn rounded_rect_radii_span(rect: Rect, radii: CornerRadii, row: i32) -> Option<(i32, i32)> {
    if row < 0 || row >= rect.h {
        return None;
    }

    let left_inset = if row < radii.top_left {
        corner_inset(radii.top_left, row)
    } else if row >= rect.h - radii.bottom_left {
        corner_inset(radii.bottom_left, rect.h - 1 - row)
    } else {
        0
    };

    let right_inset = if row < radii.top_right {
        corner_inset(radii.top_right, row)
    } else if row >= rect.h - radii.bottom_right {
        corner_inset(radii.bottom_right, rect.h - 1 - row)
    } else {
        0
    };

    let x0 = rect.x + left_inset;
    let x1 = rect.x + rect.w - 1 - right_inset;
    (x0 <= x1).then_some((x0, x1))
}

fn ellipse_span(rect: Rect, y: i32) -> Option<(i32, i32)> {
    let rect = rect.normalize();
    if rect.is_empty() || y < rect.y || y >= rect.y + rect.h {
        return None;
    }

    let rx = rect.w as f32 * 0.5;
    let ry = rect.h as f32 * 0.5;
    let cx = rect.x as f32 + rx;
    let cy = rect.y as f32 + ry;
    let py = y as f32 + 0.5;
    let norm_y = (py - cy) / ry;
    let inside = 1.0 - (norm_y * norm_y);
    if inside < 0.0 {
        return None;
    }

    let dx = rx * inside.sqrt();
    let x0 = (cx - dx - 0.5).ceil() as i32;
    let x1 = (cx + dx - 0.5).floor() as i32;
    (x0 <= x1).then_some((x0, x1))
}

fn texture_regs(slot: u32) -> FgfxResult<(u32, u32)> {
    match slot {
        0 => Ok((regs::REG_TEX0_BASE, regs::REG_TEX0_BASE_H)),
        1 => Ok((regs::REG_TEX1_BASE, regs::REG_TEX1_BASE_H)),
        2 => Ok((regs::REG_TEX2_BASE, regs::REG_TEX2_BASE_H)),
        3 => Ok((regs::REG_TEX3_BASE, regs::REG_TEX3_BASE_H)),
        _ => Err(FgfxError::invalid("nemap texture slot is out of range")),
    }
}
