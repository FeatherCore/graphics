//! FGFX source note / FGFX 源码说明:
//! Rust software oracle renderer and generated-vector test surface.
//! Rust 软件 oracle 渲染器及生成 vector 测试入口。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::*;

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
    Box<dyn FnMut(&mut FrameGraphPass<'a>) -> FgfxResult<()> + 'a>;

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
pub struct FrameGraphDependency {
    pub producer_pass_index: u32,
    pub consumer_pass_index: u32,
    pub access_index: u32,
    pub command_kind: u32,
    pub resource_id: u64,
    pub generation: u64,
    pub anonymous: bool,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrameGraphDependencyPlan {
    pub dependencies: Vec<FrameGraphDependency>,
    pub dependency_capacity: usize,
    pub schedule: Vec<u32>,
    pub schedule_capacity: usize,
    pub dependency_overflow: bool,
    pub schedule_overflow: bool,
}

impl FrameGraphDependencyPlan {
    pub fn new(dependency_capacity: usize, schedule_capacity: usize) -> Self {
        Self {
            dependencies: Vec::with_capacity(dependency_capacity),
            dependency_capacity,
            schedule: Vec::with_capacity(schedule_capacity),
            schedule_capacity,
            dependency_overflow: false,
            schedule_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.dependencies.clear();
        self.schedule.clear();
        self.dependency_overflow = false;
        self.schedule_overflow = false;
    }

    fn push_dependency(
        &mut self,
        access: &FrameGraphResourceAccess,
        access_index: usize,
    ) -> FgfxResult<()> {
        if self.dependencies.len() == self.dependency_capacity {
            self.dependency_overflow = true;
            return Err(FgfxError::overflow(
                "frame graph dependency storage overflow",
            ));
        }

        let Some(producer_pass_index) = access.target_pass_index else {
            return Err(FgfxError::invalid(
                "missing frame graph dependency producer",
            ));
        };
        self.dependencies.push(FrameGraphDependency {
            producer_pass_index,
            consumer_pass_index: access.pass_index,
            access_index: access_index as u32,
            command_kind: access.command_kind,
            resource_id: access.resource_id,
            generation: access.generation,
            anonymous: access.anonymous,
        });
        Ok(())
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrameGraphScheduleStep {
    pub pass_index: u32,
    pub dependency_count: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FrameGraphSchedulePlan {
    pub steps: Vec<FrameGraphScheduleStep>,
    pub step_capacity: usize,
    pub scratch_capacity: usize,
    pub dependency_overflow: bool,
    pub schedule_overflow: bool,
    pub scratch_overflow: bool,
    pub cycle_detected: bool,
}

impl FrameGraphSchedulePlan {
    pub fn new(step_capacity: usize, scratch_capacity: usize) -> Self {
        Self {
            steps: Vec::with_capacity(step_capacity),
            step_capacity,
            scratch_capacity,
            dependency_overflow: false,
            schedule_overflow: false,
            scratch_overflow: false,
            cycle_detected: false,
        }
    }

    pub fn clear(&mut self) {
        self.steps.clear();
        self.dependency_overflow = false;
        self.schedule_overflow = false;
        self.scratch_overflow = false;
        self.cycle_detected = false;
    }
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
    ) -> FgfxResult<()> {
        if self.transitions.len() == self.transition_capacity {
            self.transition_overflow = true;
            return Err(FgfxError::overflow(
                "frame graph transition storage overflow",
            ));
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

pub(super) fn add_pass_plan_stats(stats: &mut FrameGraphPlanStats, plan: &FramePlan) {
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

pub(super) fn add_hazard_stats(dst: &mut FrameGraphStats, src: &FrameGraphStats) {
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

pub(super) fn add_plan_hazard_stats(dst: &mut FrameGraphPlanStats, src: &FrameGraphStats) {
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

pub(super) fn add_plan_graph_barrier_stats(
    dst: &mut FrameGraphPlanStats,
    graph_barriers: &FrameGraphBarrierPlan,
) {
    dst.graph_barrier_count += graph_barriers.barriers.ops.len() as u32;
    dst.resource_transition_count += graph_barriers.transitions.len() as u32;
    dst.graph_barrier_overflow |=
        graph_barriers.transition_overflow || graph_barriers.barriers.overflow;
}

pub(super) fn add_graph_barrier_stats(
    dst: &mut FrameGraphStats,
    graph_barriers: &FrameGraphBarrierPlan,
) {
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
) -> FgfxResult<T> {
    let _ = report.hazards.len();
    let _ = stats.hazard_count;
    Err(FgfxError::unsupported(err))
}

impl<'a> FrameGraph<'a> {
    pub fn new(passes: Vec<FrameGraphPass<'a>>) -> Self {
        Self {
            passes,
            stats: FrameGraphStats::default(),
        }
    }

    pub fn validate(&self) -> FgfxResult<()> {
        if self.passes.is_empty() {
            return Err(FgfxError::invalid("frame graph has no passes"));
        }

        for index in 0..self.passes.len() {
            self.validate_pass(index)?;
        }
        Ok(())
    }

    pub(super) fn validate_pass(&self, index: usize) -> FgfxResult<()> {
        let pass = self
            .passes
            .get(index)
            .ok_or_else(|| FgfxError::invalid("frame graph pass out of range"))?;
        let target = pass.target.surface_ref();
        if !target.is_valid() {
            return Err(FgfxError::invalid("invalid frame graph target"));
        }
        if pass.list.commands.is_empty() {
            return Err(FgfxError::invalid("empty frame graph pass"));
        }
        if display_list_has_layer(&pass.list) && pass.layer_workspace.is_none() {
            return Err(FgfxError::no_mem(
                "frame graph pass requires layer workspace",
            ));
        }
        self.analyze_hazards_range(index, 1).map(|_| ())
    }

    pub(super) fn analyze_hazards_range(
        &self,
        first_pass: usize,
        pass_count: usize,
    ) -> FgfxResult<(FrameGraphHazardReport, FrameGraphStats)> {
        let end = first_pass
            .checked_add(pass_count)
            .ok_or_else(|| FgfxError::overflow("frame graph pass range overflow"))?;
        if first_pass > self.passes.len() || end > self.passes.len() {
            return Err(FgfxError::invalid("frame graph pass out of range"));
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

    pub fn analyze_hazards_prepared(&self) -> FgfxResult<FrameGraphHazardReport> {
        if self.passes.is_empty() {
            return Err(FgfxError::invalid("frame graph has no passes"));
        }
        let (report, _) = self.analyze_hazards_range(0, self.passes.len())?;
        Ok(report)
    }

    fn build_dependencies_from_hazards(
        &self,
        hazards: &FrameGraphHazardReport,
        dependency_capacity: usize,
        schedule_capacity: usize,
    ) -> FgfxResult<FrameGraphDependencyPlan> {
        if !hazards.hazards.is_empty() {
            return Err(FgfxError::unsupported(
                "frame graph hazards must be resolved before dependency planning",
            ));
        }
        if hazards.overflow {
            return Err(FgfxError::overflow("frame graph hazard storage overflow"));
        }

        let mut plan = FrameGraphDependencyPlan::new(dependency_capacity, schedule_capacity);
        for (access_index, access) in hazards.accesses.iter().enumerate() {
            if access.kind != FrameGraphAccessKind::SourceRead {
                continue;
            }

            let Some(producer_pass_index) = access.target_pass_index else {
                continue;
            };
            if producer_pass_index as usize >= self.passes.len()
                || access.pass_index as usize >= self.passes.len()
            {
                return Err(FgfxError::invalid("frame graph dependency out of range"));
            }
            if producer_pass_index >= access.pass_index {
                return Err(FgfxError::unsupported(
                    "invalid frame graph dependency ordering",
                ));
            }

            plan.push_dependency(access, access_index)?;
        }

        if schedule_capacity < self.passes.len() {
            plan.schedule_overflow = true;
            return Err(FgfxError::overflow("frame graph schedule storage overflow"));
        }

        plan.schedule.extend(0..self.passes.len() as u32);
        Ok(plan)
    }

    pub fn build_dependencies_prepared(&self) -> FgfxResult<FrameGraphDependencyPlan> {
        let hazards = self.analyze_hazards_prepared()?;
        let dependency_capacity = hazards
            .accesses
            .iter()
            .filter(|access| {
                access.kind == FrameGraphAccessKind::SourceRead
                    && access.target_pass_index.is_some()
            })
            .count();
        self.build_dependencies_from_hazards(&hazards, dependency_capacity, self.passes.len())
    }

    pub fn build_dependencies_prepared_limited(
        &self,
        dependency_capacity: usize,
        schedule_capacity: usize,
    ) -> FgfxResult<FrameGraphDependencyPlan> {
        let hazards = self.analyze_hazards_prepared()?;
        self.build_dependencies_from_hazards(&hazards, dependency_capacity, schedule_capacity)
    }

    fn build_schedule_from_dependencies(
        &self,
        dependencies: &FrameGraphDependencyPlan,
        step_capacity: usize,
        scratch_capacity: usize,
    ) -> FgfxResult<FrameGraphSchedulePlan> {
        if self.passes.is_empty() {
            return Err(FgfxError::invalid("frame graph has no passes"));
        }
        if self.passes.len() > u32::MAX as usize {
            return Err(FgfxError::overflow("frame graph schedule pass overflow"));
        }

        let mut plan = FrameGraphSchedulePlan::new(step_capacity, scratch_capacity);
        if dependencies.dependency_overflow || dependencies.schedule_overflow {
            plan.dependency_overflow = true;
            return Err(FgfxError::overflow("frame graph dependency plan overflow"));
        }
        if step_capacity < self.passes.len() {
            plan.schedule_overflow = true;
            return Err(FgfxError::overflow("frame graph schedule storage overflow"));
        }
        if scratch_capacity < self.passes.len() {
            plan.scratch_overflow = true;
            return Err(FgfxError::overflow("frame graph schedule scratch overflow"));
        }

        let mut indegrees = vec![0u32; self.passes.len()];
        for dependency in &dependencies.dependencies {
            let producer = dependency.producer_pass_index as usize;
            let consumer = dependency.consumer_pass_index as usize;
            if producer >= self.passes.len() || consumer >= self.passes.len() {
                return Err(FgfxError::invalid("frame graph dependency out of range"));
            }
            if indegrees[consumer] == u32::MAX - 1 {
                return Err(FgfxError::overflow("frame graph dependency count overflow"));
            }
            indegrees[consumer] += 1;
        }

        while plan.steps.len() < self.passes.len() {
            let Some(pass_index) = indegrees.iter().position(|count| *count == 0) else {
                plan.cycle_detected = true;
                return Err(FgfxError::unsupported("frame graph dependency cycle"));
            };
            let dependency_count = dependencies
                .dependencies
                .iter()
                .filter(|dependency| dependency.consumer_pass_index as usize == pass_index)
                .count() as u32;
            plan.steps.push(FrameGraphScheduleStep {
                pass_index: pass_index as u32,
                dependency_count,
            });
            indegrees[pass_index] = u32::MAX;

            for dependency in &dependencies.dependencies {
                if dependency.producer_pass_index as usize == pass_index {
                    let consumer = dependency.consumer_pass_index as usize;
                    if indegrees[consumer] != u32::MAX && indegrees[consumer] > 0 {
                        indegrees[consumer] -= 1;
                    }
                }
            }
        }

        Ok(plan)
    }

    pub fn build_schedule_prepared(
        &self,
        dependencies: &FrameGraphDependencyPlan,
    ) -> FgfxResult<FrameGraphSchedulePlan> {
        self.build_schedule_from_dependencies(dependencies, self.passes.len(), self.passes.len())
    }

    pub fn build_schedule_prepared_limited(
        &self,
        dependencies: &FrameGraphDependencyPlan,
        step_capacity: usize,
        scratch_capacity: usize,
    ) -> FgfxResult<FrameGraphSchedulePlan> {
        self.build_schedule_from_dependencies(dependencies, step_capacity, scratch_capacity)
    }

    pub(super) fn build_barriers_from_hazards(
        &self,
        pass_plans: &[FrameGraphPassPlan],
        hazards: &FrameGraphHazardReport,
        transition_capacity: usize,
        barrier_capacity: usize,
    ) -> FgfxResult<FrameGraphBarrierPlan> {
        if !hazards.hazards.is_empty() || hazards.overflow {
            return Err(FgfxError::unsupported(
                "frame graph hazards must be resolved before barrier planning",
            ));
        }
        if pass_plans.len() < self.passes.len() {
            return Err(FgfxError::invalid("missing frame graph pass plan"));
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
                    let target_index = access.target_pass_index.ok_or_else(|| {
                        FgfxError::invalid("invalid frame graph target write access")
                    })? as usize;
                    let completed = pass_plans
                        .get(access.pass_index as usize)
                        .map(frame_graph_completed_access)
                        .unwrap_or_else(SurfaceState::empty);
                    if let Some(state) = states.get_mut(target_index) {
                        if completed.0 != 0 {
                            state.commit(completed);
                        }
                    } else {
                        return Err(FgfxError::invalid("frame graph target access out of range"));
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
                        return Err(FgfxError::unsupported(
                            "invalid frame graph feedback access",
                        ));
                    }
                    let target_index = target_pass_index as usize;
                    let desired = frame_graph_desired_source_access(pass_plans, access);
                    let state = states.get_mut(target_index).ok_or_else(|| {
                        FgfxError::invalid("frame graph source access out of range")
                    })?;
                    let first = plan.barriers.ops.len();
                    state.prepare(desired, &mut plan.barriers);
                    if plan.barriers.overflow {
                        return Err(FgfxError::overflow("frame graph barrier storage overflow"));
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
    ) -> FgfxResult<FrameGraphBarrierPlan> {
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
    ) -> FgfxResult<FrameGraphBarrierPlan> {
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
    ) -> FgfxResult<FrameGraphPlan> {
        if self.passes.is_empty() {
            return Err(FgfxError::invalid("frame graph has no passes"));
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

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn dependency_builder_preserves_anonymous_edges_from_hazard_report() {
        let mut producer = Surface::new(2, 2, Format::Rgba8888);
        let mut consumer = Surface::new(2, 2, Format::Rgba8888);
        let mut producer_list = DisplayList::default();
        let mut consumer_list = DisplayList::default();
        producer_list.clear(Color::rgba(1, 2, 3, 255));
        consumer_list.clear(Color::rgba(4, 5, 6, 255));
        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut producer, producer_list),
            FrameGraphPass::new(&mut consumer, consumer_list),
        ]);
        let hazards = FrameGraphHazardReport {
            accesses: vec![FrameGraphResourceAccess {
                kind: FrameGraphAccessKind::SourceRead,
                pass_index: 1,
                op_index: 0,
                command_kind: 7,
                target_pass_index: Some(0),
                resource_id: 0,
                generation: 0,
                anonymous: true,
            }],
            hazards: Vec::new(),
            overflow: false,
        };

        let plan = graph
            .build_dependencies_from_hazards(&hazards, 1, 2)
            .unwrap();
        assert_eq!(plan.dependencies.len(), 1);
        assert_eq!(plan.dependencies[0].producer_pass_index, 0);
        assert_eq!(plan.dependencies[0].consumer_pass_index, 1);
        assert_eq!(plan.dependencies[0].command_kind, 7);
        assert_eq!(plan.dependencies[0].resource_id, 0);
        assert!(plan.dependencies[0].anonymous);
        assert_eq!(plan.schedule, vec![0, 1]);
    }
}
