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
            return Err(FgfxError::from_static(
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
            return Err(FgfxError::from_static("frame graph has no passes"));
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
            .ok_or_else(|| FgfxError::from_static("frame graph pass out of range"))?;
        let target = pass.target.surface_ref();
        if !target.is_valid() {
            return Err(FgfxError::from_static("invalid frame graph target"));
        }
        if pass.list.commands.is_empty() {
            return Err(FgfxError::from_static("empty frame graph pass"));
        }
        if display_list_has_layer(&pass.list) && pass.layer_workspace.is_none() {
            return Err(FgfxError::from_static(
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
            .ok_or_else(|| FgfxError::from_static("frame graph pass range overflow"))?;
        if first_pass > self.passes.len() || end > self.passes.len() {
            return Err(FgfxError::from_static("frame graph pass out of range"));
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
            return Err(FgfxError::from_static("frame graph has no passes"));
        }
        let (report, _) = self.analyze_hazards_range(0, self.passes.len())?;
        Ok(report)
    }

    pub(super) fn build_barriers_from_hazards(
        &self,
        pass_plans: &[FrameGraphPassPlan],
        hazards: &FrameGraphHazardReport,
        transition_capacity: usize,
        barrier_capacity: usize,
    ) -> FgfxResult<FrameGraphBarrierPlan> {
        if !hazards.hazards.is_empty() || hazards.overflow {
            return Err(FgfxError::from_static(
                "frame graph hazards must be resolved before barrier planning",
            ));
        }
        if pass_plans.len() < self.passes.len() {
            return Err(FgfxError::from_static("missing frame graph pass plan"));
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
                        FgfxError::from_static("invalid frame graph target write access")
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
                        return Err(FgfxError::from_static(
                            "frame graph target access out of range",
                        ));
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
                        return Err(FgfxError::from_static(
                            "invalid frame graph feedback access",
                        ));
                    }
                    let target_index = target_pass_index as usize;
                    let desired = frame_graph_desired_source_access(pass_plans, access);
                    let state = states.get_mut(target_index).ok_or_else(|| {
                        FgfxError::from_static("frame graph source access out of range")
                    })?;
                    let first = plan.barriers.ops.len();
                    state.prepare(desired, &mut plan.barriers);
                    if plan.barriers.overflow {
                        return Err(FgfxError::from_static(
                            "frame graph barrier storage overflow",
                        ));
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
            return Err(FgfxError::from_static("frame graph has no passes"));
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
