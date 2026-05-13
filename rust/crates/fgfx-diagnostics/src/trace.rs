//! FGFX source note / FGFX 源码说明:
//! Rust diagnostics recorder; it reports planning data without rendering pixels.
//! Rust 诊断记录器；报告计划数据，不绘制像素。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use fgfx_backends::{FrameGraph, FrameGraphAccessKind, FrameGraphHazardKind, FrameGraphPlan};
use fgfx_core::*;

pub const TRACE_PLAN_FLAG_DIRTY_OVERFLOW: u32 = 1 << 0;
pub const TRACE_PLAN_FLAG_TILE_OVERFLOW: u32 = 1 << 1;
pub const TRACE_PLAN_FLAG_BARRIER_OVERFLOW: u32 = 1 << 2;
pub const TRACE_PLAN_FLAG_PASS_OVERFLOW: u32 = 1 << 3;
pub const TRACE_PLAN_FLAG_FALLBACK_SURFACE_OVERFLOW: u32 = 1 << 4;
pub const TRACE_PLAN_FLAG_SYNTHETIC_COMPOSITE_OVERFLOW: u32 = 1 << 5;

pub const TRACE_PASS_FLAG_NATIVE: u32 = 1 << 0;
pub const TRACE_PASS_FLAG_SOFTWARE: u32 = 1 << 1;
pub const TRACE_PASS_FLAG_UNSUPPORTED: u32 = 1 << 2;
pub const TRACE_PASS_FLAG_ORDERED_DIRECT_SOFTWARE: u32 = 1 << 3;
pub const TRACE_PASS_FLAG_INDEPENDENT_PRERENDER: u32 = 1 << 4;
pub const TRACE_PASS_FLAG_LAYER_FALLBACK: u32 = 1 << 5;

pub const TRACE_FALLBACK_CACHE_HINT_MASK: u32 = 0xff;
pub const TRACE_FALLBACK_CACHE_KEY_STABLE: u32 = 1 << 8;

pub const TRACE_RESOURCE_FLAG_KIND_MASK: u32 = 0xff;
pub const TRACE_RESOURCE_FLAG_ANONYMOUS: u32 = 1 << 8;
pub const TRACE_RESOURCE_FLAG_DESIRED_ACCESS_SHIFT: u32 = 16;
pub const TRACE_RESOURCE_FLAG_COMPLETED_ACCESS_SHIFT: u32 = 24;

pub const TRACE_RESOURCE_ACCESS_TARGET_WRITE: u32 = 0;
pub const TRACE_RESOURCE_ACCESS_SOURCE_READ: u32 = 1;

pub const TRACE_RESOURCE_HAZARD_SAME_PASS_FEEDBACK: u32 = 0;
pub const TRACE_RESOURCE_HAZARD_FUTURE_PASS_READ: u32 = 1;
pub const TRACE_RESOURCE_HAZARD_STALE_GENERATION: u32 = 2;
pub const TRACE_RESOURCE_HAZARD_OVERFLOW: u32 = 3;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TraceEventKind {
    FrameBegin,
    FrameEnd,
    Caps,
    PlanSummary,
    PassBegin,
    PassEnd,
    Barrier,
    OpEncode,
    FallbackSurface,
    SyntheticComposite,
    UnsupportedOp,
    Overflow,
    ResourceAccess,
    ResourceHazard,
    ResourceTransition,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct TraceEvent {
    pub kind: TraceEventKind,
    pub pass_index: u32,
    pub op_index: u32,
    pub count: u32,
    pub command_kind: u32,
    pub bounds: Rect,
    pub pass_kind: Option<RenderPassKind>,
    pub outcome: Option<PlanOutcome>,
    pub fallback: Option<FallbackKind>,
    pub barrier: Option<BarrierOp>,
    pub backend_kind: PlannedBackend,
    pub caps: Caps,
    pub cost: CostEstimate,
    pub flags: u32,
}

impl TraceEvent {
    fn new(kind: TraceEventKind) -> Self {
        Self {
            kind,
            pass_index: 0,
            op_index: 0,
            count: 0,
            command_kind: 0,
            bounds: Rect::default(),
            pass_kind: None,
            outcome: None,
            fallback: None,
            barrier: None,
            backend_kind: PlannedBackend::Soft,
            caps: Caps::default(),
            cost: CostEstimate::default(),
            flags: 0,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct TraceLog {
    pub events: Vec<TraceEvent>,
    pub capacity: usize,
    pub overflow: bool,
}

impl TraceLog {
    pub fn new(capacity: usize) -> Self {
        Self {
            events: Vec::with_capacity(capacity),
            capacity,
            overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.events.clear();
        self.overflow = false;
    }

    fn mark_overflow(&mut self) {
        if self.overflow {
            return;
        }

        self.overflow = true;
        let event = TraceEvent::new(TraceEventKind::Overflow);
        if self.events.len() < self.capacity {
            self.events.push(event);
        } else if self.capacity > 0 {
            self.events[self.capacity - 1] = event;
        }
    }

    fn push(&mut self, event: TraceEvent) {
        if self.overflow {
            return;
        }

        if self.events.len() >= self.capacity {
            self.mark_overflow();
            return;
        }

        self.events.push(event);
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct TraceBackend {
    name: &'static str,
    caps: Caps,
}

struct TracePlanEncoder<'a> {
    backend: &'a TraceBackend,
    trace: &'a mut TraceLog,
    emit_frame_events: bool,
}

impl PlanEncoder for TracePlanEncoder<'_> {
    fn frame_begin(
        &mut self,
        list: &DisplayList,
        target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        if !self.emit_frame_events {
            return PlanEncodeResult::Continue;
        }
        let mut event = TraceEvent::new(TraceEventKind::FrameBegin);
        event.count = list.commands.len() as u32;
        event.bounds = target.bounds();
        self.trace.push(event);
        PlanEncodeResult::Continue
    }

    fn caps(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut event = TraceEvent::new(TraceEventKind::Caps);
        event.caps = self.backend.caps.clone();
        self.trace.push(event);
        PlanEncodeResult::Continue
    }

    fn plan_summary(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut event = TraceEvent::new(TraceEventKind::PlanSummary);
        event.count = plan.passes.len() as u32;
        event.backend_kind = plan.backend_kind;
        event.cost = plan.cost.clone();
        event.flags = plan_flags(plan);
        self.trace.push(event);
        PlanEncodeResult::Continue
    }

    fn barrier(
        &mut self,
        pass_index: usize,
        barrier_index: usize,
        barrier: BarrierOp,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut event = TraceEvent::new(TraceEventKind::Barrier);
        event.pass_index = pass_index as u32;
        event.op_index = barrier_index as u32;
        event.barrier = Some(barrier);
        self.trace.push(event);
        PlanEncodeResult::Continue
    }

    fn pass_begin(
        &mut self,
        pass_index: usize,
        pass: &RenderPass,
        _list: &DisplayList,
        _target: &Surface,
        plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut event = TraceEvent::new(TraceEventKind::PassBegin);
        event.pass_index = pass_index as u32;
        event.op_index = pass.first_op;
        event.count = pass.op_count;
        event.bounds = pass.bounds;
        event.pass_kind = Some(pass.kind);
        event.outcome = Some(pass.outcome);
        event.fallback = Some(pass.fallback);
        event.cost = pass.cost.clone();
        event.flags = pass_flags(pass, plan);
        self.trace.push(event);
        PlanEncodeResult::Continue
    }

    fn op(
        &mut self,
        pass_index: usize,
        op_index: usize,
        pass: &RenderPass,
        command: &Command,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut event = TraceEvent::new(if pass.kind == RenderPassKind::Unsupported {
            TraceEventKind::UnsupportedOp
        } else {
            TraceEventKind::OpEncode
        });
        event.pass_index = pass_index as u32;
        event.op_index = op_index as u32;
        event.command_kind = command_kind_id(command);
        event.bounds = pass.bounds;
        self.trace.push(event);
        PlanEncodeResult::Continue
    }

    fn pass_end(
        &mut self,
        pass_index: usize,
        pass: &RenderPass,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        let mut event = TraceEvent::new(TraceEventKind::PassEnd);
        event.pass_index = pass_index as u32;
        event.op_index = pass.first_op;
        event.count = pass.op_count;
        self.trace.push(event);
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
        let mut event = TraceEvent::new(TraceEventKind::FallbackSurface);
        event.pass_index = surface.producer_pass_index;
        event.op_index = surface.id;
        event.count = surface.estimated_bytes;
        event.bounds = surface.bounds;
        event.flags = (surface.cache_hint as u32 & TRACE_FALLBACK_CACHE_HINT_MASK)
            | if surface.cache_key_stable {
                TRACE_FALLBACK_CACHE_KEY_STABLE
            } else {
                0
            };
        self.trace.push(event);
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
        let mut event = TraceEvent::new(TraceEventKind::SyntheticComposite);
        event.op_index = composite.insert_after_op;
        event.count = composite.source_surface_id;
        event.bounds = composite.target_bounds;
        event.backend_kind = composite.eligible_backend;
        self.trace.push(event);
        PlanEncodeResult::Continue
    }

    fn frame_end(
        &mut self,
        list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        if !self.emit_frame_events {
            return PlanEncodeResult::Continue;
        }
        let mut event = TraceEvent::new(TraceEventKind::FrameEnd);
        event.count = list.commands.len() as u32;
        self.trace.push(event);
        PlanEncodeResult::Continue
    }
}

impl TraceBackend {
    pub fn new(caps: Caps) -> Self {
        Self {
            name: "fgfx-trace-rust",
            caps,
        }
    }

    pub fn encode_plan(
        &self,
        list: &DisplayList,
        target: &Surface,
        plan: &FramePlan,
        trace: &mut TraceLog,
    ) -> FgfxResult<()> {
        let mut encoder = TracePlanEncoder {
            backend: self,
            trace,
            emit_frame_events: true,
        };

        encode_frame_plan(&mut encoder, list, target, plan)?;

        if trace.overflow {
            Err(FgfxError::overflow("trace log overflow"))
        } else {
            Ok(())
        }
    }

    pub fn encode_frame_graph_plan(
        &self,
        graph: &FrameGraph<'_>,
        graph_plan: &FrameGraphPlan,
        trace: &mut TraceLog,
    ) -> FgfxResult<()> {
        if graph_plan.passes.len() > graph.passes.len() {
            return Err(FgfxError::invalid("frame graph plan exceeds pass count"));
        }

        let mut begin = TraceEvent::new(TraceEventKind::FrameBegin);
        begin.count = graph_plan.passes.len() as u32;
        trace.push(begin);

        for (index, pass_plan) in graph_plan.passes.iter().enumerate() {
            let pass = graph
                .passes
                .get(index)
                .ok_or_else(|| FgfxError::invalid("frame graph pass out of range"))?;
            trace_frame_graph_hazards(index as u32, graph_plan, trace);
            trace_frame_graph_transitions(index as u32, graph_plan, trace);
            let mut encoder = TracePlanEncoder {
                backend: self,
                trace,
                emit_frame_events: false,
            };
            encode_frame_plan(
                &mut encoder,
                &pass.list,
                pass.target.surface_ref(),
                &pass_plan.plan,
            )?;
        }

        let mut end = TraceEvent::new(TraceEventKind::FrameEnd);
        end.count = graph_plan.passes.len() as u32;
        trace.push(end);

        if trace.overflow {
            Err(FgfxError::overflow("trace log overflow"))
        } else {
            Ok(())
        }
    }
}

fn plan_flags(plan: &FramePlan) -> u32 {
    u32::from(plan.stats.dirty_overflow) * TRACE_PLAN_FLAG_DIRTY_OVERFLOW
        | u32::from(plan.stats.tile_overflow) * TRACE_PLAN_FLAG_TILE_OVERFLOW
        | u32::from(plan.stats.barrier_overflow) * TRACE_PLAN_FLAG_BARRIER_OVERFLOW
        | u32::from(plan.stats.pass_overflow) * TRACE_PLAN_FLAG_PASS_OVERFLOW
        | u32::from(plan.stats.fallback_surface_overflow)
            * TRACE_PLAN_FLAG_FALLBACK_SURFACE_OVERFLOW
        | u32::from(plan.stats.synthetic_composite_overflow)
            * TRACE_PLAN_FLAG_SYNTHETIC_COMPOSITE_OVERFLOW
}

fn pass_flags(pass: &RenderPass, plan: &FramePlan) -> u32 {
    let kind_flags = match pass.kind {
        RenderPassKind::Native => TRACE_PASS_FLAG_NATIVE,
        RenderPassKind::Software => TRACE_PASS_FLAG_SOFTWARE,
        RenderPassKind::Unsupported => TRACE_PASS_FLAG_UNSUPPORTED,
    };
    let fallback_flags = match pass.fallback {
        FallbackKind::OrderedDirectSoftware => TRACE_PASS_FLAG_ORDERED_DIRECT_SOFTWARE,
        FallbackKind::IndependentPrerender => TRACE_PASS_FLAG_INDEPENDENT_PRERENDER,
        FallbackKind::ReadbackRequired | FallbackKind::None => 0,
    };
    let layer_flags =
        if plan.stats.layer_fallback_count > 0 && pass.kind == RenderPassKind::Software {
            TRACE_PASS_FLAG_LAYER_FALLBACK
        } else {
            0
        };

    kind_flags | fallback_flags | layer_flags
}

fn trace_access_kind_flag(kind: FrameGraphAccessKind) -> u32 {
    match kind {
        FrameGraphAccessKind::TargetWrite => TRACE_RESOURCE_ACCESS_TARGET_WRITE,
        FrameGraphAccessKind::SourceRead => TRACE_RESOURCE_ACCESS_SOURCE_READ,
    }
}

fn trace_hazard_kind_flag(kind: FrameGraphHazardKind) -> u32 {
    match kind {
        FrameGraphHazardKind::SamePassFeedback => TRACE_RESOURCE_HAZARD_SAME_PASS_FEEDBACK,
        FrameGraphHazardKind::FuturePassRead => TRACE_RESOURCE_HAZARD_FUTURE_PASS_READ,
        FrameGraphHazardKind::StaleGeneration => TRACE_RESOURCE_HAZARD_STALE_GENERATION,
        FrameGraphHazardKind::Overflow => TRACE_RESOURCE_HAZARD_OVERFLOW,
    }
}

fn trace_frame_graph_hazards(pass_index: u32, graph_plan: &FrameGraphPlan, trace: &mut TraceLog) {
    for access in graph_plan
        .hazards
        .accesses
        .iter()
        .filter(|access| access.pass_index == pass_index)
    {
        let mut event = TraceEvent::new(TraceEventKind::ResourceAccess);
        event.pass_index = access.pass_index;
        event.op_index = access.op_index;
        event.command_kind = access.command_kind;
        event.count = access.target_pass_index.unwrap_or(u32::MAX);
        event.flags = (trace_access_kind_flag(access.kind) & TRACE_RESOURCE_FLAG_KIND_MASK)
            | if access.anonymous {
                TRACE_RESOURCE_FLAG_ANONYMOUS
            } else {
                0
            };
        trace.push(event);
    }

    for hazard in graph_plan
        .hazards
        .hazards
        .iter()
        .filter(|hazard| hazard.pass_index == pass_index)
    {
        let mut event = TraceEvent::new(TraceEventKind::ResourceHazard);
        event.pass_index = hazard.pass_index;
        event.op_index = hazard.op_index;
        event.command_kind = hazard.command_kind;
        event.count = hazard.target_pass_index;
        event.flags = (trace_hazard_kind_flag(hazard.kind) & TRACE_RESOURCE_FLAG_KIND_MASK)
            | if hazard.anonymous {
                TRACE_RESOURCE_FLAG_ANONYMOUS
            } else {
                0
            };
        trace.push(event);
    }
}

fn trace_frame_graph_transitions(
    pass_index: u32,
    graph_plan: &FrameGraphPlan,
    trace: &mut TraceLog,
) {
    for transition in graph_plan
        .graph_barriers
        .transitions
        .iter()
        .filter(|transition| transition.pass_index == pass_index)
    {
        let mut event = TraceEvent::new(TraceEventKind::ResourceTransition);
        event.pass_index = transition.pass_index;
        event.op_index = transition.access_index;
        event.count = transition.target_pass_index.unwrap_or(u32::MAX);
        event.command_kind = transition.barrier_count;
        event.flags = (if transition.anonymous {
            TRACE_RESOURCE_FLAG_ANONYMOUS
        } else {
            0
        }) | ((transition.desired_access.0 & TRACE_RESOURCE_FLAG_KIND_MASK)
            << TRACE_RESOURCE_FLAG_DESIRED_ACCESS_SHIFT)
            | ((transition.completed_access.0 & TRACE_RESOURCE_FLAG_KIND_MASK)
                << TRACE_RESOURCE_FLAG_COMPLETED_ACCESS_SHIFT);
        trace.push(event);

        for barrier_index in transition.barrier_first
            ..transition
                .barrier_first
                .saturating_add(transition.barrier_count)
        {
            let Some(barrier) = graph_plan
                .graph_barriers
                .barriers
                .ops
                .get(barrier_index as usize)
                .copied()
            else {
                continue;
            };
            let mut event = TraceEvent::new(TraceEventKind::Barrier);
            event.pass_index = transition.pass_index;
            event.op_index = transition.access_index;
            event.count = transition.target_pass_index.unwrap_or(u32::MAX);
            event.command_kind = barrier_index;
            event.barrier = Some(barrier);
            trace.push(event);
        }
    }
}

impl Backend for TraceBackend {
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
            gpu_cycles: list.commands.len() as u64 * 48 + dirty_area * 4,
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
        // Trace is a diagnostics recorder, not a rendering backend. It can
        // replay plan metadata but must never become a submit candidate.
        //
        // Trace 是诊断记录器，不是渲染后端。它可以回放 plan 元数据，但绝不能
        // 成为 submit 候选。
        Err(if list.commands.is_empty() {
            FgfxError::unsupported("trace backend does not render")
        } else {
            FgfxError::unsupported("trace backend records plans only")
        })
    }
}
