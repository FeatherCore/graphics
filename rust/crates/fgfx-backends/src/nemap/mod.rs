//! FGFX source note / FGFX 源码说明:
//! Rust NEMAP command encoder and platform-submit scaffold.
//! Rust NEMAP 命令编码与 platform-submit scaffold。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use fgfx_core::*;

pub mod command_stream;
pub mod platform;
pub mod profile;
pub mod regs;

pub use command_stream::{NemapCommandStream, NemapRegisterWrite};
pub use platform::{
    ack_system_interrupt as platform_ack_system_interrupt, clear_status as platform_clear_status,
    configure_bus_error_mask as platform_configure_bus_error_mask,
    disable_interrupts as platform_disable_interrupts, prepare as platform_prepare,
    read_system_interrupt as platform_read_system_interrupt,
    submit_preflight as platform_submit_preflight, NemapCommandMemory, NemapPlatform, NullPlatform,
    Stm32Gpu2dIo, Stm32MemoryRange, Stm32Platform,
};
pub use profile::{NemapFeatureFlags, NemapIpProfile};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum NemapCommandKind {
    SetTarget,
    SetClip,
    Fill,
    FillQuad,
    StrokeRect,
    StrokeRectTransformed,
    StrokeRectStyled,
    Line,
    LineStyled,
    Blit,
    BlitAffine,
    Gradient,
    GradientQuad,
    MaskBlend,
    FillRoundedRect,
    FillRoundedRectRadii,
    StrokeRoundedRect,
    StrokeRoundedRectRadii,
    FillEllipse,
    StrokeEllipse,
    StrokeEllipseStyled,
    Barrier,
    SoftwareHandoff,
    FallbackSurface,
    Composite,
    Unsupported,
    Overflow,
}

#[derive(Clone, Debug)]
pub struct NemapCommand {
    pub kind: NemapCommandKind,
    pub op_index: u32,
    pub op_count: u32,
    pub rect: Rect,
    pub src_rect: Rect,
    pub dst_rect: Rect,
    pub transform: Transform2d,
    pub src_resource_id: u64,
    pub mask_resource_id: u64,
    pub src_surface: Option<Surface>,
    pub mask_surface: Option<Surface>,
    pub color: Color,
    pub c0: Color,
    pub c1: Color,
    pub blend: Blend,
    pub filter: Filter,
    pub alpha_mode: AlphaMode,
    pub opacity: u8,
    pub barrier: Option<BarrierOp>,
    pub thickness: i32,
    pub style: StrokeStyle,
    pub radius: i32,
    pub radii: CornerRadii,
    pub x0: i32,
    pub y0: i32,
    pub x1: i32,
    pub y1: i32,
    pub vertical: bool,
    pub surface_id: u32,
    pub format: Format,
    pub stride: u32,
    pub estimated_bytes: u32,
    pub backend_kind: PlannedBackend,
}

impl NemapCommand {
    fn new(kind: NemapCommandKind) -> Self {
        Self {
            kind,
            op_index: 0,
            op_count: 0,
            rect: Rect::default(),
            src_rect: Rect::default(),
            dst_rect: Rect::default(),
            transform: Transform2d::identity(),
            src_resource_id: 0,
            mask_resource_id: 0,
            src_surface: None,
            mask_surface: None,
            color: Color::default(),
            c0: Color::default(),
            c1: Color::default(),
            blend: Blend::Replace,
            filter: Filter::Nearest,
            alpha_mode: AlphaMode::Straight,
            opacity: 255,
            barrier: None,
            thickness: 0,
            style: StrokeStyle::default(),
            radius: 0,
            radii: CornerRadii::default(),
            x0: 0,
            y0: 0,
            x1: 0,
            y1: 0,
            vertical: false,
            surface_id: 0,
            format: Format::Rgba8888,
            stride: 0,
            estimated_bytes: 0,
            backend_kind: PlannedBackend::Native,
        }
    }
}

#[derive(Clone, Debug)]
pub struct NemapCommandBuffer {
    pub commands: Vec<NemapCommand>,
    pub capacity: usize,
    pub overflow: bool,
}

impl NemapCommandBuffer {
    pub fn new(capacity: usize) -> Self {
        Self {
            commands: Vec::with_capacity(capacity),
            capacity,
            overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.commands.clear();
        self.overflow = false;
    }

    fn mark_overflow(&mut self) {
        if self.overflow {
            return;
        }

        self.overflow = true;
        let command = NemapCommand::new(NemapCommandKind::Overflow);
        if self.commands.len() < self.capacity {
            self.commands.push(command);
        } else if self.capacity > 0 {
            self.commands[self.capacity - 1] = command;
        }
    }

    fn push(&mut self, command: NemapCommand) {
        if self.overflow {
            return;
        }

        if self.commands.len() >= self.capacity {
            self.mark_overflow();
            return;
        }

        self.commands.push(command);
    }

    pub fn encode_to_stream<P: NemapPlatform>(
        &self,
        platform: &mut P,
        target: &Surface,
        stream: &mut NemapCommandStream,
    ) -> FgfxResult<()> {
        if self.overflow {
            return Err(FgfxError::overflow("nemap command buffer overflow"));
        }

        for command in &self.commands {
            match command.kind {
                NemapCommandKind::SetTarget => {
                    let bus = nemap_surface_bus(platform, target)?;
                    stream.bind_target(bus, target)?;
                }
                NemapCommandKind::SetClip => {
                    stream.set_clip(command.rect)?;
                }
                NemapCommandKind::Fill => {
                    stream.fill_rect_basic(command.rect, command.color, command.blend)?;
                }
                NemapCommandKind::FillQuad => {
                    stream.fill_rect_transformed_basic(
                        command.rect,
                        command.transform,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::StrokeRect => {
                    stream.stroke_rect_basic(
                        command.rect,
                        command.thickness,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::StrokeRectTransformed => {
                    stream.stroke_rect_transformed_basic(
                        command.rect,
                        command.thickness,
                        command.transform,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::StrokeRectStyled => {
                    stream.stroke_rect_styled_basic(
                        command.rect,
                        command.transform,
                        command.style,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::FillRoundedRect => {
                    stream.fill_rounded_rect_basic(
                        command.rect,
                        command.radius,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::FillRoundedRectRadii => {
                    stream.fill_rounded_rect_radii_basic(
                        command.rect,
                        command.radii,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::StrokeRoundedRect => {
                    stream.stroke_rounded_rect_basic(
                        command.rect,
                        command.radius,
                        command.thickness,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::StrokeRoundedRectRadii => {
                    stream.stroke_rounded_rect_radii_basic(
                        command.rect,
                        command.radii,
                        command.style,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::FillEllipse => {
                    stream.fill_ellipse_basic(command.rect, command.color, command.blend)?;
                }
                NemapCommandKind::StrokeEllipse => {
                    stream.stroke_ellipse_basic(
                        command.rect,
                        command.thickness,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::StrokeEllipseStyled => {
                    stream.stroke_ellipse_styled_basic(
                        command.rect,
                        command.style,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::Line => {
                    stream.line_basic(
                        command.x0,
                        command.y0,
                        command.x1,
                        command.y1,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::LineStyled => {
                    stream.line_styled_basic(
                        command.x0,
                        command.y0,
                        command.x1,
                        command.y1,
                        command.style,
                        command.color,
                        command.blend,
                    )?;
                }
                NemapCommandKind::Gradient => {
                    stream.gradient_rect_basic(
                        command.rect,
                        command.c0,
                        command.c1,
                        command.vertical,
                        command.blend,
                    )?;
                }
                NemapCommandKind::GradientQuad => {
                    stream.gradient_rect_transformed_basic(
                        command.rect,
                        command.transform,
                        command.c0,
                        command.c1,
                        command.vertical,
                        command.blend,
                    )?;
                }
                NemapCommandKind::Blit => {
                    if command.alpha_mode != AlphaMode::Straight
                        && command.alpha_mode != AlphaMode::Premultiplied
                    {
                        return Err(FgfxError::unsupported(
                            "nemap register-stream blit requires supported texture alpha mode",
                        ));
                    }

                    let src = command.src_surface.as_ref().ok_or_else(|| {
                        FgfxError::invalid("nemap blit command has no source surface")
                    })?;
                    let bus = nemap_surface_bus(platform, src)?;
                    stream.bind_surface(1, bus, src, command.filter)?;
                    stream.blit_basic(
                        command.src_rect,
                        command.dst_rect,
                        command.blend,
                        command.alpha_mode,
                        command.opacity,
                    )?;
                }
                NemapCommandKind::BlitAffine => {
                    if command.alpha_mode != AlphaMode::Straight
                        && command.alpha_mode != AlphaMode::Premultiplied
                    {
                        return Err(FgfxError::unsupported(
                            "nemap register-stream affine blit requires supported texture alpha mode",
                        ));
                    }

                    let src = command.src_surface.as_ref().ok_or_else(|| {
                        FgfxError::invalid("nemap affine blit command has no source surface")
                    })?;
                    let bus = nemap_surface_bus(platform, src)?;
                    stream.bind_surface(1, bus, src, command.filter)?;
                    stream.blit_affine_basic(
                        command.transform,
                        command.dst_rect,
                        command.blend,
                        command.alpha_mode,
                        command.opacity,
                    )?;
                }
                NemapCommandKind::MaskBlend => {
                    let mask = command.mask_surface.as_ref().ok_or_else(|| {
                        FgfxError::invalid("nemap mask blend command has no mask surface")
                    })?;
                    if mask.format != Format::A8 {
                        return Err(FgfxError::unsupported(
                            "nemap register-stream mask blend requires an A8 mask",
                        ));
                    }

                    let bus = nemap_surface_bus(platform, mask)?;
                    stream.bind_surface(1, bus, mask, Filter::Nearest)?;
                    if command.transform == Transform2d::identity() {
                        stream.mask_blend_basic(
                            command.src_rect,
                            command.dst_rect,
                            command.color,
                            command.blend,
                        )?;
                    } else {
                        stream.mask_blend_transformed_basic(
                            command.transform,
                            command.dst_rect,
                            command.color,
                            command.blend,
                        )?;
                    }
                }
                NemapCommandKind::Barrier => {}
                NemapCommandKind::Overflow => {
                    return Err(FgfxError::overflow("nemap command buffer overflow"));
                }
                _ => {
                    return Err(FgfxError::unsupported(
                        "nemap command is not register-stream encodable yet",
                    ));
                }
            }
        }

        if stream.overflow {
            Err(FgfxError::overflow("nemap command stream overflow"))
        } else {
            Ok(())
        }
    }
}

fn nemap_surface_bus<P: NemapPlatform>(platform: &mut P, surface: &Surface) -> FgfxResult<usize> {
    if surface.pixels.is_empty() {
        return Err(FgfxError::invalid("nemap surface has no pixel storage"));
    }

    platform.addr_to_bus(surface.pixels.as_ptr())
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct NemapBackend {
    name: &'static str,
    caps: Caps,
    profile: Option<NemapIpProfile>,
}

#[derive(Clone, Debug)]
struct NemapEncodeState {
    state: RenderState2d,
    stack: Vec<RenderState2d>,
    replay_index: usize,
    target_bounds: Rect,
    active_clip: Option<Rect>,
}

impl NemapEncodeState {
    fn new(target: &Surface) -> Self {
        Self {
            state: RenderState2d {
                clip: target.bounds(),
                transform: Transform2d::identity(),
                opacity: 255,
            },
            stack: Vec::new(),
            replay_index: 0,
            target_bounds: target.bounds(),
            active_clip: None,
        }
    }

    fn reset(&mut self, target: &Surface) {
        *self = Self::new(target);
    }

    fn set_pass_clip(&mut self, clip: Rect) {
        self.active_clip = Some(clip);
    }

    fn emit_clip_if_changed(
        &mut self,
        commands: &mut NemapCommandBuffer,
        clip: Rect,
        op_index: u32,
    ) {
        if self.active_clip == Some(clip) {
            return;
        }

        let mut command = NemapCommand::new(NemapCommandKind::SetClip);
        command.rect = clip;
        command.op_index = op_index;
        command.op_count = 1;
        commands.push(command);
        self.active_clip = Some(clip);
    }

    fn apply_state_command(
        &mut self,
        command: &Command,
        commands: &mut NemapCommandBuffer,
        op_index: u32,
    ) -> FgfxResult<()> {
        match command {
            Command::PushState => {
                if self.stack.len() >= FGFX_STATE_STACK_MAX {
                    return Err(FgfxError::overflow("nemap state stack overflow"));
                }
                self.stack.push(self.state);
            }
            Command::PopState => {
                let Some(restored) = self.stack.pop() else {
                    return Err(FgfxError::invalid("nemap state stack underflow"));
                };
                self.state = restored;
                self.emit_clip_if_changed(commands, self.state.clip, op_index);
            }
            Command::ClipRect { rect } => {
                let clip = self
                    .state
                    .transform
                    .rect_bounds(*rect)
                    .intersection(self.target_bounds);
                self.state.clip = self.state.clip.intersection(clip);
                self.emit_clip_if_changed(commands, self.state.clip, op_index);
            }
            Command::SetTransform { transform } => {
                self.state.transform = *transform;
            }
            Command::ConcatTransform { transform } => {
                self.state.transform = self.state.transform.multiply(*transform);
            }
            Command::ResetTransform => {
                self.state.transform = Transform2d::identity();
            }
            Command::SetOpacity { opacity } => {
                self.state.opacity = *opacity;
            }
            Command::BeginLayer { .. } | Command::EndLayer => {}
            _ => return Err(FgfxError::unsupported("nemap unsupported state command")),
        }
        Ok(())
    }

    fn replay_until(
        &mut self,
        list: &DisplayList,
        commands: &mut NemapCommandBuffer,
        op_index: usize,
    ) -> FgfxResult<()> {
        while self.replay_index < op_index {
            if let Some(command) = list.commands.get(self.replay_index) {
                if nemap_command_is_state(command) {
                    self.apply_state_command(command, commands, self.replay_index as u32)?;
                }
            }
            self.replay_index += 1;
        }
        Ok(())
    }

    fn advance_past(&mut self, op_index: usize) {
        self.replay_index = op_index + 1;
    }
}

fn nemap_command_is_state(command: &Command) -> bool {
    matches!(
        command,
        Command::PushState
            | Command::PopState
            | Command::ClipRect { .. }
            | Command::SetTransform { .. }
            | Command::ConcatTransform { .. }
            | Command::ResetTransform
            | Command::SetOpacity { .. }
            | Command::BeginLayer { .. }
            | Command::EndLayer
    )
}

fn nemap_command_is_2d_draw(command: &Command) -> bool {
    matches!(
        command,
        Command::FillRect { .. }
            | Command::StrokeRect { .. }
            | Command::StrokeRectStyled { .. }
            | Command::FillRoundedRect { .. }
            | Command::FillRoundedRectRadii { .. }
            | Command::StrokeRoundedRect { .. }
            | Command::StrokeRoundedRectRadii { .. }
            | Command::FillEllipse { .. }
            | Command::StrokeEllipse { .. }
            | Command::StrokeEllipseStyled { .. }
            | Command::Line { .. }
            | Command::LineStyled { .. }
            | Command::GradientRect { .. }
            | Command::Blit { .. }
            | Command::BlitAffine { .. }
            | Command::MaskBlend { .. }
            | Command::FillPath { .. }
            | Command::StrokePath { .. }
            | Command::StrokePathStyled { .. }
    )
}

fn nemap_apply_opacity(
    mut color: Color,
    opacity: u8,
    blend: Blend,
    alpha_mode: AlphaMode,
) -> Color {
    if opacity == 255 {
        return color;
    }
    if blend == Blend::Add || alpha_mode == AlphaMode::Premultiplied {
        color.r = ((color.r as u16 * opacity as u16 + 127) / 255) as u8;
        color.g = ((color.g as u16 * opacity as u16 + 127) / 255) as u8;
        color.b = ((color.b as u16 * opacity as u16 + 127) / 255) as u8;
    }
    color.a = ((color.a as u16 * opacity as u16 + 127) / 255) as u8;
    color
}

fn clamp_i64_to_i32(value: i64) -> i32 {
    value.clamp(i32::MIN as i64, i32::MAX as i64) as i32
}

fn nemap_blit_dst_to_src_transform(src_rect: Rect, dst_rect: Rect) -> Option<Transform2d> {
    let src_rect = src_rect.normalize();
    let dst_rect = dst_rect.normalize();
    if src_rect.is_empty() || dst_rect.is_empty() {
        return None;
    }

    let scale_x = ((src_rect.w as i64) << 16) / dst_rect.w as i64;
    let scale_y = ((src_rect.h as i64) << 16) / dst_rect.h as i64;
    let translate_x = ((src_rect.x as i64) << 16) - scale_x * dst_rect.x as i64;
    let translate_y = ((src_rect.y as i64) << 16) - scale_y * dst_rect.y as i64;

    Some(Transform2d {
        m00: clamp_i64_to_i32(scale_x),
        m01: 0,
        m02: clamp_i64_to_i32(translate_x),
        m10: 0,
        m11: clamp_i64_to_i32(scale_y),
        m12: clamp_i64_to_i32(translate_y),
    })
}

fn nemap_transform_point(transform: Transform2d, x: i32, y: i32) -> (i32, i32) {
    let fx = (x as i64) << 16;
    let fy = (y as i64) << 16;
    let tx = ((transform.m00 as i64 * fx) >> 16)
        + ((transform.m01 as i64 * fy) >> 16)
        + transform.m02 as i64
        + 0x8000;
    let ty = ((transform.m10 as i64 * fx) >> 16)
        + ((transform.m11 as i64 * fy) >> 16)
        + transform.m12 as i64
        + 0x8000;

    (clamp_i64_to_i32(tx >> 16), clamp_i64_to_i32(ty >> 16))
}

struct NemapPlanEncoder<'a> {
    backend: &'a NemapBackend,
    commands: &'a mut NemapCommandBuffer,
    state: NemapEncodeState,
}

impl PlanEncoder for NemapPlanEncoder<'_> {
    fn frame_begin(
        &mut self,
        _list: &DisplayList,
        target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        self.state.reset(target);
        let mut command = NemapCommand::new(NemapCommandKind::SetTarget);
        command.rect = target.bounds();
        command.format = target.format;
        command.stride = target.stride;
        self.commands.push(command);
        PlanEncodeResult::Continue
    }

    fn barrier(
        &mut self,
        _pass_index: usize,
        barrier_index: usize,
        barrier: BarrierOp,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut command = NemapCommand::new(NemapCommandKind::Barrier);
        command.op_index = barrier_index as u32;
        command.barrier = Some(barrier);
        self.commands.push(command);
        PlanEncodeResult::Continue
    }

    fn pass_begin(
        &mut self,
        _pass_index: usize,
        pass: &RenderPass,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        match pass.kind {
            RenderPassKind::Software => {
                let mut command = NemapCommand::new(NemapCommandKind::SoftwareHandoff);
                command.op_index = pass.first_op;
                command.op_count = pass.op_count;
                command.rect = pass.bounds;
                self.commands.push(command);
                PlanEncodeResult::PassConsumed
            }
            RenderPassKind::Unsupported => {
                let mut command = NemapCommand::new(NemapCommandKind::Unsupported);
                command.op_index = pass.first_op;
                command.op_count = pass.op_count;
                command.rect = pass.bounds;
                self.commands.push(command);
                PlanEncodeResult::PassConsumed
            }
            RenderPassKind::Native => {
                if self.backend.caps.clip {
                    let mut command = NemapCommand::new(NemapCommandKind::SetClip);
                    command.rect = pass.bounds;
                    command.op_index = pass.first_op;
                    command.op_count = pass.op_count;
                    self.commands.push(command);
                    self.state.set_pass_clip(pass.bounds);
                }
                PlanEncodeResult::Continue
            }
        }
    }

    fn op(
        &mut self,
        _pass_index: usize,
        op_index: usize,
        pass: &RenderPass,
        op: &Command,
        list: &DisplayList,
        target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut command = NemapCommand::new(NemapCommandKind::SoftwareHandoff);
        command.op_index = op_index as u32;
        command.op_count = 1;
        command.rect = pass.bounds;

        if self
            .state
            .replay_until(list, self.commands, op_index)
            .is_err()
        {
            return PlanEncodeResult::Abort;
        }

        if nemap_command_is_state(op) {
            if self
                .state
                .apply_state_command(op, self.commands, op_index as u32)
                .is_err()
            {
                return PlanEncodeResult::Abort;
            }
            self.state.advance_past(op_index);
            return PlanEncodeResult::Continue;
        }

        if nemap_command_is_2d_draw(op)
            && self.state.state.transform != Transform2d::identity()
            && !matches!(
                op,
                Command::FillRect { .. }
                    | Command::StrokeRect { .. }
                    | Command::Line { .. }
                    | Command::LineStyled { .. }
                    | Command::StrokeRectStyled { .. }
                    | Command::Blit { .. }
                    | Command::MaskBlend { .. }
                    | Command::GradientRect { .. }
            )
        {
            self.commands.push(command);
            self.state.advance_past(op_index);
            return PlanEncodeResult::Continue;
        }

        if matches!(op, Command::Clear { .. }) {
            self.state
                .emit_clip_if_changed(self.commands, pass.bounds, op_index as u32);
        } else if nemap_command_is_2d_draw(op) {
            self.state.emit_clip_if_changed(
                self.commands,
                pass.bounds.intersection(self.state.state.clip),
                op_index as u32,
            );
        }

        match op {
            Command::Clear { color } => {
                command.kind = NemapCommandKind::Fill;
                command.rect = target.bounds();
                command.color = *color;
                command.blend = Blend::Replace;
            }
            Command::FillRect { rect, color, blend } => {
                command.kind = if self.state.state.transform == Transform2d::identity() {
                    NemapCommandKind::Fill
                } else {
                    NemapCommandKind::FillQuad
                };
                command.rect = *rect;
                command.transform = self.state.state.transform;
                command.color = nemap_apply_opacity(
                    *color,
                    self.state.state.opacity,
                    *blend,
                    AlphaMode::Straight,
                );
                command.blend = *blend;
            }
            Command::StrokeRect {
                rect,
                thickness,
                color,
                blend,
            } => {
                command.kind = if self.state.state.transform == Transform2d::identity() {
                    NemapCommandKind::StrokeRect
                } else {
                    NemapCommandKind::StrokeRectTransformed
                };
                command.rect = *rect;
                command.thickness = *thickness;
                command.transform = self.state.state.transform;
                command.color = nemap_apply_opacity(
                    *color,
                    self.state.state.opacity,
                    *blend,
                    AlphaMode::Straight,
                );
                command.blend = *blend;
            }
            Command::StrokeRectStyled {
                rect,
                style,
                color,
                blend,
            } => {
                if nemap_stroke_rect_styled_is_encodable(*style, &self.backend.caps) {
                    command.kind = NemapCommandKind::StrokeRectStyled;
                    command.rect = *rect;
                    command.transform = self.state.state.transform;
                    command.style = *style;
                    command.color = nemap_apply_opacity(
                        *color,
                        self.state.state.opacity,
                        *blend,
                        AlphaMode::Straight,
                    );
                    command.blend = *blend;
                }
            }
            Command::FillRoundedRect {
                rect,
                radius,
                color,
                blend,
            } => {
                command.kind = NemapCommandKind::FillRoundedRect;
                command.rect = *rect;
                command.radius = *radius;
                command.color = nemap_apply_opacity(
                    *color,
                    self.state.state.opacity,
                    *blend,
                    AlphaMode::Straight,
                );
                command.blend = *blend;
            }
            Command::FillRoundedRectRadii {
                rect,
                radii,
                color,
                blend,
            } => {
                command.kind = NemapCommandKind::FillRoundedRectRadii;
                command.rect = *rect;
                command.radii = *radii;
                command.color = nemap_apply_opacity(
                    *color,
                    self.state.state.opacity,
                    *blend,
                    AlphaMode::Straight,
                );
                command.blend = *blend;
            }
            Command::StrokeRoundedRect {
                rect,
                radius,
                thickness,
                color,
                blend,
            } => {
                command.kind = NemapCommandKind::StrokeRoundedRect;
                command.rect = *rect;
                command.radius = *radius;
                command.thickness = *thickness;
                command.color = nemap_apply_opacity(
                    *color,
                    self.state.state.opacity,
                    *blend,
                    AlphaMode::Straight,
                );
                command.blend = *blend;
            }
            Command::StrokeRoundedRectRadii {
                rect,
                radii,
                style,
                color,
                blend,
            } => {
                if self.state.state.transform != Transform2d::identity()
                    || !nemap_rounded_rect_radii_stroke_is_encodable(*style, &self.backend.caps)
                {
                    command.kind = NemapCommandKind::SoftwareHandoff;
                    command.rect = pass.bounds;
                } else {
                    command.kind = NemapCommandKind::StrokeRoundedRectRadii;
                    command.rect = *rect;
                    command.radii = *radii;
                    command.style = *style;
                    command.color = nemap_apply_opacity(
                        *color,
                        self.state.state.opacity,
                        *blend,
                        AlphaMode::Straight,
                    );
                    command.blend = *blend;
                }
            }
            Command::FillEllipse { rect, color, blend } => {
                command.kind = NemapCommandKind::FillEllipse;
                command.rect = *rect;
                command.color = nemap_apply_opacity(
                    *color,
                    self.state.state.opacity,
                    *blend,
                    AlphaMode::Straight,
                );
                command.blend = *blend;
            }
            Command::StrokeEllipse {
                rect,
                thickness,
                color,
                blend,
            } => {
                command.kind = NemapCommandKind::StrokeEllipse;
                command.rect = *rect;
                command.thickness = *thickness;
                command.color = nemap_apply_opacity(
                    *color,
                    self.state.state.opacity,
                    *blend,
                    AlphaMode::Straight,
                );
                command.blend = *blend;
            }
            Command::StrokeEllipseStyled {
                rect,
                style,
                color,
                blend,
            } => {
                if self.state.state.transform != Transform2d::identity()
                    || !nemap_ellipse_stroke_style_is_encodable(*style, &self.backend.caps)
                {
                    command.kind = NemapCommandKind::SoftwareHandoff;
                    command.dst_rect = pass.bounds;
                } else {
                    command.kind = NemapCommandKind::StrokeEllipseStyled;
                    command.rect = *rect;
                    command.style = *style;
                    command.color = nemap_apply_opacity(
                        *color,
                        self.state.state.opacity,
                        *blend,
                        AlphaMode::Straight,
                    );
                    command.blend = *blend;
                }
            }
            Command::Line {
                x0,
                y0,
                x1,
                y1,
                color,
                blend,
            } => {
                command.kind = NemapCommandKind::Line;
                if self.state.state.transform == Transform2d::identity() {
                    command.x0 = *x0;
                    command.y0 = *y0;
                    command.x1 = *x1;
                    command.y1 = *y1;
                } else {
                    let (tx0, ty0) = nemap_transform_point(self.state.state.transform, *x0, *y0);
                    let (tx1, ty1) = nemap_transform_point(self.state.state.transform, *x1, *y1);
                    command.x0 = tx0;
                    command.y0 = ty0;
                    command.x1 = tx1;
                    command.y1 = ty1;
                }
                command.color = nemap_apply_opacity(
                    *color,
                    self.state.state.opacity,
                    *blend,
                    AlphaMode::Straight,
                );
                command.blend = *blend;
            }
            Command::LineStyled {
                x0,
                y0,
                x1,
                y1,
                style,
                color,
                blend,
            } => {
                if nemap_line_styled_is_encodable(*style, &self.backend.caps) {
                    command.kind = NemapCommandKind::LineStyled;
                    if self.state.state.transform == Transform2d::identity() {
                        command.x0 = *x0;
                        command.y0 = *y0;
                        command.x1 = *x1;
                        command.y1 = *y1;
                    } else {
                        let (tx0, ty0) =
                            nemap_transform_point(self.state.state.transform, *x0, *y0);
                        let (tx1, ty1) =
                            nemap_transform_point(self.state.state.transform, *x1, *y1);
                        command.x0 = tx0;
                        command.y0 = ty0;
                        command.x1 = tx1;
                        command.y1 = ty1;
                    }
                    command.style = *style;
                    command.color = nemap_apply_opacity(
                        *color,
                        self.state.state.opacity,
                        *blend,
                        AlphaMode::Straight,
                    );
                    command.blend = *blend;
                }
            }
            Command::Blit {
                src,
                src_rect,
                dst_rect,
                filter,
                blend,
                alpha_mode,
            } => {
                if nemap_blit_is_encodable(op, &self.backend.caps) {
                    if self.state.state.transform == Transform2d::identity() {
                        command.kind = NemapCommandKind::Blit;
                        command.dst_rect = *dst_rect;
                    } else if let (Some(inverse), Some(local_dst_to_src)) = (
                        self.state.state.transform.invert(),
                        nemap_blit_dst_to_src_transform(*src_rect, *dst_rect),
                    ) {
                        command.kind = NemapCommandKind::BlitAffine;
                        command.dst_rect = self.state.state.transform.rect_bounds(*dst_rect);
                        command.transform = local_dst_to_src.multiply(inverse);
                    }

                    if command.kind != NemapCommandKind::SoftwareHandoff {
                        command.src_rect = *src_rect;
                        command.src_resource_id = src.resource_id;
                        command.src_surface = Some(src.clone());
                        command.filter = *filter;
                        command.blend = *blend;
                        command.alpha_mode = *alpha_mode;
                        command.opacity = self.state.state.opacity;
                    }
                }
            }
            Command::BlitAffine {
                src,
                src_rect,
                dst_bounds,
                dst_to_src,
                filter,
                blend,
                alpha_mode,
            } if nemap_blit_affine_is_encodable(op, &self.backend.caps) => {
                command.kind = NemapCommandKind::BlitAffine;
                command.src_rect = *src_rect;
                command.dst_rect = *dst_bounds;
                command.transform = *dst_to_src;
                command.src_resource_id = src.resource_id;
                command.src_surface = Some(src.clone());
                command.filter = *filter;
                command.blend = *blend;
                command.alpha_mode = *alpha_mode;
                command.opacity = self.state.state.opacity;
            }
            Command::GradientRect {
                rect,
                c0,
                c1,
                vertical,
                blend,
            } => {
                if self.state.state.transform == Transform2d::identity() {
                    command.kind = NemapCommandKind::Gradient;
                } else if self.state.state.transform.invert().is_some() {
                    command.kind = NemapCommandKind::GradientQuad;
                    command.transform = self.state.state.transform;
                } else {
                    command.kind = NemapCommandKind::SoftwareHandoff;
                    command.dst_rect = pass.bounds;
                    self.commands.push(command);
                    self.state.advance_past(op_index);
                    return PlanEncodeResult::Continue;
                }
                command.rect = *rect;
                command.c0 =
                    nemap_apply_opacity(*c0, self.state.state.opacity, *blend, AlphaMode::Straight);
                command.c1 =
                    nemap_apply_opacity(*c1, self.state.state.opacity, *blend, AlphaMode::Straight);
                command.vertical = *vertical;
                command.blend = *blend;
            }
            Command::MaskBlend {
                mask,
                mask_rect,
                dst_rect,
                color,
                blend,
            } => {
                if mask.format != Format::A8 {
                    command.kind = NemapCommandKind::SoftwareHandoff;
                    command.dst_rect = pass.bounds;
                    self.commands.push(command);
                    self.state.advance_past(op_index);
                    return PlanEncodeResult::Continue;
                }

                command.kind = NemapCommandKind::MaskBlend;
                command.src_rect = *mask_rect;
                if self.state.state.transform == Transform2d::identity() {
                    command.dst_rect = *dst_rect;
                    command.transform = Transform2d::identity();
                } else if let (Some(inverse), Some(local_dst_to_mask)) = (
                    self.state.state.transform.invert(),
                    nemap_blit_dst_to_src_transform(*mask_rect, *dst_rect),
                ) {
                    command.dst_rect = self.state.state.transform.rect_bounds(*dst_rect);
                    command.transform = local_dst_to_mask.multiply(inverse);
                } else {
                    command.kind = NemapCommandKind::SoftwareHandoff;
                    command.dst_rect = pass.bounds;
                    self.commands.push(command);
                    self.state.advance_past(op_index);
                    return PlanEncodeResult::Continue;
                }
                command.mask_resource_id = mask.resource_id;
                command.mask_surface = Some(mask.clone());
                command.color = nemap_apply_opacity(
                    *color,
                    self.state.state.opacity,
                    *blend,
                    AlphaMode::Straight,
                );
                command.blend = *blend;
            }
            _ => {}
        }

        self.commands.push(command);
        self.state.advance_past(op_index);
        PlanEncodeResult::Continue
    }

    fn fallback_surface(
        &mut self,
        _surface_index: usize,
        surface: &FallbackSurface,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut command = NemapCommand::new(NemapCommandKind::FallbackSurface);
        command.surface_id = surface.id;
        command.rect = surface.bounds;
        command.format = surface.format;
        command.stride = surface.stride;
        command.estimated_bytes = surface.estimated_bytes;
        command.op_index = surface.producer_pass_index;
        command.op_count = surface.composite_pass_index;
        self.commands.push(command);
        PlanEncodeResult::Continue
    }

    fn synthetic_composite(
        &mut self,
        _composite_index: usize,
        composite: &SyntheticComposite,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut command = NemapCommand::new(NemapCommandKind::Composite);
        command.surface_id = composite.source_surface_id;
        command.rect = composite.target_bounds;
        command.blend = composite.blend;
        command.op_index = composite.insert_after_op;
        command.backend_kind = composite.eligible_backend;
        self.commands.push(command);
        PlanEncodeResult::Continue
    }
}

impl NemapBackend {
    pub fn new(caps: Caps) -> Self {
        Self {
            name: "fgfx-nemap-rust",
            caps,
            profile: None,
        }
    }

    pub fn from_profile(profile: NemapIpProfile) -> Self {
        Self {
            name: profile.name,
            caps: profile.to_caps(),
            profile: Some(profile),
        }
    }

    pub fn gfx_like() -> Self {
        Self::from_profile(NemapIpProfile::generic_nemap())
    }

    pub fn stm32h7rs() -> Self {
        Self::from_profile(NemapIpProfile::stm32h7rs())
    }

    pub fn stm32u5() -> Self {
        Self::from_profile(NemapIpProfile::stm32u5())
    }

    pub fn stm32n6() -> Self {
        Self::from_profile(NemapIpProfile::stm32n6())
    }

    pub fn profile(&self) -> Option<NemapIpProfile> {
        self.profile
    }

    pub fn encode_plan(
        &self,
        list: &DisplayList,
        target: &Surface,
        plan: &FramePlan,
        commands: &mut NemapCommandBuffer,
    ) -> FgfxResult<()> {
        let mut encoder = NemapPlanEncoder {
            backend: self,
            commands,
            state: NemapEncodeState::new(target),
        };

        encode_frame_plan(&mut encoder, list, target, plan)?;

        if commands.overflow {
            Err(FgfxError::overflow("nemap command buffer overflow"))
        } else {
            Ok(())
        }
    }

    pub fn encode_to_stream<P: NemapPlatform>(
        &self,
        platform: &mut P,
        list: &DisplayList,
        target: &Surface,
        plan: &FramePlan,
        commands: &mut NemapCommandBuffer,
        stream: &mut NemapCommandStream,
    ) -> FgfxResult<()> {
        commands.clear();
        stream.clear();
        self.encode_plan(list, target, plan, commands)?;
        stream.bootstrap_pipeline()?;
        commands.encode_to_stream(platform, target, stream)
    }

    pub fn submit_plan<P: NemapPlatform>(
        &self,
        platform: &mut P,
        list: &DisplayList,
        target: &Surface,
        plan: &FramePlan,
        commands: &mut NemapCommandBuffer,
        stream: &mut NemapCommandStream,
        wait_completion: bool,
        timeout_ms: u32,
    ) -> FgfxResult<()> {
        self.encode_to_stream(platform, list, target, plan, commands, stream)?;
        platform::submit_preflight(platform, self.profile)?;
        stream.submit(platform, wait_completion, timeout_ms)
    }
}

fn nemap_blit_is_encodable(command: &Command, caps: &Caps) -> bool {
    let Command::Blit {
        src_rect,
        dst_rect,
        filter,
        alpha_mode,
        ..
    } = command
    else {
        return false;
    };

    caps.blit
        && (caps.blit_scale || (src_rect.w == dst_rect.w && src_rect.h == dst_rect.h))
        && (*alpha_mode == AlphaMode::Straight || *alpha_mode == AlphaMode::Premultiplied)
        && match filter {
            Filter::Nearest => caps.filter_nearest,
            Filter::Bilinear => caps.filter_bilinear,
        }
}

fn nemap_blit_affine_is_encodable(command: &Command, caps: &Caps) -> bool {
    let Command::BlitAffine {
        filter, alpha_mode, ..
    } = command
    else {
        return false;
    };

    caps.blit
        && caps.blit_affine
        && (*alpha_mode == AlphaMode::Straight || *alpha_mode == AlphaMode::Premultiplied)
        && match filter {
            Filter::Nearest => caps.filter_nearest,
            Filter::Bilinear => caps.filter_bilinear,
        }
}

fn nemap_line_styled_is_encodable(style: StrokeStyle, caps: &Caps) -> bool {
    caps.line
        && if !style.has_dash() {
            caps.line_stroke_style
                && matches!(
                    style.cap,
                    StrokeCap::Butt | StrokeCap::Square | StrokeCap::Round
                )
        } else {
            caps.line_dash_stroke && style.thickness > 0 && style.cap == StrokeCap::Butt
        }
}

fn nemap_stroke_rect_styled_is_encodable(style: StrokeStyle, caps: &Caps) -> bool {
    caps.stroke_rect
        && if !style.has_dash() {
            caps.rect_stroke_style
                && style.thickness > 0
                && style.join == StrokeJoin::Bevel
                && matches!(style.cap, StrokeCap::Butt | StrokeCap::Square)
        } else {
            caps.rect_dash_stroke
                && style.thickness > 0
                && style.join == StrokeJoin::Bevel
                && style.cap == StrokeCap::Butt
        }
}

fn nemap_rounded_rect_radii_stroke_is_encodable(style: StrokeStyle, caps: &Caps) -> bool {
    caps.rounded_rect
        && caps.corner_radii
        && style.thickness > 0
        && style.cap == StrokeCap::Butt
        && style.join == StrokeJoin::Bevel
        && if style.has_dash() {
            caps.rounded_rect_radii_dash_stroke
        } else {
            caps.rounded_rect_radii_stroke
        }
}

fn nemap_ellipse_stroke_style_is_encodable(style: StrokeStyle, caps: &Caps) -> bool {
    caps.ellipse
        && style.thickness > 0
        && style.cap == StrokeCap::Butt
        && style.join == StrokeJoin::Bevel
        && if style.has_dash() {
            caps.ellipse_dash_stroke
        } else {
            caps.ellipse_stroke_style
        }
}

impl Backend for NemapBackend {
    fn name(&self) -> &'static str {
        self.name
    }

    fn caps(&self) -> Caps {
        self.caps.clone()
    }

    fn estimate(&self, list: &DisplayList, target: &Surface, plan: &FramePlan) -> CostEstimate {
        let dirty_area = region_area(&plan.dirty);
        let dirty_bytes = dirty_area * target.format.bytes_per_pixel() as u64;

        CostEstimate {
            cpu_cycles: list.commands.len() as u64 * 20,
            gpu_cycles: list.commands.len() as u64 * 36 + dirty_area * 3,
            bus_bytes_read: dirty_bytes,
            bus_bytes_written: dirty_bytes,
            submit_count: if list.commands.is_empty() {
                0
            } else {
                plan.passes.len().max(1) as u32
            },
            barrier_count: plan.barriers.ops.len() as u32,
            command_bytes: list.commands.len() as u32 * 24,
            ..CostEstimate::default()
        }
    }

    fn render(&self, list: &DisplayList, _target: &mut Surface) -> FgfxResult<Diagnostics> {
        // The generic Backend render hook still does not own a hardware target.
        // NEMAP submission is exposed through the command-stream path.
        //
        // 通用 Backend render hook 仍不直接拥有硬件目标。NEMAP 提交经
        // command-stream 路径暴露。
        Err(if list.commands.is_empty() {
            FgfxError::unsupported("fgfx-nemap backend does not render")
        } else {
            FgfxError::unsupported("fgfx-nemap backend encodes command lists only")
        })
    }
}
