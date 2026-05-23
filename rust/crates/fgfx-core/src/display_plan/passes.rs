use super::*;

pub(super) fn build_render_passes(
    list: &DisplayList,
    target: &Surface,
    caps: &Caps,
    backend_kind: PlannedBackend,
    capacity: usize,
    dirty: &Region,
    planned_surface: &mut Surface,
    barriers: &mut BarrierPlan,
) -> (Vec<RenderPass>, bool) {
    let mut passes = if capacity == usize::MAX {
        Vec::new()
    } else {
        Vec::with_capacity(capacity)
    };
    let mut pass_overflow = false;
    let mut current_access = SurfaceState::empty();
    let mut state = PlannerState::new(target);
    let mut state_stack = Vec::new();

    barriers.clear();
    for (index, command) in list.commands.iter().enumerate() {
        if command_is_state(command) {
            if current_access.0 != 0 {
                planned_surface.commit(current_access);
                current_access = SurfaceState::empty();
            }
            if state.apply(command, target, &mut state_stack).is_err() {
                pass_overflow = true;
                break;
            }
            continue;
        }

        let outcome = outcome_for_command(command, caps, backend_kind, &state, target);
        let kind = pass_kind_from_outcome(outcome);
        let desired_access = access_for_pass_kind(kind);
        let barrier_first;

        if current_access != desired_access {
            if current_access.0 != 0 {
                planned_surface.commit(current_access);
            }

            barrier_first = barriers.ops.len() as u32;
            planned_surface.prepare(desired_access, barriers);
            current_access = desired_access;
        } else {
            barrier_first = barriers.ops.len() as u32;
        }

        let bounds = command_dirty_bounds_state(command, target, &state);
        let fallback = fallback_from_outcome(Some(command), caps, outcome, bounds, &state, target);
        let pass = RenderPass {
            kind,
            outcome,
            first_op: index as u32,
            op_count: 1,
            bounds,
            cost: estimate_pass_cost(
                outcome,
                1,
                bounds,
                target,
                barriers.ops.len() as u32 - barrier_first,
                fallback,
            ),
            barrier_first,
            barrier_count: barriers.ops.len() as u32 - barrier_first,
            fallback,
        };

        if !pass_overflow && push_render_pass(&mut passes, capacity, pass, target) {
            pass_overflow = true;
        }
    }

    if current_access.0 != 0 {
        planned_surface.commit(current_access);
    }

    if pass_overflow {
        if capacity == 0 {
            passes.clear();
        } else {
            passes.clear();
            passes.push(build_conservative_pass(
                list,
                target,
                dirty,
                barriers.ops.len() as u32,
                backend_kind,
            ));
        }
    }

    (passes, pass_overflow)
}

pub(super) fn command_chain_kind_from_outcome(outcome: PlanOutcome) -> CommandChainKind {
    match outcome {
        PlanOutcome::NativeHardware
        | PlanOutcome::DecomposedHardware
        | PlanOutcome::ConvertThenHardware => CommandChainKind::NativeHardware,
        PlanOutcome::SoftwareFallback => CommandChainKind::SoftwareFallback,
        PlanOutcome::SoftwareOp => CommandChainKind::SoftwareOp,
        PlanOutcome::Unsupported => CommandChainKind::Unsupported,
    }
}

pub(super) fn state_command_encodable(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::PushState | Command::PopState | Command::ResetTransform => true,
        Command::ClipRect { .. } => caps.clip,
        Command::SetTransform { transform } | Command::ConcatTransform { transform } => {
            *transform == Transform2d::identity()
                || caps.transform_2d
                || caps.fill_rect_transform
                || caps.stroke_rect_transform
                || caps.line_transform
                || caps.blit_transform
                || caps.mask_transform
                || caps.gradient_transform
        }
        Command::SetOpacity { opacity } => *opacity == 255 || caps.opacity || caps.texture_opacity,
        Command::BeginLayer { .. } | Command::EndLayer => caps.layer,
        _ => false,
    }
}

pub(super) fn command_gap_encodable(list: &DisplayList, caps: &Caps, begin: u32, end: u32) -> bool {
    if begin >= end {
        return true;
    }
    let Some(commands) = list.commands.get(begin as usize..end as usize) else {
        return false;
    };
    commands
        .iter()
        .all(|command| command_is_state(command) && state_command_encodable(command, caps))
}

pub(super) fn fallback_surface_count_for_pass(plan: &FramePlan, pass_index: u32) -> u32 {
    plan.fallback_surfaces
        .iter()
        .filter(|surface| surface.producer_pass_index == pass_index)
        .count() as u32
}

pub(super) fn composite_count_for_pass(plan: &FramePlan, pass: &RenderPass) -> u32 {
    let first_op = pass.first_op;
    let end_op = pass.first_op + pass.op_count;
    plan.synthetic_composites
        .iter()
        .filter(|composite| {
            composite.insert_after_op >= first_op && composite.insert_after_op < end_op
        })
        .count() as u32
}

pub(super) fn chain_break_reason(
    chain: &CommandChain,
    pass: &RenderPass,
    gap_encodable: bool,
) -> CommandChainBreakReason {
    if !gap_encodable {
        return CommandChainBreakReason::StateNotEncodable;
    }
    if pass.outcome == PlanOutcome::Unsupported || pass.kind == RenderPassKind::Unsupported {
        return CommandChainBreakReason::Unsupported;
    }
    if pass.outcome == PlanOutcome::SoftwareFallback {
        return if pass.fallback == FallbackKind::OrderedDirectSoftware {
            CommandChainBreakReason::OrderedSoftware
        } else {
            CommandChainBreakReason::SoftwareFallback
        };
    }
    if pass.barrier_count > 0 {
        return CommandChainBreakReason::BarrierRequired;
    }
    if chain.kind != command_chain_kind_from_outcome(pass.outcome) {
        return CommandChainBreakReason::OutcomeChange;
    }
    if chain.fallback != pass.fallback {
        return CommandChainBreakReason::FallbackKindChange;
    }
    CommandChainBreakReason::None
}

pub(super) fn count_chain_kind(plan: &mut CommandChainPlan, kind: CommandChainKind) {
    match kind {
        CommandChainKind::NativeHardware => plan.native_hardware_count += 1,
        CommandChainKind::SoftwareFallback => plan.software_fallback_count += 1,
        CommandChainKind::SoftwareOp => plan.software_op_count += 1,
        CommandChainKind::Unsupported => plan.unsupported_count += 1,
    }
}

pub(super) fn add_pass_to_chain(
    chain_plan: &mut CommandChainPlan,
    chain_index: usize,
    plan: &FramePlan,
    pass: &RenderPass,
    pass_index: u32,
) {
    let end_op = pass.first_op + pass.op_count;
    let surface_count = fallback_surface_count_for_pass(plan, pass_index);
    let composite_count = composite_count_for_pass(plan, pass);
    let chain = &mut chain_plan.chains[chain_index];
    chain.pass_count += 1;
    if end_op > chain.first_op {
        chain.op_count = end_op - chain.first_op;
    }
    chain.barrier_count += pass.barrier_count;
    chain.fallback_surface_count += surface_count;
    chain.synthetic_composite_count += composite_count;
    chain.estimated_submit_count += pass.cost.submit_count;
    cost_add(&mut chain.cost, &pass.cost);
    chain_plan.fallback_surface_count += surface_count;
    chain_plan.synthetic_composite_count += composite_count;
    chain_plan.estimated_submit_count += pass.cost.submit_count;
}

pub(super) fn build_command_chains_prepared(
    list: &DisplayList,
    plan: &FramePlan,
    chain_capacity: usize,
) -> FgfxResult<CommandChainPlan> {
    let mut chains = CommandChainPlan::new(chain_capacity);
    chains.source_pass_overflow = plan.stats.pass_overflow;

    // Chain analysis consumes prepared passes exactly as produced by planning.
    // It can merge adjacent compatible spans, but it must not reorder commands
    // or rerun caps classification.
    //
    // chain 分析严格消费 planner 已生成的 pass。它可以合并相邻兼容片段，但不能
    // 重排 command，也不能重新做 caps 分类。
    for (pass_index, pass) in plan.passes.iter().enumerate() {
        if pass.op_count > 0
            && (pass.first_op as usize >= list.commands.len()
                || pass.op_count as usize > list.commands.len() - pass.first_op as usize)
        {
            return Err(FgfxError::invalid(
                "prepared command chain pass range is invalid",
            ));
        }

        let kind = command_chain_kind_from_outcome(pass.outcome);
        if !chains.chains.is_empty() {
            let last_index = chains.chains.len() - 1;
            let last_end = {
                let last = &chains.chains[last_index];
                last.first_op + last.op_count
            };
            let gap_encodable = command_gap_encodable(list, &plan.caps, last_end, pass.first_op);
            let reason = chain_break_reason(&chains.chains[last_index], pass, gap_encodable);
            let merge = reason == CommandChainBreakReason::None
                && chains.chains[last_index].kind == kind
                && chains.chains[last_index].fallback == pass.fallback
                && pass.barrier_count == 0
                && pass.first_op >= last_end;

            if merge {
                add_pass_to_chain(&mut chains, last_index, plan, pass, pass_index as u32);
                continue;
            }

            if chains.chains[last_index].break_reason == CommandChainBreakReason::None {
                chains.chains[last_index].break_reason = reason;
            }
        }

        if chains.chains.len() == chain_capacity {
            chains.chain_overflow = true;
            if let Some(last) = chains.chains.last_mut() {
                last.break_reason = CommandChainBreakReason::ChainCapacityOverflow;
            }
            return Ok(chains);
        }

        let estimated_context_restart_count = u32::from(!chains.chains.is_empty());
        chains.estimated_context_restart_count += estimated_context_restart_count;
        chains.chains.push(CommandChain {
            graph_pass_index: 0,
            first_pass: pass_index as u32,
            pass_count: 0,
            first_op: pass.first_op,
            op_count: 0,
            kind,
            break_reason: CommandChainBreakReason::None,
            fallback: pass.fallback,
            barrier_count: 0,
            fallback_surface_count: 0,
            synthetic_composite_count: 0,
            estimated_submit_count: 0,
            estimated_context_restart_count,
            cost: CostEstimate::default(),
        });
        let new_index = chains.chains.len() - 1;
        add_pass_to_chain(&mut chains, new_index, plan, pass, pass_index as u32);
        count_chain_kind(&mut chains, kind);
    }

    if chains.source_pass_overflow {
        if let Some(last) = chains.chains.last_mut() {
            if last.break_reason == CommandChainBreakReason::None {
                last.break_reason = CommandChainBreakReason::SourcePlanOverflow;
            }
        }
    }

    Ok(chains)
}
