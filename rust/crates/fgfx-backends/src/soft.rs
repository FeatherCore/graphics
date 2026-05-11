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

pub enum FrameTarget<'a> {
    Surface(&'a mut Surface),
}

impl<'a> FrameTarget<'a> {
    pub fn surface_ref(&self) -> &Surface {
        match self {
            Self::Surface(surface) => surface,
        }
    }

    pub fn surface_mut(&mut self) -> &mut Surface {
        match self {
            Self::Surface(surface) => surface,
        }
    }
}

pub type FrameGraphPassCallback<'a> =
    Box<dyn FnMut(&mut FrameGraphPass<'a>) -> Result<(), &'static str> + 'a>;

pub struct FrameGraphPass<'a> {
    pub name: Option<&'a str>,
    pub target: FrameTarget<'a>,
    pub list: DisplayList,
    pub layer_workspace: Option<&'a mut LayerWorkspace>,
    pub prepare: Option<FrameGraphPassCallback<'a>>,
    pub complete: Option<FrameGraphPassCallback<'a>>,
}

impl<'a> FrameGraphPass<'a> {
    pub fn new(target: &'a mut Surface, list: DisplayList) -> Self {
        Self {
            name: None,
            target: FrameTarget::Surface(target),
            list,
            layer_workspace: None,
            prepare: None,
            complete: None,
        }
    }

    pub fn with_layer_workspace(mut self, workspace: &'a mut LayerWorkspace) -> Self {
        self.layer_workspace = Some(workspace);
        self
    }
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct FrameGraphStats {
    pub pass_count: u32,
    pub rendered_pass_count: u32,
    pub feedback_read_count: u32,
    pub generation_sync_count: u32,
    pub validation_failure_count: u32,
    pub resource_read_count: u32,
    pub resource_write_count: u32,
    pub same_pass_feedback_count: u32,
    pub future_feedback_count: u32,
    pub stale_feedback_count: u32,
    pub anonymous_feedback_count: u32,
    pub hazard_count: u32,
    pub graph_barrier_count: u32,
    pub resource_transition_count: u32,
    pub hazard_overflow: bool,
    pub graph_barrier_overflow: bool,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct FrameGraphPlanStats {
    pub pass_count: u32,
    pub planned_pass_count: u32,
    pub rendered_pass_count: u32,
    pub feedback_read_count: u32,
    pub generation_sync_count: u32,
    pub validation_failure_count: u32,
    pub barrier_count: u32,
    pub submit_count: u32,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
    pub resource_read_count: u32,
    pub resource_write_count: u32,
    pub same_pass_feedback_count: u32,
    pub future_feedback_count: u32,
    pub stale_feedback_count: u32,
    pub anonymous_feedback_count: u32,
    pub hazard_count: u32,
    pub graph_barrier_count: u32,
    pub resource_transition_count: u32,
    pub cost: CostEstimate,
    pub outcomes: PlanOutcomeCounts,
    pub dirty_overflow: bool,
    pub tile_overflow: bool,
    pub barrier_overflow: bool,
    pub pass_overflow: bool,
    pub fallback_surface_overflow: bool,
    pub synthetic_composite_overflow: bool,
    pub hazard_overflow: bool,
    pub graph_barrier_overflow: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FrameGraphAccessKind {
    TargetWrite,
    SourceRead,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FrameGraphHazardKind {
    SamePassFeedback,
    FuturePassRead,
    StaleGeneration,
    Overflow,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrameGraphResourceAccess {
    pub kind: FrameGraphAccessKind,
    pub pass_index: u32,
    pub op_index: u32,
    pub command_kind: u32,
    pub target_pass_index: Option<u32>,
    pub resource_id: u64,
    pub generation: u64,
    pub anonymous: bool,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrameGraphHazard {
    pub kind: FrameGraphHazardKind,
    pub pass_index: u32,
    pub op_index: u32,
    pub command_kind: u32,
    pub target_pass_index: u32,
    pub resource_id: u64,
    pub expected_generation: u64,
    pub actual_generation: u64,
    pub anonymous: bool,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct FrameGraphHazardReport {
    pub accesses: Vec<FrameGraphResourceAccess>,
    pub hazards: Vec<FrameGraphHazard>,
    pub overflow: bool,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrameGraphResourceTransition {
    pub pass_index: u32,
    pub access_index: u32,
    pub target_pass_index: Option<u32>,
    pub resource_id: u64,
    pub generation: u64,
    pub desired_access: SurfaceState,
    pub completed_access: SurfaceState,
    pub barrier_first: u32,
    pub barrier_count: u32,
    pub anonymous: bool,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrameGraphBarrierPlan {
    pub transitions: Vec<FrameGraphResourceTransition>,
    pub transition_capacity: usize,
    pub barriers: BarrierPlan,
    pub transition_overflow: bool,
}

impl Default for FrameGraphBarrierPlan {
    fn default() -> Self {
        Self::new(0, 0)
    }
}

impl FrameGraphBarrierPlan {
    pub fn new(transition_capacity: usize, barrier_capacity: usize) -> Self {
        Self {
            transitions: Vec::with_capacity(transition_capacity),
            transition_capacity,
            barriers: BarrierPlan::new(barrier_capacity),
            transition_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.transitions.clear();
        self.transition_overflow = false;
        self.barriers.clear();
    }

    fn push_transition(
        &mut self,
        access: &FrameGraphResourceAccess,
        access_index: usize,
        desired_access: SurfaceState,
        completed_access: SurfaceState,
        barrier_first: usize,
        barrier_count: usize,
    ) -> Result<(), &'static str> {
        if self.transitions.len() == self.transition_capacity {
            self.transition_overflow = true;
            return Err("frame graph transition storage overflow");
        }

        self.transitions.push(FrameGraphResourceTransition {
            pass_index: access.pass_index,
            access_index: access_index as u32,
            target_pass_index: access.target_pass_index,
            resource_id: access.resource_id,
            generation: access.generation,
            desired_access,
            completed_access,
            barrier_first: barrier_first as u32,
            barrier_count: barrier_count as u32,
            anonymous: access.anonymous,
        });
        Ok(())
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrameGraphPassPlan {
    pub plan: FramePlan,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrameGraphPlan {
    pub passes: Vec<FrameGraphPassPlan>,
    pub hazards: FrameGraphHazardReport,
    pub graph_barriers: FrameGraphBarrierPlan,
    pub stats: FrameGraphPlanStats,
}

pub struct FrameGraph<'a> {
    pub passes: Vec<FrameGraphPass<'a>>,
    pub stats: FrameGraphStats,
}

fn add_pass_plan_stats(stats: &mut FrameGraphPlanStats, plan: &FramePlan) {
    stats.barrier_count += plan.stats.barrier_count;
    stats.submit_count += plan.stats.submit_count;
    stats.fallback_surface_count += plan.stats.fallback_surface_count;
    stats.synthetic_composite_count += plan.stats.synthetic_composite_count;
    stats.cost.cpu_cycles += plan.cost.cpu_cycles;
    stats.cost.gpu_cycles += plan.cost.gpu_cycles;
    stats.cost.bus_bytes_read += plan.cost.bus_bytes_read;
    stats.cost.bus_bytes_written += plan.cost.bus_bytes_written;
    stats.cost.submit_count += plan.cost.submit_count;
    stats.cost.barrier_count += plan.cost.barrier_count;
    stats.cost.temporary_bytes += plan.cost.temporary_bytes;
    stats.cost.command_bytes += plan.cost.command_bytes;
    stats.cost.cache_flush_bytes += plan.cost.cache_flush_bytes;
    stats.cost.cache_invalidate_bytes += plan.cost.cache_invalidate_bytes;
    stats.cost.quality_loss += plan.cost.quality_loss;
    stats.outcomes.native_hardware += plan.outcomes.native_hardware;
    stats.outcomes.decomposed_hardware += plan.outcomes.decomposed_hardware;
    stats.outcomes.convert_then_hardware += plan.outcomes.convert_then_hardware;
    stats.outcomes.software_fallback += plan.outcomes.software_fallback;
    stats.outcomes.software_op += plan.outcomes.software_op;
    stats.outcomes.unsupported += plan.outcomes.unsupported;
    stats.dirty_overflow |= plan.stats.dirty_overflow;
    stats.tile_overflow |= plan.stats.tile_overflow;
    stats.barrier_overflow |= plan.stats.barrier_overflow;
    stats.pass_overflow |= plan.stats.pass_overflow;
    stats.fallback_surface_overflow |= plan.stats.fallback_surface_overflow;
    stats.synthetic_composite_overflow |= plan.stats.synthetic_composite_overflow;
}

fn add_hazard_stats(dst: &mut FrameGraphStats, src: &FrameGraphStats) {
    dst.feedback_read_count += src.feedback_read_count;
    dst.resource_read_count += src.resource_read_count;
    dst.resource_write_count += src.resource_write_count;
    dst.same_pass_feedback_count += src.same_pass_feedback_count;
    dst.future_feedback_count += src.future_feedback_count;
    dst.stale_feedback_count += src.stale_feedback_count;
    dst.anonymous_feedback_count += src.anonymous_feedback_count;
    dst.hazard_count += src.hazard_count;
    dst.hazard_overflow |= src.hazard_overflow;
}

fn add_plan_hazard_stats(dst: &mut FrameGraphPlanStats, src: &FrameGraphStats) {
    dst.feedback_read_count += src.feedback_read_count;
    dst.resource_read_count += src.resource_read_count;
    dst.resource_write_count += src.resource_write_count;
    dst.same_pass_feedback_count += src.same_pass_feedback_count;
    dst.future_feedback_count += src.future_feedback_count;
    dst.stale_feedback_count += src.stale_feedback_count;
    dst.anonymous_feedback_count += src.anonymous_feedback_count;
    dst.hazard_count += src.hazard_count;
    dst.hazard_overflow |= src.hazard_overflow;
}

fn add_plan_graph_barrier_stats(
    dst: &mut FrameGraphPlanStats,
    graph_barriers: &FrameGraphBarrierPlan,
) {
    dst.graph_barrier_count += graph_barriers.barriers.ops.len() as u32;
    dst.resource_transition_count += graph_barriers.transitions.len() as u32;
    dst.graph_barrier_overflow |=
        graph_barriers.transition_overflow || graph_barriers.barriers.overflow;
}

fn add_graph_barrier_stats(dst: &mut FrameGraphStats, graph_barriers: &FrameGraphBarrierPlan) {
    dst.graph_barrier_count += graph_barriers.barriers.ops.len() as u32;
    dst.resource_transition_count += graph_barriers.transitions.len() as u32;
    dst.graph_barrier_overflow |=
        graph_barriers.transition_overflow || graph_barriers.barriers.overflow;
}

fn frame_graph_completed_access(pass_plan: &FrameGraphPassPlan) -> SurfaceState {
    pass_plan.plan.planned_surface_state.owners()
}

fn frame_graph_pass_kind_for_op(pass_plan: &FrameGraphPassPlan, op_index: u32) -> RenderPassKind {
    if op_index == u32::MAX {
        return RenderPassKind::Software;
    }

    pass_plan
        .plan
        .passes
        .iter()
        .find(|pass| {
            let end = pass.first_op.saturating_add(pass.op_count);
            op_index >= pass.first_op && op_index < end
        })
        .map(|pass| pass.kind)
        .unwrap_or(RenderPassKind::Software)
}

fn frame_graph_desired_source_access(
    pass_plans: &[FrameGraphPassPlan],
    access: &FrameGraphResourceAccess,
) -> SurfaceState {
    let Some(pass_plan) = pass_plans.get(access.pass_index as usize) else {
        return SurfaceState::CPU_READ;
    };
    match frame_graph_pass_kind_for_op(pass_plan, access.op_index) {
        RenderPassKind::Native => SurfaceState::GPU_READ,
        RenderPassKind::Software | RenderPassKind::Unsupported => SurfaceState::CPU_READ,
    }
}

fn frame_graph_hazard_error<T>(
    report: &FrameGraphHazardReport,
    stats: &FrameGraphStats,
    err: &'static str,
) -> Result<T, &'static str> {
    let _ = report.hazards.len();
    let _ = stats.hazard_count;
    Err(err)
}

impl<'a> FrameGraph<'a> {
    pub fn new(passes: Vec<FrameGraphPass<'a>>) -> Self {
        Self {
            passes,
            stats: FrameGraphStats::default(),
        }
    }

    pub fn validate(&self) -> Result<(), &'static str> {
        if self.passes.is_empty() {
            return Err("frame graph has no passes");
        }

        for index in 0..self.passes.len() {
            self.validate_pass(index)?;
        }
        Ok(())
    }

    fn validate_pass(&self, index: usize) -> Result<(), &'static str> {
        let pass = self
            .passes
            .get(index)
            .ok_or("frame graph pass out of range")?;
        let target = pass.target.surface_ref();
        if !target.is_valid() {
            return Err("invalid frame graph target");
        }
        if pass.list.commands.is_empty() {
            return Err("empty frame graph pass");
        }
        if display_list_has_layer(&pass.list) && pass.layer_workspace.is_none() {
            return Err("frame graph pass requires layer workspace");
        }
        self.analyze_hazards_range(index, 1).map(|_| ())
    }

    fn analyze_hazards_range(
        &self,
        first_pass: usize,
        pass_count: usize,
    ) -> Result<(FrameGraphHazardReport, FrameGraphStats), &'static str> {
        let end = first_pass
            .checked_add(pass_count)
            .ok_or("frame graph pass range overflow")?;
        if first_pass > self.passes.len() || end > self.passes.len() {
            return Err("frame graph pass out of range");
        }

        let mut report = FrameGraphHazardReport::default();
        let mut stats = FrameGraphStats::default();

        for pass_index in first_pass..end {
            let pass = &self.passes[pass_index];
            let target = pass.target.surface_ref();
            stats.resource_write_count += 1;
            report.accesses.push(FrameGraphResourceAccess {
                kind: FrameGraphAccessKind::TargetWrite,
                pass_index: pass_index as u32,
                op_index: u32::MAX,
                command_kind: 0,
                target_pass_index: Some(pass_index as u32),
                resource_id: target.resource_id,
                generation: target.generation,
                anonymous: target.resource_id == 0,
            });

            for (op_index, command) in pass.list.commands.iter().enumerate() {
                for source in command_source_surfaces(command) {
                    stats.resource_read_count += 1;
                    let mut matched = false;
                    for (target_pass_index, candidate) in self.passes.iter().enumerate() {
                        let target = candidate.target.surface_ref();
                        if !surface_alias(source, target) {
                            continue;
                        }

                        matched = true;
                        let anonymous = surface_alias_is_anonymous(source, target);
                        report.accesses.push(FrameGraphResourceAccess {
                            kind: FrameGraphAccessKind::SourceRead,
                            pass_index: pass_index as u32,
                            op_index: op_index as u32,
                            command_kind: command_kind_id(command),
                            target_pass_index: Some(target_pass_index as u32),
                            resource_id: source.resource_id,
                            generation: source.generation,
                            anonymous,
                        });

                        if target_pass_index == pass_index {
                            stats.same_pass_feedback_count += 1;
                            stats.hazard_count += 1;
                            report.hazards.push(FrameGraphHazard {
                                kind: FrameGraphHazardKind::SamePassFeedback,
                                pass_index: pass_index as u32,
                                op_index: op_index as u32,
                                command_kind: command_kind_id(command),
                                target_pass_index: target_pass_index as u32,
                                resource_id: source.resource_id,
                                expected_generation: target.generation,
                                actual_generation: source.generation,
                                anonymous,
                            });
                            return frame_graph_hazard_error(
                                &report,
                                &stats,
                                "same-pass feedback is unsupported",
                            );
                        }

                        if target_pass_index > pass_index {
                            stats.future_feedback_count += 1;
                            stats.hazard_count += 1;
                            report.hazards.push(FrameGraphHazard {
                                kind: FrameGraphHazardKind::FuturePassRead,
                                pass_index: pass_index as u32,
                                op_index: op_index as u32,
                                command_kind: command_kind_id(command),
                                target_pass_index: target_pass_index as u32,
                                resource_id: source.resource_id,
                                expected_generation: target.generation,
                                actual_generation: source.generation,
                                anonymous,
                            });
                            return frame_graph_hazard_error(
                                &report,
                                &stats,
                                "future-pass feedback is unsupported",
                            );
                        }

                        if anonymous {
                            stats.feedback_read_count += 1;
                            stats.anonymous_feedback_count += 1;
                            continue;
                        }

                        if source.generation != target.generation {
                            stats.stale_feedback_count += 1;
                            stats.hazard_count += 1;
                            report.hazards.push(FrameGraphHazard {
                                kind: FrameGraphHazardKind::StaleGeneration,
                                pass_index: pass_index as u32,
                                op_index: op_index as u32,
                                command_kind: command_kind_id(command),
                                target_pass_index: target_pass_index as u32,
                                resource_id: source.resource_id,
                                expected_generation: target.generation,
                                actual_generation: source.generation,
                                anonymous: false,
                            });
                            return frame_graph_hazard_error(
                                &report,
                                &stats,
                                "stale frame graph feedback generation",
                            );
                        }

                        stats.feedback_read_count += 1;
                    }

                    if !matched {
                        report.accesses.push(FrameGraphResourceAccess {
                            kind: FrameGraphAccessKind::SourceRead,
                            pass_index: pass_index as u32,
                            op_index: op_index as u32,
                            command_kind: command_kind_id(command),
                            target_pass_index: None,
                            resource_id: source.resource_id,
                            generation: source.generation,
                            anonymous: source.resource_id == 0,
                        });
                    }
                }
            }
        }

        Ok((report, stats))
    }

    pub fn analyze_hazards_prepared(&self) -> Result<FrameGraphHazardReport, &'static str> {
        if self.passes.is_empty() {
            return Err("frame graph has no passes");
        }
        let (report, _) = self.analyze_hazards_range(0, self.passes.len())?;
        Ok(report)
    }

    fn build_barriers_from_hazards(
        &self,
        pass_plans: &[FrameGraphPassPlan],
        hazards: &FrameGraphHazardReport,
        transition_capacity: usize,
        barrier_capacity: usize,
    ) -> Result<FrameGraphBarrierPlan, &'static str> {
        if !hazards.hazards.is_empty() || hazards.overflow {
            return Err("frame graph hazards must be resolved before barrier planning");
        }
        if pass_plans.len() < self.passes.len() {
            return Err("missing frame graph pass plan");
        }

        let mut plan = FrameGraphBarrierPlan::new(transition_capacity, barrier_capacity);
        let mut states: Vec<Surface> = self
            .passes
            .iter()
            .map(|pass| pass.target.surface_ref().clone())
            .collect();

        for (access_index, access) in hazards.accesses.iter().enumerate() {
            match access.kind {
                FrameGraphAccessKind::TargetWrite => {
                    let target_index = access
                        .target_pass_index
                        .ok_or("invalid frame graph target write access")?
                        as usize;
                    let completed = pass_plans
                        .get(access.pass_index as usize)
                        .map(frame_graph_completed_access)
                        .unwrap_or_else(SurfaceState::empty);
                    if let Some(state) = states.get_mut(target_index) {
                        if completed.0 != 0 {
                            state.commit(completed);
                        }
                    } else {
                        return Err("frame graph target access out of range");
                    }
                    let first = plan.barriers.ops.len();
                    plan.push_transition(
                        access,
                        access_index,
                        SurfaceState::empty(),
                        completed,
                        first,
                        0,
                    )?;
                }
                FrameGraphAccessKind::SourceRead => {
                    let Some(target_pass_index) = access.target_pass_index else {
                        continue;
                    };
                    if target_pass_index >= access.pass_index {
                        return Err("invalid frame graph feedback access");
                    }
                    let target_index = target_pass_index as usize;
                    let desired = frame_graph_desired_source_access(pass_plans, access);
                    let state = states
                        .get_mut(target_index)
                        .ok_or("frame graph source access out of range")?;
                    let first = plan.barriers.ops.len();
                    state.prepare(desired, &mut plan.barriers);
                    if plan.barriers.overflow {
                        return Err("frame graph barrier storage overflow");
                    }
                    let count = plan.barriers.ops.len() - first;
                    plan.push_transition(
                        access,
                        access_index,
                        desired,
                        SurfaceState::empty(),
                        first,
                        count,
                    )?;
                }
            }
        }

        Ok(plan)
    }

    pub fn build_barriers_prepared(
        &self,
        pass_plans: &[FrameGraphPassPlan],
    ) -> Result<FrameGraphBarrierPlan, &'static str> {
        let hazards = self.analyze_hazards_prepared()?;
        let transition_capacity = hazards.accesses.len();
        let barrier_capacity = hazards
            .accesses
            .len()
            .saturating_mul(4)
            .saturating_add(self.passes.len().saturating_mul(2));
        self.build_barriers_from_hazards(
            pass_plans,
            &hazards,
            transition_capacity,
            barrier_capacity,
        )
    }

    pub fn build_barriers_prepared_limited(
        &self,
        pass_plans: &[FrameGraphPassPlan],
        transition_capacity: usize,
        barrier_capacity: usize,
    ) -> Result<FrameGraphBarrierPlan, &'static str> {
        let hazards = self.analyze_hazards_prepared()?;
        self.build_barriers_from_hazards(
            pass_plans,
            &hazards,
            transition_capacity,
            barrier_capacity,
        )
    }

    pub fn plan_for_backend_prepared<B: Backend + ?Sized>(
        &self,
        backend: &B,
        policy: TilePolicy,
        limits: FramePlanLimits,
    ) -> Result<FrameGraphPlan, &'static str> {
        if self.passes.is_empty() {
            return Err("frame graph has no passes");
        }

        let mut graph_plan = FrameGraphPlan {
            passes: Vec::with_capacity(self.passes.len()),
            hazards: FrameGraphHazardReport::default(),
            graph_barriers: FrameGraphBarrierPlan::default(),
            stats: FrameGraphPlanStats {
                pass_count: self.passes.len() as u32,
                ..FrameGraphPlanStats::default()
            },
        };

        let (hazards, hazard_stats) =
            self.analyze_hazards_range(0, self.passes.len())
                .map_err(|err| {
                    graph_plan.stats.validation_failure_count += 1;
                    err
                })?;
        graph_plan.hazards = hazards;
        add_plan_hazard_stats(&mut graph_plan.stats, &hazard_stats);

        for index in 0..self.passes.len() {
            self.validate_pass(index).map_err(|err| {
                graph_plan.stats.validation_failure_count += 1;
                err
            })?;
            let pass = &self.passes[index];
            let pass_plan =
                pass.list
                    .plan_for_backend(pass.target.surface_ref(), backend, policy, limits);
            graph_plan.stats.planned_pass_count += 1;
            add_pass_plan_stats(&mut graph_plan.stats, &pass_plan);
            graph_plan
                .passes
                .push(FrameGraphPassPlan { plan: pass_plan });
        }

        graph_plan.graph_barriers = self.build_barriers_from_hazards(
            &graph_plan.passes,
            &graph_plan.hazards,
            graph_plan.hazards.accesses.len(),
            graph_plan
                .hazards
                .accesses
                .len()
                .saturating_mul(4)
                .saturating_add(self.passes.len().saturating_mul(2)),
        )?;
        add_plan_graph_barrier_stats(&mut graph_plan.stats, &graph_plan.graph_barriers);

        Ok(graph_plan)
    }
}

fn display_list_has_layer(list: &DisplayList) -> bool {
    list.commands
        .iter()
        .any(|command| matches!(command, Command::BeginLayer { .. } | Command::EndLayer))
}

fn surface_alias(a: &Surface, b: &Surface) -> bool {
    if a.resource_id != 0 && b.resource_id != 0 {
        return a.resource_id == b.resource_id;
    }

    a.pixels.as_ptr() == b.pixels.as_ptr()
        && a.width == b.width
        && a.height == b.height
        && a.stride == b.stride
        && a.format == b.format
}

fn surface_alias_is_anonymous(a: &Surface, b: &Surface) -> bool {
    surface_alias(a, b) && (a.resource_id == 0 || b.resource_id == 0)
}

fn material_source_surface(material: &Material) -> Option<&Surface> {
    match material.mode {
        MaterialMode::Textured | MaterialMode::TexturedVertexColor => material
            .texture
            .as_ref()
            .and_then(|texture| texture.surface.as_ref()),
        MaterialMode::VertexColor | MaterialMode::SolidColor => None,
    }
}

fn command_source_surfaces(command: &Command) -> Vec<&Surface> {
    match command {
        Command::Blit { src, .. }
        | Command::BlitAffine { src, .. }
        | Command::MaskBlend { mask: src, .. } => vec![src],
        Command::DrawVertices { texture, .. }
        | Command::DrawMesh { texture, .. }
        | Command::DrawVerticesTransform { texture, .. }
        | Command::DrawMeshTransform { texture, .. }
        | Command::DrawVertexArray { texture, .. }
        | Command::DrawVertexArrayTransform { texture, .. } => texture.iter().collect(),
        Command::DrawVerticesMaterial { material, .. }
        | Command::DrawMeshMaterial { material, .. }
        | Command::DrawVerticesMaterialTransform { material, .. }
        | Command::DrawMeshMaterialTransform { material, .. }
        | Command::DrawVertexArrayMaterial { material, .. }
        | Command::DrawVertexArrayMaterialTransform { material, .. } => {
            material_source_surface(material).into_iter().collect()
        }
        _ => Vec::new(),
    }
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct ExecutorStats {
    pub native_soft_emulated_passes: u32,
    pub independent_fallback_passes: u32,
    pub ordered_direct_passes: u32,
    pub unsupported_passes: u32,
    pub layer_passes: u32,
    pub layer_fallback_passes: u32,
    pub fallback_downgrades: u32,
    pub executed_path_fallbacks: u32,
    pub downgraded_unsafe_fallbacks: u32,
    pub scratch_downgrades: u32,
    pub cache_hits: u32,
    pub cache_misses: u32,
    pub cache_stores: u32,
    pub cache_evictions: u32,
    pub cache_store_failures: u32,
    pub cache_policy_bypasses: u32,
    pub cache_policy_rejects: u32,
    pub cache_policy_pinned_skips: u32,
    pub cache_policy_budget_failures: u32,
    pub cache_bytes_used: usize,
    pub temporary_bytes_used: u32,
    pub high_watermark: usize,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct PlannedRenderError {
    pub message: &'static str,
    pub stats: ExecutorStats,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FallbackCacheEntry {
    pub valid: bool,
    pub cache_key: u64,
    pub cache_hint: FallbackCacheHint,
    pub bounds: Rect,
    pub format: Format,
    pub stride: u32,
    pub byte_size: usize,
    pub last_used_frame: u32,
    pub pixel_offset: usize,
    pub dependent_resource_id: u64,
    pub cache_class: CacheClass,
    pub cache_priority: CachePriority,
}

#[derive(Clone, Debug)]
pub struct FallbackCache {
    entries: Vec<FallbackCacheEntry>,
    entry_capacity: usize,
    pixels: Vec<u8>,
    pixels_used: usize,
    frame_counter: u32,
    policy: Option<CachePolicy>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum CacheStoreResult {
    Stored,
    StoredWithEviction,
    Failed,
    PolicyBypass,
    PolicyReject,
    PolicyPinnedSkip,
    PolicyBudgetFailure,
}

impl FallbackCache {
    pub fn new(byte_capacity: usize, entry_capacity: usize) -> Self {
        Self {
            entries: Vec::with_capacity(entry_capacity),
            entry_capacity,
            pixels: vec![0; byte_capacity],
            pixels_used: 0,
            frame_counter: 0,
            policy: None,
        }
    }

    pub fn clear(&mut self) {
        self.entries.clear();
        self.pixels_used = 0;
        self.frame_counter = 0;
    }

    pub fn set_policy(&mut self, policy: CachePolicy) {
        self.policy = Some(policy);
    }

    pub fn clear_policy(&mut self) {
        self.policy = None;
    }

    pub fn bytes_used(&self) -> usize {
        self.pixels_used
    }

    pub fn invalidate_resource(&mut self, resource_id: u64) {
        if resource_id == 0 {
            return;
        }

        for entry in &mut self.entries {
            if entry.valid && entry.dependent_resource_id == resource_id {
                entry.valid = false;
            }
        }
    }

    fn begin_frame(&mut self) {
        self.frame_counter = self.frame_counter.wrapping_add(1);
    }

    fn cacheable_surface(surface: &FallbackSurface) -> bool {
        surface.cache_key_stable
            && surface.cache_key != 0
            && matches!(
                surface.cache_hint,
                FallbackCacheHint::StaticCommand | FallbackCacheHint::ExternalResourceDependent
            )
    }

    fn fallback_policy(&self) -> Option<CachePolicy> {
        self.policy
            .filter(|policy| policy.cache_class == CacheClass::FallbackSurface)
    }

    fn entry_budget(&self, policy: CachePolicy) -> usize {
        if policy.entry_budget == 0 {
            self.entry_capacity
        } else {
            policy.entry_budget.min(self.entry_capacity)
        }
    }

    fn byte_budget(&self, policy: CachePolicy) -> usize {
        if policy.byte_budget == 0 {
            self.pixels.len()
        } else {
            policy.byte_budget.min(self.pixels.len())
        }
    }

    fn class_usage(&self, cache_class: CacheClass) -> (usize, usize, usize) {
        self.entries
            .iter()
            .filter(|entry| entry.valid && entry.cache_class == cache_class)
            .fold((0usize, 0usize, 0usize), |(count, bytes, pinned), entry| {
                (
                    count + 1,
                    bytes + entry.byte_size,
                    pinned + usize::from(entry.cache_priority == CachePriority::Pinned),
                )
            })
    }

    fn lookup(&mut self, surface: &FallbackSurface) -> Option<Surface> {
        if !Self::cacheable_surface(surface) {
            return None;
        }

        for entry in &mut self.entries {
            if !entry.valid
                || entry.cache_key != surface.cache_key
                || entry.cache_hint != surface.cache_hint
                || entry.dependent_resource_id != surface.dependent_resource_id
                || entry.bounds != surface.bounds
                || entry.format != surface.format
                || entry.stride != surface.stride
                || entry.byte_size != surface.estimated_bytes as usize
            {
                continue;
            }

            let start = entry.pixel_offset;
            let end = start + entry.byte_size;
            entry.last_used_frame = self.frame_counter;
            let bounds = surface.bounds.normalize();
            return Some(Surface {
                width: bounds.w as u32,
                height: bounds.h as u32,
                stride: surface.stride,
                format: surface.format,
                pixels: self.pixels[start..end].to_vec(),
                depth: None,
                stencil: None,
                state: SurfaceState::empty(),
                resource_id: 0,
                generation: 0,
                resource_slot: None,
            });
        }

        None
    }

    fn select_store_entry(&mut self, byte_size: usize) -> Option<(usize, bool)> {
        if self.entry_capacity == 0 || byte_size > self.pixels.len() {
            return None;
        }

        if let Some(index) = self
            .entries
            .iter()
            .position(|entry| !entry.valid && entry.byte_size >= byte_size)
        {
            return Some((index, false));
        }

        if self.entries.len() < self.entry_capacity
            && self.pixels_used + byte_size <= self.pixels.len()
        {
            let index = self.entries.len();
            let pixel_offset = self.pixels_used;
            self.pixels_used += byte_size;
            self.entries.push(FallbackCacheEntry {
                valid: false,
                cache_key: 0,
                cache_hint: FallbackCacheHint::None,
                bounds: Rect::default(),
                format: Format::Rgba8888,
                stride: 0,
                byte_size,
                last_used_frame: 0,
                pixel_offset,
                dependent_resource_id: 0,
                cache_class: CacheClass::FallbackSurface,
                cache_priority: CachePriority::Normal,
            });
            return Some((index, false));
        }

        self.entries
            .iter()
            .enumerate()
            .filter(|(_, entry)| entry.valid && entry.byte_size >= byte_size)
            .min_by_key(|(_, entry)| entry.last_used_frame)
            .map(|(index, _)| (index, true))
    }

    fn select_policy_store_entry(
        &mut self,
        byte_size: usize,
        policy: CachePolicy,
    ) -> Result<(usize, bool), CacheStoreResult> {
        if self.entry_capacity == 0 || byte_size > self.pixels.len() {
            return Err(CacheStoreResult::Failed);
        }

        if !policy.allow_store {
            return Err(CacheStoreResult::PolicyBypass);
        }

        let entry_budget = self.entry_budget(policy);
        let byte_budget = self.byte_budget(policy);
        if entry_budget == 0 || byte_size > byte_budget {
            return Err(CacheStoreResult::PolicyBudgetFailure);
        }

        let (class_count, class_bytes, pinned_count) =
            self.class_usage(CacheClass::FallbackSurface);
        if class_count < entry_budget && class_bytes + byte_size <= byte_budget {
            if let Some(index) = self
                .entries
                .iter()
                .position(|entry| !entry.valid && entry.byte_size >= byte_size)
            {
                return Ok((index, false));
            }

            if self.entries.len() < self.entry_capacity
                && self.pixels_used + byte_size <= self.pixels.len()
            {
                let index = self.entries.len();
                let pixel_offset = self.pixels_used;
                self.pixels_used += byte_size;
                self.entries.push(FallbackCacheEntry {
                    valid: false,
                    cache_key: 0,
                    cache_hint: FallbackCacheHint::None,
                    bounds: Rect::default(),
                    format: Format::Rgba8888,
                    stride: 0,
                    byte_size,
                    last_used_frame: 0,
                    pixel_offset,
                    dependent_resource_id: 0,
                    cache_class: CacheClass::FallbackSurface,
                    cache_priority: policy.default_priority,
                });
                return Ok((index, false));
            }
        }

        if !policy.allow_evict {
            return Err(CacheStoreResult::PolicyReject);
        }

        let victim = self
            .entries
            .iter()
            .enumerate()
            .filter(|(_, entry)| {
                if !entry.valid
                    || entry.cache_class != CacheClass::FallbackSurface
                    || entry.cache_priority == CachePriority::Pinned
                    || entry.byte_size < byte_size
                {
                    return false;
                }

                let next_bytes = class_bytes - entry.byte_size + byte_size;
                class_count <= entry_budget && next_bytes <= byte_budget
            })
            .min_by_key(|(_, entry)| entry.last_used_frame)
            .map(|(index, _)| index);

        if let Some(index) = victim {
            Ok((index, true))
        } else if pinned_count > 0 {
            Err(CacheStoreResult::PolicyPinnedSkip)
        } else {
            Err(CacheStoreResult::PolicyBudgetFailure)
        }
    }

    fn store(&mut self, surface: &FallbackSurface, pixels: &[u8]) -> CacheStoreResult {
        if !Self::cacheable_surface(surface) || pixels.len() < surface.estimated_bytes as usize {
            return CacheStoreResult::Failed;
        }

        let byte_size = surface.estimated_bytes as usize;
        let priority = self
            .fallback_policy()
            .map(|policy| policy.default_priority)
            .unwrap_or(CachePriority::Normal);
        let (index, evicted) = if let Some(policy) = self.fallback_policy() {
            match self.select_policy_store_entry(byte_size, policy) {
                Ok(selected) => selected,
                Err(result) => return result,
            }
        } else {
            let Some(selected) = self.select_store_entry(byte_size) else {
                return CacheStoreResult::Failed;
            };
            selected
        };

        let entry = &mut self.entries[index];
        let start = entry.pixel_offset;
        let end = start + byte_size;
        self.pixels[start..end].copy_from_slice(&pixels[..byte_size]);
        entry.valid = true;
        entry.cache_key = surface.cache_key;
        entry.cache_hint = surface.cache_hint;
        entry.bounds = surface.bounds;
        entry.format = surface.format;
        entry.stride = surface.stride;
        entry.byte_size = byte_size;
        entry.last_used_frame = self.frame_counter;
        entry.dependent_resource_id = surface.dependent_resource_id;
        entry.cache_class = CacheClass::FallbackSurface;
        entry.cache_priority = priority;

        if evicted {
            CacheStoreResult::StoredWithEviction
        } else {
            CacheStoreResult::Stored
        }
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
                    texture, mvp, state, ..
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

    fn caps(&self) -> Caps {
        Caps::soft_reference()
    }

    fn estimate(&self, list: &DisplayList, target: &Surface, plan: &FramePlan) -> CostEstimate {
        CostEstimate::soft_reference(list, target, plan)
    }

    fn render(
        &self,
        list: &DisplayList,
        target: &mut Surface,
    ) -> Result<Diagnostics, &'static str> {
        if list
            .commands
            .iter()
            .any(|command| matches!(command, Command::BeginLayer { .. } | Command::EndLayer))
        {
            return Err("layer workspace required");
        }

        if !target.is_valid() {
            return Err("invalid target surface");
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
                                    write_pixel_masked(
                                        target,
                                        x,
                                        y,
                                        v.color,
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
                                        && (!(0.0..=1.0).contains(&va.z01)
                                            || !(0.0..=1.0).contains(&vb.z01))
                                    {
                                        i += 2;
                                        continue;
                                    }
                                    line_3d(
                                        target,
                                        effective_3d_clip(target, &render_state, state),
                                        va.x.round() as i32,
                                        va.y.round() as i32,
                                        vb.x.round() as i32,
                                        vb.y.round() as i32,
                                        va.color,
                                        state.blend,
                                        state.color_write_mask,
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
    pub fn render_with_workspace(
        &self,
        list: &DisplayList,
        target: &mut Surface,
        workspace: &mut LayerWorkspace,
    ) -> Result<Diagnostics, &'static str> {
        if !list
            .commands
            .iter()
            .any(|command| matches!(command, Command::BeginLayer { .. } | Command::EndLayer))
        {
            return self.render(list, target);
        }

        if !target.is_valid() {
            return Err("invalid target surface");
        }

        let mut diag = Diagnostics::default();
        let mut pending: Vec<Command> = Vec::new();
        let mut current_state = SoftState::new(target);
        let mut current_stack = Vec::new();
        let mut index = 0usize;

        while index < list.commands.len() {
            match &list.commands[index] {
                Command::BeginLayer { opacity, blend, .. } => {
                    let layer_state = current_state;
                    if command_list_has_draw(&pending) {
                        let chunk = DisplayList {
                            commands: core::mem::take(&mut pending),
                        };
                        let chunk_diag = self.render(&chunk, target)?;
                        diag.op_count += chunk_diag.op_count;
                        diag.soft_ops += chunk_diag.soft_ops;
                        diag.unsupported_ops += chunk_diag.unsupported_ops;
                        diag.pixels_touched += chunk_diag.pixels_touched;
                    }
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
                Command::EndLayer => return Err("layer stack underflow"),
                command => {
                    if is_state_command(command) {
                        current_state.apply(command, target, &mut current_stack)?;
                    }
                    pending.push(command.clone());
                    index += 1;
                }
            }
        }

        if command_list_has_draw(&pending) {
            let chunk = DisplayList { commands: pending };
            let chunk_diag = self.render(&chunk, target)?;
            diag.op_count += chunk_diag.op_count;
            diag.soft_ops += chunk_diag.soft_ops;
            diag.unsupported_ops += chunk_diag.unsupported_ops;
            diag.pixels_touched += chunk_diag.pixels_touched;
        }

        target.commit(SurfaceState::CPU_WRITE);
        Ok(diag)
    }

    pub fn render_frame_graph(
        &self,
        graph: &mut FrameGraph<'_>,
    ) -> Result<FrameGraphStats, &'static str> {
        graph.stats = FrameGraphStats::default();
        if graph.passes.is_empty() {
            graph.stats.validation_failure_count += 1;
            return Err("frame graph has no passes");
        }
        graph.stats.pass_count = graph.passes.len() as u32;

        for index in 0..graph.passes.len() {
            if graph.passes[index].prepare.is_some() {
                let mut prepare = graph.passes[index].prepare.take().unwrap();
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

            if graph.passes[index].complete.is_some() {
                let mut complete = graph.passes[index].complete.take().unwrap();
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
    ) -> Result<FrameGraphStats, &'static str> {
        self.render_frame_graph(graph)
    }

    pub fn render_frame_graph_planned<B: Backend + ?Sized>(
        &self,
        graph: &mut FrameGraph<'_>,
        planning_backend: &B,
        policy: TilePolicy,
        limits: FramePlanLimits,
    ) -> Result<FrameGraphPlan, &'static str> {
        graph.stats = FrameGraphStats::default();
        if graph.passes.is_empty() {
            graph.stats.validation_failure_count += 1;
            return Err("frame graph has no passes");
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
            if graph.passes[index].prepare.is_some() {
                let mut prepare = graph.passes[index].prepare.take().unwrap();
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

            if graph.passes[index].complete.is_some() {
                let mut complete = graph.passes[index].complete.take().unwrap();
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
    ) -> Result<Diagnostics, &'static str> {
        let first = first as usize;
        let count = count as usize;
        let end = first.checked_add(count).ok_or("invalid command range")?;
        if first > list.commands.len() || end > list.commands.len() {
            return Err("invalid command range");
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
    ) -> Result<(), &'static str> {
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
            return Err("invalid fallback bounds");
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
                message: "invalid target surface",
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
                    message: "layer workspace required",
                    stats,
                });
            };
            self.render_with_workspace(list, target, layer_workspace)
                .map_err(|message| PlannedRenderError {
                    message,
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
                        .map_err(|message| PlannedRenderError {
                            message,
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
                        .map_err(|message| PlannedRenderError {
                            message,
                            stats: stats.clone(),
                        })?;
                    } else {
                        stats.ordered_direct_passes += 1;
                        self.render_range(list, pass.first_op, pass.op_count, target)
                            .map_err(|message| PlannedRenderError {
                                message,
                                stats: stats.clone(),
                            })?;
                    }
                }
                RenderPassKind::Unsupported => {
                    stats.unsupported_passes += 1;
                    return Err(PlannedRenderError {
                        message: "unsupported render pass",
                        stats,
                    });
                }
            }
        }

        target.commit(SurfaceState::CPU_WRITE);
        Ok(stats)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use fgfx_core::{
        FallbackCacheHint, FramePlanLimits, GlyphAtlas, GlyphInstance, IndexBuffer, Light, Mesh,
        Point, Rect, RenderState3d, ResourceKind, ResourceRegistry, TextGlyph, TextLayout,
        IDENTITY_MVP,
    };

    struct LimitedBackend;

    impl Backend for LimitedBackend {
        fn name(&self) -> &'static str {
            "limited-native"
        }

        fn caps(&self) -> Caps {
            Caps {
                profile_2d: true,
                clear: true,
                fill_rect: true,
                line: true,
                blit: true,
                filter_nearest: true,
                clip: true,
                command_list: true,
                ..Caps::default()
            }
        }

        fn render(
            &self,
            list: &DisplayList,
            target: &mut Surface,
        ) -> Result<Diagnostics, &'static str> {
            SoftBackend.render(list, target)
        }
    }

    fn planned_limits() -> FramePlanLimits {
        FramePlanLimits {
            dirty_capacity: 8,
            tile_capacity: 16,
            barrier_capacity: 8,
            pass_capacity: 8,
            fallback_surface_capacity: 4,
            composite_capacity: 4,
        }
    }

    fn render_reference_and_planned(
        list: &DisplayList,
        target: &Surface,
        scratch_limit: usize,
    ) -> (Surface, Surface, ExecutorStats) {
        let mut reference = target.clone();
        let mut planned = target.clone();
        let plan = list.plan_for_backend(
            target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        let stats = SoftBackend
            .render_planned(list, &mut planned, &plan, scratch_limit)
            .unwrap();
        SoftBackend.render(list, &mut reference).unwrap();
        (reference, planned, stats)
    }

    fn render_reference_and_planned_with_cache(
        list: &DisplayList,
        target: &Surface,
        scratch_limit: usize,
        cache: &mut FallbackCache,
    ) -> (Surface, Surface, ExecutorStats) {
        let mut reference = target.clone();
        let mut planned = target.clone();
        let plan = list.plan_for_backend(
            target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        let stats = SoftBackend
            .render_planned_with_cache(list, &mut planned, &plan, scratch_limit, cache)
            .unwrap();
        SoftBackend.render(list, &mut reference).unwrap();
        (reference, planned, stats)
    }

    fn render_reference_and_planned_with_layer_workspace(
        list: &DisplayList,
        target: &Surface,
        scratch_limit: usize,
    ) -> (Surface, Surface, ExecutorStats) {
        let mut reference = target.clone();
        let mut planned = target.clone();
        let plan = list.plan_for_backend(
            target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        let mut reference_workspace = LayerWorkspace::new(4096);
        let mut planned_workspace = LayerWorkspace::new(4096);
        SoftBackend
            .render_with_workspace(list, &mut reference, &mut reference_workspace)
            .unwrap();
        let stats = SoftBackend
            .render_planned_with_workspace(
                list,
                &mut planned,
                &plan,
                scratch_limit,
                &mut planned_workspace,
            )
            .unwrap();
        (reference, planned, stats)
    }

    fn quad_source() -> Surface {
        let mut surface = Surface::new(4, 4, Format::Rgba8888);
        let pixels = [
            255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255, 255, 255, 0, 255,
            0, 255, 255, 255, 255, 0, 255, 255, 128, 128, 128, 255, 64, 0, 0, 255, 0, 64, 0, 255,
            0, 0, 64, 255, 64, 64, 64, 255, 255, 128, 0, 255, 0, 128, 255, 255, 128, 0, 255, 255,
            255, 255, 128, 255,
        ];
        surface.pixels.copy_from_slice(&pixels);
        surface
    }

    fn affine_identity_to(x: i32, y: i32) -> Transform2d {
        Transform2d {
            m00: 65_536,
            m01: 0,
            m02: -x * 65_536,
            m10: 0,
            m11: 65_536,
            m12: -y * 65_536,
        }
    }

    #[test]
    fn fill_rect_draws_expected_pixel() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.fill_rect(
            Rect {
                x: 2,
                y: 3,
                w: 5,
                h: 6,
            },
            Color::rgba(255, 32, 16, 255),
            Blend::Replace,
        );

        let diag = SoftBackend.render(&list, &mut target).unwrap();
        assert_eq!(diag.op_count, 2);
        assert_eq!(read_pixel(&target, 4, 4), Color::rgba(255, 32, 16, 255));
    }

    #[test]
    fn triangle_updates_color_and_depth() {
        let mut target = Surface::new(32, 32, Format::Rgba8888).with_depth();
        let mut list = DisplayList::default();
        let vertices = vec![
            Vertex::new(-0.8, -0.8, 0.2, Color::rgba(255, 0, 0, 255)),
            Vertex::new(0.8, -0.8, 0.2, Color::rgba(0, 255, 0, 255)),
            Vertex::new(0.0, 0.8, 0.2, Color::rgba(0, 0, 255, 255)),
        ];
        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Triangles,
            vertices,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d {
                depth_func: DepthFunc::Less,
                depth_write: true,
                ..RenderState3d::default()
            },
        });

        SoftBackend.render(&list, &mut target).unwrap();
        let center = read_pixel(&target, 16, 16);
        assert!(center.r != 0 || center.g != 0 || center.b != 0);
        assert!(target.depth.as_ref().unwrap()[16 * 32 + 16] < 1.0);
    }

    #[test]
    fn draw_mesh_matches_equivalent_draw_vertices() {
        let vertices = vec![
            Vertex::new(-0.8, -0.8, 0.2, Color::rgba(255, 0, 0, 255)),
            Vertex::new(0.8, -0.8, 0.2, Color::rgba(255, 0, 0, 255)),
            Vertex::new(0.0, 0.8, 0.2, Color::rgba(255, 0, 0, 255)),
        ];
        let mesh = Mesh::new(
            Primitive::Triangles,
            vertices.clone(),
            Some(IndexBuffer::u16(vec![0, 1, 2])),
        );
        let mut vertices_list = DisplayList::default();
        vertices_list.clear(Color::rgba(0, 0, 0, 255));
        vertices_list.commands.push(Command::DrawVertices {
            primitive: Primitive::Triangles,
            vertices,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d::default(),
        });

        let mut mesh_list = DisplayList::default();
        mesh_list.clear(Color::rgba(0, 0, 0, 255));
        mesh_list
            .draw_mesh(mesh, None, IDENTITY_MVP, RenderState3d::default())
            .unwrap();

        let mut vertices_target = Surface::new(16, 16, Format::Rgba8888);
        let mut mesh_target = Surface::new(16, 16, Format::Rgba8888);
        SoftBackend
            .render(&vertices_list, &mut vertices_target)
            .unwrap();
        SoftBackend.render(&mesh_list, &mut mesh_target).unwrap();
        assert_eq!(vertices_target.pixels, mesh_target.pixels);
    }

    #[test]
    fn material_modes_render_through_fixed_pipeline() {
        let mesh = Mesh::new(
            Primitive::Triangles,
            vec![
                Vertex::new(-0.8, -0.8, 0.2, Color::rgba(255, 0, 0, 255)),
                Vertex::new(0.8, -0.8, 0.2, Color::rgba(0, 255, 0, 255)),
                Vertex::new(0.0, 0.8, 0.2, Color::rgba(0, 0, 255, 255)),
            ],
            Some(IndexBuffer::u16(vec![0, 1, 2])),
        );
        let mut texture_surface = Surface::new(2, 2, Format::Rgba8888);
        texture_surface.pixels = vec![
            24, 192, 64, 255, 24, 192, 64, 255, 24, 192, 64, 255, 24, 192, 64, 255,
        ];
        let texture = fgfx_core::Texture::new(texture_surface);

        let mut solid_list = DisplayList::default();
        solid_list.clear(Color::rgba(0, 0, 0, 255));
        solid_list
            .draw_mesh_material(
                mesh.clone(),
                Material::new(
                    MaterialMode::SolidColor,
                    Color::rgba(180, 48, 220, 255),
                    None,
                ),
                IDENTITY_MVP,
                RenderState3d::default(),
            )
            .unwrap();
        let mut solid_target = Surface::new(32, 32, Format::Rgba8888);
        SoftBackend.render(&solid_list, &mut solid_target).unwrap();
        assert_eq!(
            read_pixel(&solid_target, 16, 16),
            Color::rgba(180, 48, 220, 255)
        );

        let mut textured_list = DisplayList::default();
        textured_list.clear(Color::rgba(0, 0, 0, 255));
        textured_list
            .draw_mesh_material(
                mesh,
                Material::new(
                    MaterialMode::Textured,
                    Color::rgba(128, 255, 128, 255),
                    Some(texture),
                ),
                IDENTITY_MVP,
                RenderState3d::default(),
            )
            .unwrap();
        let mut textured_target = Surface::new(32, 32, Format::Rgba8888);
        SoftBackend
            .render(&textured_list, &mut textured_target)
            .unwrap();
        assert_eq!(
            read_pixel(&textured_target, 16, 16),
            Color::rgba(12, 192, 32, 255)
        );
    }

    #[test]
    fn lambert_lighting_affects_material_rgb_only() {
        let mesh = Mesh::new(
            Primitive::Triangles,
            vec![
                Vertex::new(-0.8, -0.8, 0.2, Color::rgba(255, 255, 255, 255)),
                Vertex::new(0.8, -0.8, 0.2, Color::rgba(255, 255, 255, 255)),
                Vertex::new(0.0, 0.8, 0.2, Color::rgba(255, 255, 255, 255)),
            ],
            None,
        );
        let mut material = Material::new(
            MaterialMode::SolidColor,
            Color::rgba(200, 100, 50, 255),
            None,
        );
        material.shading = MaterialShading::Lambert;

        let mut directional_state = RenderState3d::default();
        directional_state.lights.push(Light::directional(
            0.0,
            0.0,
            1.0,
            Color::rgba(255, 255, 255, 255),
        ));

        let mut list = DisplayList::default();
        list.clear(Color::rgba(0, 0, 0, 255));
        list.draw_mesh_material(
            mesh.clone(),
            material.clone(),
            IDENTITY_MVP,
            directional_state,
        )
        .unwrap();
        let mut target = Surface::new(32, 32, Format::Rgba8888);
        SoftBackend.render(&list, &mut target).unwrap();
        assert_eq!(read_pixel(&target, 16, 16), Color::rgba(200, 100, 50, 255));

        let mut point_state = RenderState3d::default();
        point_state.ambient_light = Color::rgba(32, 32, 32, 255);
        point_state.lights.push(Light::point(
            0.0,
            0.0,
            1.0,
            4.0,
            Color::rgba(255, 255, 255, 255),
        ));

        let mut point_list = DisplayList::default();
        point_list.clear(Color::rgba(0, 0, 0, 255));
        point_list
            .draw_mesh_material(mesh, material, IDENTITY_MVP, point_state)
            .unwrap();
        let mut point_target = Surface::new(32, 32, Format::Rgba8888);
        SoftBackend.render(&point_list, &mut point_target).unwrap();
        let center = read_pixel(&point_target, 16, 16);
        assert!(center.r > 32 && center.g > 16 && center.b > 8);
        assert_eq!(center.a, 255);
    }

    #[test]
    fn points_and_lines_respect_3d_clip_and_color_mask() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        let points = vec![
            Vertex::new(-0.733_333, 0.733_333, 0.2, Color::rgba(255, 0, 0, 255)),
            Vertex::new(-0.333_333, 0.333_333, 0.2, Color::rgba(255, 0, 0, 255)),
        ];
        let line = vec![
            Vertex::new(-0.466_667, -0.466_667, 0.2, Color::rgba(255, 255, 0, 255)),
            Vertex::new(0.466_667, 0.466_667, 0.2, Color::rgba(255, 255, 0, 255)),
        ];

        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.push_state().unwrap();
        list.clip_rect(Rect::new(4, 4, 8, 8));
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Points,
            vertices: points,
            indices: vec![1, 0],
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d::default(),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Lines,
            vertices: line,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d {
                color_write_mask: ColorWriteMask::G,
                ..RenderState3d::default()
            },
        });
        list.pop_state().unwrap();

        SoftBackend.render(&list, &mut target).unwrap();
        assert_eq!(read_pixel(&target, 2, 2), Color::rgba(0, 0, 0, 255));
        assert_eq!(read_pixel(&target, 5, 5), Color::rgba(255, 0, 0, 255));
        assert_eq!(read_pixel(&target, 8, 7), Color::rgba(0, 255, 0, 255));
    }

    #[test]
    fn rgb565_texture_blends_through_3d_pipeline() {
        let mut target = Surface::new(24, 24, Format::Rgba8888);
        let mut texture = Surface::new(2, 2, Format::Rgb565);
        texture.pixels = vec![0x1f, 0x00, 0x1f, 0x00, 0x1f, 0x00, 0x1f, 0x00];
        let mut list = DisplayList::default();
        let vertices = vec![
            Vertex::new(-0.8, -0.8, 0.2, Color::rgba(255, 255, 255, 128)),
            Vertex::new(0.8, -0.8, 0.2, Color::rgba(255, 255, 255, 128)),
            Vertex::new(0.0, 0.8, 0.2, Color::rgba(255, 255, 255, 128)),
        ];

        list.commands.push(Command::Clear {
            color: Color::rgba(255, 0, 0, 255),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Triangles,
            vertices,
            indices: Vec::new(),
            texture: Some(texture),
            mvp: IDENTITY_MVP,
            state: RenderState3d {
                blend: Blend::SrcOver,
                ..RenderState3d::default()
            },
        });

        SoftBackend.render(&list, &mut target).unwrap();
        let center = read_pixel(&target, 12, 12);
        assert!((126..=128).contains(&center.r));
        assert_eq!(center.g, 0);
        assert!((127..=129).contains(&center.b));
        assert_eq!(center.a, 255);
    }

    #[test]
    fn near_plane_clips_lines() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        let vertices = vec![
            Vertex {
                x: 0.0,
                y: 0.0,
                z: 0.0,
                w: -0.000_001,
                u: 0.0,
                v: 0.0,
                color: Color::rgba(255, 0, 0, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
            Vertex {
                x: 0.2,
                y: 0.0,
                z: 0.0,
                w: 1.0,
                u: 0.0,
                v: 0.0,
                color: Color::rgba(0, 255, 0, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
        ];

        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Lines,
            vertices,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d::default(),
        });

        SoftBackend.render(&list, &mut target).unwrap();
        let pixel = read_pixel(&target, 10, 8);
        assert!(pixel.r != 0 || pixel.g != 0 || pixel.b != 0);
    }

    #[test]
    fn near_plane_clips_triangles() {
        let mut target = Surface::new(24, 24, Format::Rgba8888);
        let mut list = DisplayList::default();
        let vertices = vec![
            Vertex {
                x: 0.0,
                y: 0.0,
                z: 0.0,
                w: -0.000_001,
                u: 0.0,
                v: 0.0,
                color: Color::rgba(255, 0, 0, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
            Vertex {
                x: -0.4,
                y: -0.4,
                z: 0.0,
                w: 1.0,
                u: 0.0,
                v: 0.0,
                color: Color::rgba(0, 255, 0, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
            Vertex {
                x: 0.4,
                y: -0.4,
                z: 0.0,
                w: 1.0,
                u: 0.0,
                v: 0.0,
                color: Color::rgba(0, 0, 255, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
        ];

        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Triangles,
            vertices,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d::default(),
        });

        SoftBackend.render(&list, &mut target).unwrap();
        let pixel = read_pixel(&target, 12, 18);
        assert!(pixel.r != 0 || pixel.g != 0 || pixel.b != 0);
    }

    #[test]
    fn near_plane_rejects_all_behind_triangles() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        let vertices = vec![
            Vertex {
                x: -0.2,
                y: -0.2,
                z: 0.0,
                w: -0.000_001,
                u: 0.0,
                v: 0.0,
                color: Color::rgba(255, 0, 0, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
            Vertex {
                x: 0.2,
                y: -0.2,
                z: 0.0,
                w: -0.000_001,
                u: 0.0,
                v: 0.0,
                color: Color::rgba(255, 0, 0, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
            Vertex {
                x: 0.0,
                y: 0.2,
                z: 0.0,
                w: -0.000_001,
                u: 0.0,
                v: 0.0,
                color: Color::rgba(255, 0, 0, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
        ];

        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Triangles,
            vertices,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d::default(),
        });

        SoftBackend.render(&list, &mut target).unwrap();
        assert_eq!(read_pixel(&target, 8, 8), Color::rgba(0, 0, 0, 255));
    }

    #[test]
    fn frustum_rejects_points_outside_z_even_without_depth_clip() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        let vertices = vec![Vertex {
            x: 0.0,
            y: 0.0,
            z: 2.0,
            w: 1.0,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(255, 0, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        }];

        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Points,
            vertices,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d::default(),
        });

        SoftBackend.render(&list, &mut target).unwrap();
        assert_eq!(read_pixel(&target, 8, 8), Color::rgba(0, 0, 0, 255));
    }

    #[test]
    fn depth_clip_mode_clamp_allows_far_point() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        let vertices = vec![Vertex {
            x: 0.0,
            y: 0.0,
            z: 2.0,
            w: 1.0,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(255, 0, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        }];

        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Points,
            vertices,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d {
                depth_clip_mode: DepthClipMode::Clamp,
                depth_clip: true,
                ..RenderState3d::default()
            },
        });

        SoftBackend.render(&list, &mut target).unwrap();
        assert_eq!(read_pixel(&target, 8, 8), Color::rgba(255, 0, 0, 255));
    }

    #[test]
    fn depth_clip_mode_disabled_keeps_depth_clip_guard() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        let rejected = vec![Vertex {
            x: 0.0,
            y: 0.0,
            z: 2.0,
            w: 1.0,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(255, 0, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        }];
        let accepted = vec![Vertex {
            color: Color::rgba(0, 255, 0, 255),
            ..rejected[0]
        }];

        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Points,
            vertices: rejected,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d {
                depth_clip_mode: DepthClipMode::Disabled,
                depth_clip: true,
                ..RenderState3d::default()
            },
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Points,
            vertices: accepted,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d {
                depth_clip_mode: DepthClipMode::Disabled,
                depth_clip: false,
                ..RenderState3d::default()
            },
        });

        SoftBackend.render(&list, &mut target).unwrap();
        assert_eq!(read_pixel(&target, 8, 8), Color::rgba(0, 255, 0, 255));
    }

    #[test]
    fn frustum_clips_lines_against_xy_planes() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        let vertices = vec![
            Vertex::new(-0.2, 0.0, 0.0, Color::rgba(0, 255, 0, 255)),
            Vertex::new(2.0, 0.0, 0.0, Color::rgba(255, 0, 0, 255)),
        ];

        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Lines,
            vertices,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d::default(),
        });

        SoftBackend.render(&list, &mut target).unwrap();
        let pixel = read_pixel(&target, 9, 8);
        assert!(pixel.r != 0 || pixel.g != 0 || pixel.b != 0);
    }

    #[test]
    fn frustum_clips_triangles_against_z_planes() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        let vertices = vec![
            Vertex {
                x: 0.0,
                y: 0.8,
                z: 2.0,
                w: 1.0,
                u: 0.5,
                v: 1.0,
                color: Color::rgba(255, 0, 0, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
            Vertex {
                x: -0.6,
                y: -0.6,
                z: 0.0,
                w: 1.0,
                u: 0.0,
                v: 0.0,
                color: Color::rgba(0, 255, 0, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
            Vertex {
                x: 0.6,
                y: -0.6,
                z: 0.0,
                w: 1.0,
                u: 1.0,
                v: 0.0,
                color: Color::rgba(0, 0, 255, 255),
                normal_x: 0.0,
                normal_y: 0.0,
                normal_z: 1.0,
            },
        ];

        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Triangles,
            vertices,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d::default(),
        });

        SoftBackend.render(&list, &mut target).unwrap();
        let pixel = read_pixel(&target, 8, 10);
        assert!(pixel.r != 0 || pixel.g != 0 || pixel.b != 0);
    }

    #[test]
    fn fill_path_uses_even_odd_polygon() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.fill_path(
            vec![
                Point { x: 4, y: 4 },
                Point { x: 12, y: 4 },
                Point { x: 8, y: 12 },
            ],
            Color::rgba(255, 255, 0, 255),
            Blend::Replace,
        );

        SoftBackend.render(&list, &mut target).unwrap();
        assert_eq!(read_pixel(&target, 8, 6), Color::rgba(255, 255, 0, 255));
    }

    #[test]
    fn soft_estimate_is_deterministic() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.fill_rect(
            Rect {
                x: 2,
                y: 2,
                w: 4,
                h: 4,
            },
            Color::rgba(255, 0, 0, 255),
            Blend::Replace,
        );

        let plan = list.plan_for_backend(
            &target,
            &SoftBackend,
            Default::default(),
            FramePlanLimits {
                dirty_capacity: 4,
                tile_capacity: 8,
                barrier_capacity: 4,
                pass_capacity: 4,
                fallback_surface_capacity: 4,
                composite_capacity: 4,
            },
        );

        assert_eq!(plan.cost.cpu_cycles, 256);
        assert_eq!(plan.cost.gpu_cycles, 0);
        assert_eq!(plan.cost.bus_bytes_written, 64);
        assert_eq!(plan.cost.submit_count, 1);
        assert_eq!(plan.cost.barrier_count, 0);
        assert_eq!(plan.cost.command_bytes, 32);
    }

    #[test]
    fn planned_gradient_fallback_matches_soft() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.fill_rect(
            Rect::new(0, 0, 32, 32),
            Color::rgba(16, 16, 16, 255),
            Blend::Replace,
        );
        list.commands.push(Command::GradientRect {
            rect: Rect::new(4, 4, 12, 12),
            c0: Color::rgba(255, 0, 0, 255),
            c1: Color::rgba(0, 0, 255, 255),
            vertical: true,
            blend: Blend::Replace,
        });
        list.fill_rect(
            Rect::new(20, 20, 6, 6),
            Color::rgba(0, 255, 0, 255),
            Blend::Replace,
        );

        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        assert_eq!(
            plan.fallback_surfaces[0].cache_hint,
            FallbackCacheHint::StaticCommand
        );
        assert_ne!(plan.fallback_surfaces[0].cache_key, 0);
        assert!(plan.fallback_surfaces[0].cache_key_stable);
        assert_eq!(plan.stats.cacheable_fallback_count, 1);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.native_soft_emulated_passes, 2);
        assert_eq!(stats.independent_fallback_passes, 1);
        assert_eq!(stats.fallback_downgrades, 0);
        assert!(stats.high_watermark > 0);
    }

    #[test]
    fn planned_mask_fallback_matches_soft() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut mask = Surface::new(4, 4, Format::A8);
        for (index, byte) in mask.pixels.iter_mut().enumerate() {
            *byte = (index * 16) as u8;
        }

        let mut list = DisplayList::default();
        list.fill_rect(
            Rect::new(0, 0, 16, 16),
            Color::rgba(32, 32, 32, 255),
            Blend::Replace,
        );
        list.commands.push(Command::MaskBlend {
            mask,
            mask_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(4, 4, 4, 4),
            color: Color::rgba(255, 255, 0, 255),
            blend: Blend::SrcOver,
        });

        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        assert_eq!(
            plan.fallback_surfaces[0].cache_hint,
            FallbackCacheHint::ExternalResourceDependent
        );
        assert_ne!(plan.fallback_surfaces[0].cache_key, 0);
        assert!(!plan.fallback_surfaces[0].cache_key_stable);
        assert_eq!(plan.stats.resource_dependent_fallback_count, 1);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.independent_fallback_passes, 1);
    }

    #[test]
    fn glyph_run_helper_matches_manual_mask_blends() {
        let mut atlas = GlyphAtlas::new(8, 4, 2);
        atlas.upload(1, 2, 2, &[255, 128, 64, 0], 2).unwrap();
        atlas.upload(2, 2, 2, &[0, 64, 128, 255], 2).unwrap();
        let color = Color::rgba(200, 20, 40, 255);
        let clear = Color::rgba(4, 5, 6, 255);

        let (mask_a, rect_a) = atlas.mask_surface(1).unwrap();
        let (mask_b, rect_b) = atlas.mask_surface(2).unwrap();
        let mut manual = DisplayList::default();
        manual.clear(clear);
        manual.commands.push(Command::MaskBlend {
            mask: mask_a,
            mask_rect: rect_a,
            dst_rect: Rect::new(1, 1, 2, 2),
            color,
            blend: Blend::SrcOver,
        });
        manual.commands.push(Command::MaskBlend {
            mask: mask_b,
            mask_rect: rect_b,
            dst_rect: Rect::new(4, 2, 2, 2),
            color,
            blend: Blend::SrcOver,
        });

        let mut expanded = DisplayList::default();
        expanded.clear(clear);
        expanded
            .glyph_run_mask_blend(
                &atlas,
                &[
                    GlyphInstance {
                        glyph_id: 1,
                        x: 1,
                        y: 1,
                    },
                    GlyphInstance {
                        glyph_id: 2,
                        x: 4,
                        y: 2,
                    },
                ],
                color,
                Blend::SrcOver,
            )
            .unwrap();

        let mut manual_target = Surface::new(8, 5, Format::Rgba8888);
        let mut expanded_target = manual_target.clone();
        SoftBackend.render(&manual, &mut manual_target).unwrap();
        SoftBackend.render(&expanded, &mut expanded_target).unwrap();
        assert_eq!(manual_target.pixels, expanded_target.pixels);
    }

    #[test]
    fn text_mask_blend_helper_matches_manual_mask_blends() {
        let mut atlas = GlyphAtlas::new(8, 4, 2);
        atlas.upload(1, 2, 2, &[255, 128, 64, 0], 2).unwrap();
        atlas.upload(2, 2, 2, &[0, 64, 128, 255], 2).unwrap();
        let color = Color::rgba(200, 20, 40, 255);
        let clear = Color::rgba(4, 5, 6, 255);
        let glyphs = [
            TextGlyph {
                glyph_id: 1,
                advance_x: 3,
                offset_x: 1,
                offset_y: -1,
            },
            TextGlyph {
                glyph_id: 2,
                advance_x: 4,
                offset_x: 0,
                offset_y: 0,
            },
        ];
        let layout = TextLayout {
            baseline_x: 1,
            baseline_y: 2,
            glyphs: &glyphs,
            capacity: 2,
        };

        let (mask_a, rect_a) = atlas.mask_surface(1).unwrap();
        let (mask_b, rect_b) = atlas.mask_surface(2).unwrap();
        let mut manual = DisplayList::default();
        manual.clear(clear);
        manual.commands.push(Command::MaskBlend {
            mask: mask_a,
            mask_rect: rect_a,
            dst_rect: Rect::new(2, 1, 2, 2),
            color,
            blend: Blend::SrcOver,
        });
        manual.commands.push(Command::MaskBlend {
            mask: mask_b,
            mask_rect: rect_b,
            dst_rect: Rect::new(4, 2, 2, 2),
            color,
            blend: Blend::SrcOver,
        });

        let mut expanded = DisplayList::default();
        expanded.clear(clear);
        expanded
            .text_mask_blend(&atlas, &layout, color, Blend::SrcOver)
            .unwrap();

        let mut manual_target = Surface::new(10, 6, Format::Rgba8888);
        let mut expanded_target = manual_target.clone();
        SoftBackend.render(&manual, &mut manual_target).unwrap();
        SoftBackend.render(&expanded, &mut expanded_target).unwrap();
        assert_eq!(manual_target.pixels, expanded_target.pixels);
    }

    #[test]
    fn planned_path_fallback_downgrades_but_matches_soft() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.fill_rect(
            Rect::new(0, 0, 16, 16),
            Color::rgba(8, 8, 8, 255),
            Blend::Replace,
        );
        list.fill_path(
            vec![
                Point { x: 4, y: 4 },
                Point { x: 12, y: 4 },
                Point { x: 8, y: 12 },
            ],
            Color::rgba(255, 0, 255, 255),
            Blend::Replace,
        );

        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.fallback_downgrades, 1);
        assert_eq!(stats.downgraded_unsafe_fallbacks, 1);
        assert_eq!(stats.ordered_direct_passes, 1);
    }

    #[test]
    fn planned_fill_path_src_over_fallback_matches_soft() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.fill_rect(
            Rect::new(0, 0, 16, 16),
            Color::rgba(16, 24, 32, 255),
            Blend::Replace,
        );
        list.fill_path(
            vec![
                Point { x: 4, y: 4 },
                Point { x: 12, y: 4 },
                Point { x: 8, y: 12 },
            ],
            Color::rgba(255, 0, 255, 160),
            Blend::SrcOver,
        );

        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        assert_eq!(
            plan.fallback_surfaces[0].cache_hint,
            FallbackCacheHint::StaticCommand
        );
        assert_ne!(plan.fallback_surfaces[0].cache_key, 0);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.independent_fallback_passes, 1);
        assert_eq!(stats.executed_path_fallbacks, 1);
        assert_eq!(stats.fallback_downgrades, 0);
    }

    #[test]
    fn planned_stateful_fill_path_is_ordered_direct() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.fill_rect(
            Rect::new(0, 0, 16, 16),
            Color::rgba(8, 12, 16, 255),
            Blend::Replace,
        );
        list.push_state().unwrap();
        list.clip_rect(Rect::new(3, 3, 10, 10));
        list.set_opacity(128);
        list.set_transform(Transform2d {
            m00: 65_536,
            m01: 0,
            m02: 2 * 65_536,
            m10: 0,
            m11: 65_536,
            m12: 1 * 65_536,
        });
        list.fill_path(
            vec![
                Point { x: 2, y: 2 },
                Point { x: 10, y: 2 },
                Point { x: 6, y: 10 },
            ],
            Color::rgba(255, 0, 0, 255),
            Blend::SrcOver,
        );
        list.pop_state().unwrap();

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        assert_eq!(plan.fallback_surfaces.len(), 0);
        assert_eq!(plan.stats.fallback_independent, 0);
        assert_eq!(plan.stats.fallback_ordered_direct, 1);
        assert_eq!(
            plan.passes
                .iter()
                .filter(|pass| pass.fallback == FallbackKind::OrderedDirectSoftware)
                .count(),
            1
        );

        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.independent_fallback_passes, 0);
        assert_eq!(stats.ordered_direct_passes, 1);
    }

    #[test]
    fn planned_stroke_path_add_fallback_matches_soft() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.fill_rect(
            Rect::new(0, 0, 16, 16),
            Color::rgba(4, 8, 12, 255),
            Blend::Replace,
        );
        list.commands.push(Command::StrokePath {
            points: vec![
                Point { x: 3, y: 3 },
                Point { x: 12, y: 3 },
                Point { x: 12, y: 12 },
                Point { x: 3, y: 12 },
            ],
            closed: true,
            color: Color::rgba(32, 64, 128, 96),
            blend: Blend::Add,
        });

        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.independent_fallback_passes, 1);
        assert_eq!(stats.executed_path_fallbacks, 1);
        assert_eq!(stats.fallback_downgrades, 0);
    }

    #[test]
    fn planned_affine_fallback_matches_soft() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let src = quad_source();
        let mut list = DisplayList::default();
        list.fill_rect(
            Rect::new(0, 0, 16, 16),
            Color::rgba(8, 12, 16, 255),
            Blend::Replace,
        );
        list.blit_affine(
            src,
            Rect::new(0, 0, 4, 4),
            Rect::new(4, 4, 4, 4),
            affine_identity_to(4, 4),
            Filter::Nearest,
            Blend::SrcOver,
            AlphaMode::Straight,
        );

        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        assert_eq!(plan.fallback_surfaces.len(), 1);
        assert_eq!(
            plan.fallback_surfaces[0].cache_hint,
            FallbackCacheHint::ExternalResourceDependent
        );
        assert_ne!(plan.fallback_surfaces[0].cache_key, 0);
        assert!(!plan.fallback_surfaces[0].cache_key_stable);
        assert_eq!(plan.stats.resource_dependent_fallback_count, 1);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.independent_fallback_passes, 1);
        assert_eq!(stats.fallback_downgrades, 0);
    }

    #[test]
    fn planned_affine_replace_fallback_downgrades() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let src = quad_source();
        let mut list = DisplayList::default();
        list.blit_affine(
            src,
            Rect::new(0, 0, 4, 4),
            Rect::new(4, 4, 4, 4),
            affine_identity_to(4, 4),
            Filter::Nearest,
            Blend::Replace,
            AlphaMode::Straight,
        );

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        assert_eq!(plan.passes[0].fallback, FallbackKind::OrderedDirectSoftware);
        assert!(plan.fallback_surfaces.is_empty());
        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.independent_fallback_passes, 0);
    }

    #[test]
    fn planned_scratch_shortage_downgrades() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::GradientRect {
            rect: Rect::new(4, 4, 12, 12),
            c0: Color::rgba(255, 0, 0, 255),
            c1: Color::rgba(0, 0, 255, 255),
            vertical: true,
            blend: Blend::Replace,
        });

        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 8);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.independent_fallback_passes, 0);
        assert_eq!(stats.fallback_downgrades, 1);
        assert_eq!(stats.scratch_downgrades, 1);
    }

    #[test]
    fn planned_affine_scratch_shortage_downgrades() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let src = quad_source();
        let mut list = DisplayList::default();
        list.blit_affine(
            src,
            Rect::new(0, 0, 4, 4),
            Rect::new(4, 4, 4, 4),
            affine_identity_to(4, 4),
            Filter::Nearest,
            Blend::SrcOver,
            AlphaMode::Straight,
        );

        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 8);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.independent_fallback_passes, 0);
        assert_eq!(stats.fallback_downgrades, 1);
        assert_eq!(stats.scratch_downgrades, 1);
    }

    #[test]
    fn planned_path_point_scratch_shortage_downgrades() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.fill_path(
            vec![
                Point { x: 4, y: 4 },
                Point { x: 12, y: 4 },
                Point { x: 8, y: 12 },
            ],
            Color::rgba(255, 0, 255, 160),
            Blend::SrcOver,
        );

        let (reference, planned, stats) = render_reference_and_planned(&list, &target, 330);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.independent_fallback_passes, 0);
        assert_eq!(stats.fallback_downgrades, 1);
        assert_eq!(stats.scratch_downgrades, 1);
    }

    #[test]
    fn planned_gradient_fallback_cache_hit_with_tiny_scratch() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::GradientRect {
            rect: Rect::new(4, 4, 12, 12),
            c0: Color::rgba(255, 0, 0, 255),
            c1: Color::rgba(0, 0, 255, 255),
            vertical: true,
            blend: Blend::Replace,
        });

        let mut cache = FallbackCache::new(4096, 2);
        let (reference, first, first_stats) =
            render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, first.pixels);
        assert_eq!(first_stats.cache_misses, 1);
        assert_eq!(first_stats.cache_stores, 1);
        assert_eq!(first_stats.cache_hits, 0);
        assert!(first_stats.cache_bytes_used > 0);

        let (reference, second, second_stats) =
            render_reference_and_planned_with_cache(&list, &target, 0, &mut cache);
        assert_eq!(reference.pixels, second.pixels);
        assert_eq!(second_stats.cache_hits, 1);
        assert_eq!(second_stats.cache_misses, 0);
        assert_eq!(second_stats.fallback_downgrades, 0);
    }

    #[test]
    fn planned_path_fallback_cache_hit() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.fill_path(
            vec![
                Point { x: 4, y: 4 },
                Point { x: 12, y: 4 },
                Point { x: 8, y: 12 },
            ],
            Color::rgba(255, 0, 255, 160),
            Blend::SrcOver,
        );

        let mut cache = FallbackCache::new(1024, 2);
        let (reference, first, first_stats) =
            render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, first.pixels);
        assert_eq!(first_stats.cache_misses, 1);
        assert_eq!(first_stats.cache_stores, 1);
        assert_eq!(first_stats.executed_path_fallbacks, 1);

        let (reference, second, second_stats) =
            render_reference_and_planned_with_cache(&list, &target, 0, &mut cache);
        assert_eq!(reference.pixels, second.pixels);
        assert_eq!(second_stats.cache_hits, 1);
        assert_eq!(second_stats.scratch_downgrades, 0);
    }

    #[test]
    fn planned_affine_fallback_uses_cache_with_resource_identity() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut src = quad_source();
        let mut registry = ResourceRegistry::new(1);
        registry
            .register_surface(&mut src, ResourceKind::Image, 0)
            .unwrap();

        let mut list = DisplayList::default();
        list.blit_affine(
            src.clone(),
            Rect::new(0, 0, 4, 4),
            Rect::new(4, 4, 4, 4),
            affine_identity_to(4, 4),
            Filter::Nearest,
            Blend::SrcOver,
            AlphaMode::Straight,
        );

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        assert_eq!(
            plan.fallback_surfaces[0].cache_hint,
            FallbackCacheHint::ExternalResourceDependent
        );
        assert!(plan.fallback_surfaces[0].cache_key_stable);
        assert_eq!(plan.stats.cacheable_fallback_count, 1);
        assert_eq!(plan.stats.resource_dependent_fallback_count, 1);

        let mut cache = FallbackCache::new(2048, 2);
        let (reference, first, first_stats) =
            render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, first.pixels);
        assert_eq!(first_stats.cache_misses, 1);
        assert_eq!(first_stats.cache_stores, 1);
        assert_eq!(first_stats.cache_hits, 0);

        let (reference, second, second_stats) =
            render_reference_and_planned_with_cache(&list, &target, 0, &mut cache);
        assert_eq!(reference.pixels, second.pixels);
        assert_eq!(second_stats.cache_hits, 1);
        assert_eq!(second_stats.cache_misses, 0);
        assert_eq!(second_stats.cache_stores, 0);

        registry.bump(src.resource_id).unwrap();
        let slot = src.resource_slot.unwrap();
        registry.attach_surface(&mut src, slot).unwrap();
        let mut updated_list = DisplayList::default();
        updated_list.blit_affine(
            src,
            Rect::new(0, 0, 4, 4),
            Rect::new(4, 4, 4, 4),
            affine_identity_to(4, 4),
            Filter::Nearest,
            Blend::SrcOver,
            AlphaMode::Straight,
        );

        let (reference, third, third_stats) =
            render_reference_and_planned_with_cache(&updated_list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, third.pixels);
        assert_eq!(third_stats.cache_hits, 0);
        assert_eq!(third_stats.cache_misses, 1);
        assert_eq!(third_stats.cache_stores, 1);
    }

    #[test]
    fn planned_mask_fallback_does_not_use_cache() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut mask = Surface::new(4, 4, Format::A8);
        for (index, byte) in mask.pixels.iter_mut().enumerate() {
            *byte = (index * 16) as u8;
        }

        let mut list = DisplayList::default();
        list.commands.push(Command::MaskBlend {
            mask,
            mask_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(4, 4, 4, 4),
            color: Color::rgba(255, 255, 0, 255),
            blend: Blend::SrcOver,
        });

        let mut cache = FallbackCache::new(1024, 2);
        let (reference, planned, stats) =
            render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.cache_hits, 0);
        assert_eq!(stats.cache_misses, 0);
        assert_eq!(stats.cache_stores, 0);
    }

    #[test]
    fn planned_mask_fallback_uses_cache_with_resource_identity() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut mask = Surface::new(4, 4, Format::A8);
        let mut registry = ResourceRegistry::new(1);
        for (index, byte) in mask.pixels.iter_mut().enumerate() {
            *byte = (index * 16) as u8;
        }
        registry
            .register_surface(&mut mask, ResourceKind::Mask, 0)
            .unwrap();

        let mut list = DisplayList::default();
        list.commands.push(Command::MaskBlend {
            mask: mask.clone(),
            mask_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(4, 4, 4, 4),
            color: Color::rgba(255, 255, 0, 255),
            blend: Blend::SrcOver,
        });

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        assert_eq!(
            plan.fallback_surfaces[0].cache_hint,
            FallbackCacheHint::ExternalResourceDependent
        );
        assert!(plan.fallback_surfaces[0].cache_key_stable);
        assert_eq!(plan.stats.cacheable_fallback_count, 1);
        assert_eq!(plan.stats.resource_dependent_fallback_count, 1);

        let mut cache = FallbackCache::new(2048, 2);
        let (reference, first, first_stats) =
            render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, first.pixels);
        assert_eq!(first_stats.cache_misses, 1);
        assert_eq!(first_stats.cache_stores, 1);
        assert_eq!(first_stats.cache_hits, 0);

        let (reference, second, second_stats) =
            render_reference_and_planned_with_cache(&list, &target, 0, &mut cache);
        assert_eq!(reference.pixels, second.pixels);
        assert_eq!(second_stats.cache_hits, 1);
        assert_eq!(second_stats.cache_misses, 0);
        assert_eq!(second_stats.cache_stores, 0);

        registry.bump(mask.resource_id).unwrap();
        let slot = mask.resource_slot.unwrap();
        registry.attach_surface(&mut mask, slot).unwrap();
        let mut updated_list = DisplayList::default();
        updated_list.commands.push(Command::MaskBlend {
            mask: mask.clone(),
            mask_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(4, 4, 4, 4),
            color: Color::rgba(255, 255, 0, 255),
            blend: Blend::SrcOver,
        });

        let (reference, third, third_stats) =
            render_reference_and_planned_with_cache(&updated_list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, third.pixels);
        assert_eq!(third_stats.cache_hits, 0);
        assert_eq!(third_stats.cache_misses, 1);
        assert_eq!(third_stats.cache_stores, 1);

        cache.invalidate_resource(mask.resource_id);
        let (reference, fourth, fourth_stats) =
            render_reference_and_planned_with_cache(&updated_list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, fourth.pixels);
        assert_eq!(fourth_stats.cache_hits, 0);
        assert_eq!(fourth_stats.cache_misses, 1);
        assert_eq!(fourth_stats.cache_stores, 1);
    }

    #[test]
    fn planned_cache_store_failure_keeps_pixels_correct() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::GradientRect {
            rect: Rect::new(4, 4, 12, 12),
            c0: Color::rgba(255, 0, 0, 255),
            c1: Color::rgba(0, 0, 255, 255),
            vertical: true,
            blend: Blend::Replace,
        });

        let mut cache = FallbackCache::new(8, 1);
        let (reference, planned, stats) =
            render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.cache_misses, 1);
        assert_eq!(stats.cache_stores, 0);
        assert_eq!(stats.cache_store_failures, 1);
    }

    #[test]
    fn cache_policy_budget_reject_keeps_pixels_correct() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::GradientRect {
            rect: Rect::new(4, 4, 12, 12),
            c0: Color::rgba(255, 0, 0, 255),
            c1: Color::rgba(0, 0, 255, 255),
            vertical: true,
            blend: Blend::Replace,
        });

        let mut cache = FallbackCache::new(4096, 2);
        cache.set_policy(CachePolicy {
            cache_class: CacheClass::FallbackSurface,
            default_priority: CachePriority::Normal,
            byte_budget: 8,
            entry_budget: 2,
            allow_evict: true,
            allow_store: true,
        });
        let (reference, planned, stats) =
            render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.cache_misses, 1);
        assert_eq!(stats.cache_stores, 0);
        assert_eq!(stats.cache_store_failures, 1);
        assert_eq!(stats.cache_policy_budget_failures, 1);
    }

    #[test]
    fn cache_policy_class_mismatch_keeps_default_behavior() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::GradientRect {
            rect: Rect::new(4, 4, 12, 12),
            c0: Color::rgba(255, 0, 0, 255),
            c1: Color::rgba(0, 0, 255, 255),
            vertical: true,
            blend: Blend::Replace,
        });

        let mut cache = FallbackCache::new(4096, 2);
        cache.set_policy(CachePolicy {
            cache_class: CacheClass::Mask,
            default_priority: CachePriority::Normal,
            byte_budget: 8,
            entry_budget: 1,
            allow_evict: false,
            allow_store: true,
        });
        let (reference, planned, stats) =
            render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.cache_misses, 1);
        assert_eq!(stats.cache_stores, 1);
        assert_eq!(stats.cache_store_failures, 0);
    }

    #[test]
    fn cache_policy_lru_eviction_and_pinned_protection() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let mut list_a = DisplayList::default();
        let mut list_b = DisplayList::default();
        list_a.commands.push(Command::GradientRect {
            rect: Rect::new(4, 4, 12, 12),
            c0: Color::rgba(255, 0, 0, 255),
            c1: Color::rgba(0, 0, 255, 255),
            vertical: true,
            blend: Blend::Replace,
        });
        list_b.commands.push(Command::GradientRect {
            rect: Rect::new(4, 4, 12, 12),
            c0: Color::rgba(0, 255, 0, 255),
            c1: Color::rgba(0, 0, 255, 255),
            vertical: true,
            blend: Blend::Replace,
        });

        let mut cache = FallbackCache::new(4096, 1);
        cache.set_policy(CachePolicy {
            cache_class: CacheClass::FallbackSurface,
            default_priority: CachePriority::Normal,
            byte_budget: 4096,
            entry_budget: 1,
            allow_evict: true,
            allow_store: true,
        });
        let (_, _, first_stats) =
            render_reference_and_planned_with_cache(&list_a, &target, 4096, &mut cache);
        assert_eq!(first_stats.cache_stores, 1);
        let (reference, planned, second_stats) =
            render_reference_and_planned_with_cache(&list_b, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(second_stats.cache_stores, 1);
        assert_eq!(second_stats.cache_evictions, 1);

        cache.clear();
        cache.set_policy(CachePolicy {
            cache_class: CacheClass::FallbackSurface,
            default_priority: CachePriority::Pinned,
            byte_budget: 4096,
            entry_budget: 1,
            allow_evict: true,
            allow_store: true,
        });
        let (_, _, pinned_stats) =
            render_reference_and_planned_with_cache(&list_a, &target, 4096, &mut cache);
        assert_eq!(pinned_stats.cache_stores, 1);

        cache.set_policy(CachePolicy {
            cache_class: CacheClass::FallbackSurface,
            default_priority: CachePriority::Normal,
            byte_budget: 4096,
            entry_budget: 1,
            allow_evict: true,
            allow_store: true,
        });
        let (reference, planned, protected_stats) =
            render_reference_and_planned_with_cache(&list_b, &target, 4096, &mut cache);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(protected_stats.cache_stores, 0);
        assert_eq!(protected_stats.cache_store_failures, 1);
        assert_eq!(protected_stats.cache_policy_pinned_skips, 1);
    }

    #[test]
    fn planned_layer_requires_workspace() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.begin_layer(Rect::new(4, 4, 8, 8), 128, Blend::SrcOver)
            .unwrap();
        list.fill_rect(
            Rect::new(4, 4, 8, 8),
            Color::rgba(0, 255, 0, 255),
            Blend::Replace,
        );
        list.end_layer().unwrap();
        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        assert_eq!(plan.stats.layer_pass_count, 1);
        assert_eq!(plan.stats.layer_fallback_count, 1);

        let mut planned = target.clone();
        let err = SoftBackend
            .render_planned(&list, &mut planned, &plan, 0)
            .unwrap_err();
        assert_eq!(err.message, "layer workspace required");
        assert_eq!(err.stats.layer_passes, 1);
        assert_eq!(err.stats.layer_fallback_passes, 1);
    }

    #[test]
    fn planned_layer_matches_soft_workspace() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::Clear {
            color: Color::rgba(20, 30, 40, 255),
        });
        list.begin_layer(Rect::new(4, 4, 8, 8), 192, Blend::SrcOver)
            .unwrap();
        list.fill_rect(
            Rect::new(4, 4, 8, 8),
            Color::rgba(0, 200, 0, 255),
            Blend::Replace,
        );
        list.begin_layer(Rect::new(6, 6, 4, 4), 128, Blend::Add)
            .unwrap();
        list.fill_rect(
            Rect::new(6, 6, 4, 4),
            Color::rgba(100, 0, 0, 255),
            Blend::Replace,
        );
        list.end_layer().unwrap();
        list.end_layer().unwrap();

        let (reference, planned, stats) =
            render_reference_and_planned_with_layer_workspace(&list, &target, 0);
        assert_eq!(reference.pixels, planned.pixels);
        assert_eq!(stats.layer_passes, 2);
        assert_eq!(stats.layer_fallback_passes, 2);
    }

    #[test]
    fn planned_state_prefixed_layer_matches_soft_workspace() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::Clear {
            color: Color::rgba(0, 0, 0, 255),
        });
        list.fill_rect(
            Rect::new(0, 0, 32, 32),
            Color::rgba(30, 30, 40, 255),
            Blend::Replace,
        );
        list.push_state().unwrap();
        list.clip_rect(Rect::new(8, 6, 8, 8));
        list.set_transform(Transform2d {
            m00: 65_536,
            m01: 0,
            m02: 4 * 65_536,
            m10: 0,
            m11: 65_536,
            m12: 2 * 65_536,
        });
        list.begin_layer(Rect::new(4, 4, 8, 8), 255, Blend::Replace)
            .unwrap();
        list.fill_rect(
            Rect::new(4, 4, 8, 8),
            Color::rgba(200, 80, 20, 255),
            Blend::Replace,
        );
        list.end_layer().unwrap();
        list.pop_state().unwrap();

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );

        let mut reference = target.clone();
        let mut planned = target.clone();
        let mut reference_workspace = LayerWorkspace::new(4096);
        let mut planned_workspace = LayerWorkspace::new(4096);
        SoftBackend
            .render_with_workspace(&list, &mut reference, &mut reference_workspace)
            .unwrap();
        SoftBackend
            .render_planned_with_workspace(&list, &mut planned, &plan, 0, &mut planned_workspace)
            .unwrap();
        assert_eq!(reference.pixels, planned.pixels);
    }

    #[test]
    fn planned_layer_workspace_shortage_fails() {
        let target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.begin_layer(Rect::new(0, 0, 16, 16), 255, Blend::Replace)
            .unwrap();
        list.fill_rect(
            Rect::new(0, 0, 16, 16),
            Color::rgba(255, 0, 0, 255),
            Blend::Replace,
        );
        list.end_layer().unwrap();
        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        let mut planned = target.clone();
        let mut tiny_workspace = LayerWorkspace::new(8);
        let err = SoftBackend
            .render_planned_with_workspace(&list, &mut planned, &plan, 0, &mut tiny_workspace)
            .unwrap_err();
        assert_eq!(err.message, "layer workspace too small");
    }

    #[test]
    fn planned_unsupported_pass_fails() {
        let target = Surface::new(8, 8, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.fill_rect(
            Rect::new(0, 0, 4, 4),
            Color::rgba(255, 0, 0, 255),
            Blend::Replace,
        );
        let mut plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            Default::default(),
            planned_limits(),
        );
        plan.passes[0].kind = RenderPassKind::Unsupported;
        let mut planned = target.clone();
        let err = SoftBackend
            .render_planned(&list, &mut planned, &plan, 0)
            .unwrap_err();
        assert_eq!(err.message, "unsupported render pass");
        assert_eq!(err.stats.unsupported_passes, 1);
    }
}

#[cfg(test)]
mod generated_vector_tests {
    use super::*;
    use fgfx_core::*;

    include!(concat!(env!("OUT_DIR"), "/fgfx_vector_tests.rs"));
}
