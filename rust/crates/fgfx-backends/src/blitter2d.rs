//! FGFX source note / FGFX 源码说明:
//! Rust non-submit command-encoder scaffold for backend-role previews.
//! Rust 非 submit 命令编码 scaffold，用于后端角色预览。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use fgfx_core::*;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Blitter2dCommandKind {
    Fill,
    Blit,
    Barrier,
    SoftwareHandoff,
    Unsupported,
    Overflow,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Blitter2dCommand {
    pub kind: Blitter2dCommandKind,
    pub op_index: u32,
    pub op_count: u32,
    pub dst_rect: Rect,
    pub src_rect: Rect,
    pub src_resource_id: u64,
    pub color: Color,
    pub blend: Blend,
    pub filter: Filter,
    pub barrier: Option<BarrierOp>,
}

impl Blitter2dCommand {
    fn new(kind: Blitter2dCommandKind) -> Self {
        Self {
            kind,
            op_index: 0,
            op_count: 0,
            dst_rect: Rect::default(),
            src_rect: Rect::default(),
            src_resource_id: 0,
            color: Color::default(),
            blend: Blend::Replace,
            filter: Filter::Nearest,
            barrier: None,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Blitter2dCommandBuffer {
    pub commands: Vec<Blitter2dCommand>,
    pub capacity: usize,
    pub overflow: bool,
}

impl Blitter2dCommandBuffer {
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
        let event = Blitter2dCommand::new(Blitter2dCommandKind::Overflow);
        if self.commands.len() < self.capacity {
            self.commands.push(event);
        } else if self.capacity > 0 {
            self.commands[self.capacity - 1] = event;
        }
    }

    fn push(&mut self, command: Blitter2dCommand) {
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
pub struct Blitter2dBackend {
    name: &'static str,
    caps: Caps,
}

struct Blitter2dPlanEncoder<'a> {
    backend: &'a Blitter2dBackend,
    commands: &'a mut Blitter2dCommandBuffer,
}

impl PlanEncoder for Blitter2dPlanEncoder<'_> {
    fn barrier(
        &mut self,
        _pass_index: usize,
        barrier_index: usize,
        barrier: BarrierOp,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut command = Blitter2dCommand::new(Blitter2dCommandKind::Barrier);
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
                let mut command = Blitter2dCommand::new(Blitter2dCommandKind::SoftwareHandoff);
                command.op_index = pass.first_op;
                command.op_count = pass.op_count;
                command.dst_rect = pass.bounds;
                self.commands.push(command);
                PlanEncodeResult::PassConsumed
            }
            RenderPassKind::Unsupported => {
                let mut command = Blitter2dCommand::new(Blitter2dCommandKind::Unsupported);
                command.op_index = pass.first_op;
                command.op_count = pass.op_count;
                command.dst_rect = pass.bounds;
                self.commands.push(command);
                PlanEncodeResult::PassConsumed
            }
            RenderPassKind::Native => PlanEncodeResult::Continue,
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
        let mut command = Blitter2dCommand::new(Blitter2dCommandKind::SoftwareHandoff);
        command.op_index = op_index as u32;
        command.op_count = 1;
        command.dst_rect = pass.bounds;

        match op {
            Command::Clear { color } => {
                command.kind = Blitter2dCommandKind::Fill;
                command.dst_rect = target.bounds();
                command.color = *color;
                command.blend = Blend::Replace;
            }
            Command::FillRect { rect, color, blend } => {
                command.kind = Blitter2dCommandKind::Fill;
                command.dst_rect = *rect;
                command.color = *color;
                command.blend = *blend;
            }
            Command::Blit {
                src,
                src_rect,
                dst_rect,
                filter,
                blend,
                ..
            } if blitter_blit_is_encodable(op, &self.backend.caps) => {
                command.kind = Blitter2dCommandKind::Blit;
                command.src_rect = *src_rect;
                command.dst_rect = *dst_rect;
                command.src_resource_id = src.resource_id;
                command.blend = *blend;
                command.filter = *filter;
            }
            _ => {}
        }

        self.commands.push(command);
        PlanEncodeResult::Continue
    }
}

impl Blitter2dBackend {
    pub fn new(caps: Caps) -> Self {
        Self {
            name: "fgfx-blitter2d-rust",
            caps,
        }
    }

    pub fn dma2d_like() -> Self {
        Self::new(Caps {
            profile_2d: true,
            surface_formats: Caps::format_bit(Format::Rgba8888),
            texture_formats: Caps::format_bit(Format::Rgba8888),
            blend_modes: Caps::blend_bit(Blend::Replace) | Caps::blend_bit(Blend::SrcOver),
            clip: true,
            clear: true,
            fill_rect: true,
            blit: true,
            filter_nearest: true,
            command_list: true,
            ..Caps::default()
        })
    }

    pub fn encode_plan(
        &self,
        list: &DisplayList,
        target: &Surface,
        plan: &FramePlan,
        commands: &mut Blitter2dCommandBuffer,
    ) -> FgfxResult<()> {
        let mut encoder = Blitter2dPlanEncoder {
            backend: self,
            commands,
        };

        encode_frame_plan(&mut encoder, list, target, plan)?;

        if commands.overflow {
            Err(FgfxError::overflow("blitter2d command buffer overflow"))
        } else {
            Ok(())
        }
    }
}

fn blitter_blit_is_encodable(command: &Command, caps: &Caps) -> bool {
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

impl Backend for Blitter2dBackend {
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
            gpu_cycles: list.commands.len() as u64 * 32 + dirty_area * 2,
            bus_bytes_read: dirty_bytes,
            bus_bytes_written: dirty_bytes,
            submit_count: if list.commands.is_empty() {
                0
            } else {
                plan.passes.len().max(1) as u32
            },
            barrier_count: plan.barriers.ops.len() as u32,
            command_bytes: list.commands.len() as u32 * 16,
            ..CostEstimate::default()
        }
    }

    fn render(&self, list: &DisplayList, _target: &mut Surface) -> FgfxResult<Diagnostics> {
        // This role is an encoder scaffold only; keeping render unsupported
        // prevents diagnostics previews from becoming pixel-producing paths.
        //
        // 该角色只是编码 scaffold；render 保持 unsupported，避免诊断预览被误用成
        // 像素绘制路径。
        Err(if list.commands.is_empty() {
            FgfxError::unsupported("blitter2d backend does not render")
        } else {
            FgfxError::unsupported("blitter2d backend encodes plans only")
        })
    }
}
