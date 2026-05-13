//! FGFX source note / FGFX 源码说明:
//! Rust non-submit command-encoder scaffold for backend-role previews.
//! Rust 非 submit 命令编码 scaffold，用于后端角色预览。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use fgfx_core::*;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum NemaCommandKind {
    SetTarget,
    SetClip,
    Fill,
    StrokeRect,
    Line,
    Blit,
    BlitAffine,
    Gradient,
    MaskBlend,
    Barrier,
    SoftwareHandoff,
    FallbackSurface,
    Composite,
    Unsupported,
    Overflow,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct NemaCommand {
    pub kind: NemaCommandKind,
    pub op_index: u32,
    pub op_count: u32,
    pub rect: Rect,
    pub src_rect: Rect,
    pub dst_rect: Rect,
    pub transform: Transform2d,
    pub src_resource_id: u64,
    pub mask_resource_id: u64,
    pub color: Color,
    pub c0: Color,
    pub c1: Color,
    pub blend: Blend,
    pub filter: Filter,
    pub alpha_mode: AlphaMode,
    pub barrier: Option<BarrierOp>,
    pub thickness: i32,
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

impl NemaCommand {
    fn new(kind: NemaCommandKind) -> Self {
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
            color: Color::default(),
            c0: Color::default(),
            c1: Color::default(),
            blend: Blend::Replace,
            filter: Filter::Nearest,
            alpha_mode: AlphaMode::Straight,
            barrier: None,
            thickness: 0,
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

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct NemaCommandBuffer {
    pub commands: Vec<NemaCommand>,
    pub capacity: usize,
    pub overflow: bool,
}

impl NemaCommandBuffer {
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
        let command = NemaCommand::new(NemaCommandKind::Overflow);
        if self.commands.len() < self.capacity {
            self.commands.push(command);
        } else if self.capacity > 0 {
            self.commands[self.capacity - 1] = command;
        }
    }

    fn push(&mut self, command: NemaCommand) {
        if self.overflow {
            return;
        }

        if self.commands.len() >= self.capacity {
            self.mark_overflow();
            return;
        }

        self.commands.push(command);
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct NemaBackend {
    name: &'static str,
    caps: Caps,
}

struct NemaPlanEncoder<'a> {
    backend: &'a NemaBackend,
    commands: &'a mut NemaCommandBuffer,
}

impl PlanEncoder for NemaPlanEncoder<'_> {
    fn frame_begin(
        &mut self,
        _list: &DisplayList,
        target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut command = NemaCommand::new(NemaCommandKind::SetTarget);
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
        let mut command = NemaCommand::new(NemaCommandKind::Barrier);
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
                let mut command = NemaCommand::new(NemaCommandKind::SoftwareHandoff);
                command.op_index = pass.first_op;
                command.op_count = pass.op_count;
                command.rect = pass.bounds;
                self.commands.push(command);
                PlanEncodeResult::PassConsumed
            }
            RenderPassKind::Unsupported => {
                let mut command = NemaCommand::new(NemaCommandKind::Unsupported);
                command.op_index = pass.first_op;
                command.op_count = pass.op_count;
                command.rect = pass.bounds;
                self.commands.push(command);
                PlanEncodeResult::PassConsumed
            }
            RenderPassKind::Native => {
                if self.backend.caps.clip {
                    let mut command = NemaCommand::new(NemaCommandKind::SetClip);
                    command.rect = pass.bounds;
                    command.op_index = pass.first_op;
                    command.op_count = pass.op_count;
                    self.commands.push(command);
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
        _list: &DisplayList,
        target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut command = NemaCommand::new(NemaCommandKind::SoftwareHandoff);
        command.op_index = op_index as u32;
        command.op_count = 1;
        command.rect = pass.bounds;

        match op {
            Command::Clear { color } => {
                command.kind = NemaCommandKind::Fill;
                command.rect = target.bounds();
                command.color = *color;
                command.blend = Blend::Replace;
            }
            Command::FillRect { rect, color, blend } => {
                command.kind = NemaCommandKind::Fill;
                command.rect = *rect;
                command.color = *color;
                command.blend = *blend;
            }
            Command::StrokeRect {
                rect,
                thickness,
                color,
                blend,
            } => {
                command.kind = NemaCommandKind::StrokeRect;
                command.rect = *rect;
                command.thickness = *thickness;
                command.color = *color;
                command.blend = *blend;
            }
            Command::Line {
                x0,
                y0,
                x1,
                y1,
                color,
                blend,
            } => {
                command.kind = NemaCommandKind::Line;
                command.x0 = *x0;
                command.y0 = *y0;
                command.x1 = *x1;
                command.y1 = *y1;
                command.color = *color;
                command.blend = *blend;
            }
            Command::Blit {
                src,
                src_rect,
                dst_rect,
                filter,
                blend,
                alpha_mode,
            } if nema_blit_is_encodable(op, &self.backend.caps) => {
                command.kind = NemaCommandKind::Blit;
                command.src_rect = *src_rect;
                command.dst_rect = *dst_rect;
                command.src_resource_id = src.resource_id;
                command.filter = *filter;
                command.blend = *blend;
                command.alpha_mode = *alpha_mode;
            }
            Command::BlitAffine {
                src,
                src_rect,
                dst_bounds,
                dst_to_src,
                filter,
                blend,
                alpha_mode,
            } if nema_blit_affine_is_encodable(op, &self.backend.caps) => {
                command.kind = NemaCommandKind::BlitAffine;
                command.src_rect = *src_rect;
                command.dst_rect = *dst_bounds;
                command.transform = *dst_to_src;
                command.src_resource_id = src.resource_id;
                command.filter = *filter;
                command.blend = *blend;
                command.alpha_mode = *alpha_mode;
            }
            Command::GradientRect {
                rect,
                c0,
                c1,
                vertical,
                blend,
            } => {
                command.kind = NemaCommandKind::Gradient;
                command.rect = *rect;
                command.c0 = *c0;
                command.c1 = *c1;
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
                command.kind = NemaCommandKind::MaskBlend;
                command.src_rect = *mask_rect;
                command.dst_rect = *dst_rect;
                command.mask_resource_id = mask.resource_id;
                command.color = *color;
                command.blend = *blend;
            }
            _ => {}
        }

        self.commands.push(command);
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
        let mut command = NemaCommand::new(NemaCommandKind::FallbackSurface);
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
        let mut command = NemaCommand::new(NemaCommandKind::Composite);
        command.surface_id = composite.source_surface_id;
        command.rect = composite.target_bounds;
        command.blend = composite.blend;
        command.op_index = composite.insert_after_op;
        command.backend_kind = composite.eligible_backend;
        self.commands.push(command);
        PlanEncodeResult::Continue
    }
}

impl NemaBackend {
    pub fn new(caps: Caps) -> Self {
        Self {
            name: "fgfx-nema-like-rust",
            caps,
        }
    }

    pub fn gfx_like() -> Self {
        Self::new(Caps {
            profile_2d: true,
            surface_formats: Caps::format_bit(Format::Rgba8888),
            texture_formats: Caps::format_bit(Format::Rgba8888) | Caps::format_bit(Format::A8),
            blend_modes: Caps::all_blends(),
            clip: true,
            clear: true,
            fill_rect: true,
            stroke_rect: true,
            line: true,
            blit: true,
            blit_scale: true,
            blit_affine: true,
            filter_nearest: true,
            filter_bilinear: true,
            mask: true,
            gradient: true,
            command_list: true,
            ..Caps::default()
        })
    }

    pub fn encode_plan(
        &self,
        list: &DisplayList,
        target: &Surface,
        plan: &FramePlan,
        commands: &mut NemaCommandBuffer,
    ) -> FgfxResult<()> {
        let mut encoder = NemaPlanEncoder {
            backend: self,
            commands,
        };

        encode_frame_plan(&mut encoder, list, target, plan)?;

        if commands.overflow {
            Err(FgfxError::overflow("nema command buffer overflow"))
        } else {
            Ok(())
        }
    }
}

fn nema_blit_is_encodable(command: &Command, caps: &Caps) -> bool {
    let Command::Blit {
        src_rect,
        dst_rect,
        filter,
        ..
    } = command
    else {
        return false;
    };

    caps.blit
        && (caps.blit_scale || (src_rect.w == dst_rect.w && src_rect.h == dst_rect.h))
        && match filter {
            Filter::Nearest => caps.filter_nearest,
            Filter::Bilinear => caps.filter_bilinear,
        }
}

fn nema_blit_affine_is_encodable(command: &Command, caps: &Caps) -> bool {
    let Command::BlitAffine { filter, .. } = command else {
        return false;
    };

    caps.blit
        && caps.blit_affine
        && match filter {
            Filter::Nearest => caps.filter_nearest,
            Filter::Bilinear => caps.filter_bilinear,
        }
}

impl Backend for NemaBackend {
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
        // Nema-like can encode command-list-shaped scaffolds, but no Rust path
        // here submits hardware or owns pixels.
        //
        // Nema-like 可以编码 command-list 形态的 scaffold，但这里没有任何 Rust
        // 路径会提交硬件或拥有像素。
        Err(if list.commands.is_empty() {
            FgfxError::unsupported("nema-like backend does not render")
        } else {
            FgfxError::unsupported("nema-like backend encodes command lists only")
        })
    }
}
