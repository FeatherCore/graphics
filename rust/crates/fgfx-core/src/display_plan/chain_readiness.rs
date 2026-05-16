use super::*;

pub(super) fn command_chain_fallback_bridgeable(
    plan: &FramePlan,
    chains: &CommandChainPlan,
    index: usize,
) -> bool {
    if index == 0 || index + 1 >= chains.chains.len() {
        return false;
    }
    let previous = &chains.chains[index - 1];
    let chain = &chains.chains[index];
    let next = chains.chains.get(index + 1);
    command_chain_native(Some(previous))
        && command_chain_fallback(chain)
        && command_island_bridge_reason(plan, chain, next) == CommandIslandBreakReason::None
}

pub(super) fn command_chain_break_detail(
    chain: &CommandChain,
    fallback_bridgeable: bool,
) -> CommandChainBreakDetail {
    match chain.break_reason {
        CommandChainBreakReason::None => {
            if chain.kind == CommandChainKind::Unsupported {
                CommandChainBreakDetail::UnsupportedOp
            } else if chain.fallback == FallbackKind::ReadbackRequired {
                CommandChainBreakDetail::RequiresCpuReadback
            } else {
                CommandChainBreakDetail::None
            }
        }
        CommandChainBreakReason::Unsupported => CommandChainBreakDetail::UnsupportedOp,
        CommandChainBreakReason::StateNotEncodable => CommandChainBreakDetail::StateNotEncodable,
        CommandChainBreakReason::BarrierRequired => CommandChainBreakDetail::BarrierRequired,
        CommandChainBreakReason::ChainCapacityOverflow
        | CommandChainBreakReason::SourcePlanOverflow => CommandChainBreakDetail::CommandCapacity,
        CommandChainBreakReason::OrderedSoftware => {
            CommandChainBreakDetail::SemanticOrderDependency
        }
        CommandChainBreakReason::SoftwareFallback => {
            if chain.fallback == FallbackKind::ReadbackRequired {
                CommandChainBreakDetail::RequiresCpuReadback
            } else if !fallback_bridgeable {
                CommandChainBreakDetail::FallbackWorkspaceShortage
            } else {
                CommandChainBreakDetail::None
            }
        }
        CommandChainBreakReason::OutcomeChange | CommandChainBreakReason::FallbackKindChange => {
            CommandChainBreakDetail::SemanticOrderDependency
        }
    }
}

pub(super) fn add_readiness_summary(
    plan: &mut CommandChainReadinessPlan,
    item: &CommandChainReadiness,
) {
    if item.submit_candidate {
        plan.submit_candidate_count += 1;
    }
    if item.fallback_bridgeable {
        plan.fallback_bridgeable_count += 1;
    }
    if item.needs_gpu_read_resource {
        plan.needs_gpu_read_resource_count += 1;
    }
    if item.needs_gpu_write_target {
        plan.needs_gpu_write_target_count += 1;
    }
    if item.needs_upload_handle {
        plan.needs_upload_handle_count += 1;
    }
    if item.needs_barrier {
        plan.needs_barrier_count += 1;
    }
    if item.has_readback_risk {
        plan.readback_risk_count += 1;
    }
    if item.break_detail == CommandChainBreakDetail::UnsupportedOp {
        plan.unsupported_break_count += 1;
    }
    if item.cost_pressure.command_capacity > 0 {
        plan.command_capacity_pressure_count += 1;
    }
}

pub(super) fn build_command_chain_readiness_prepared(
    plan: &FramePlan,
    list: &DisplayList,
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    readiness_capacity: usize,
) -> FgfxResult<CommandChainReadinessPlan> {
    let mut readiness = CommandChainReadinessPlan::new(readiness_capacity);
    readiness.chain_overflow = chains.chain_overflow || islands.chain_overflow;
    readiness.source_plan_overflow = chains.source_pass_overflow || islands.source_plan_overflow;

    for (chain_index, chain) in chains.chains.iter().enumerate() {
        if chain.op_count > 0
            && (chain.first_op as usize >= list.commands.len()
                || chain.op_count as usize > list.commands.len() - chain.first_op as usize)
        {
            return Err(FgfxError::invalid("prepared readiness op range is invalid"));
        }
        if chain.pass_count > 0
            && (chain.first_pass as usize >= plan.passes.len()
                || chain.pass_count as usize > plan.passes.len() - chain.first_pass as usize)
        {
            return Err(FgfxError::invalid(
                "prepared readiness pass range is invalid",
            ));
        }
        if readiness.items.len() == readiness_capacity {
            readiness.readiness_overflow = true;
            return Ok(readiness);
        }

        let resource_binds = command_chain_resource_bind_count(list, chain);
        let fallback_bridgeable = command_chain_fallback_bridgeable(plan, chains, chain_index);
        let break_detail = command_chain_break_detail(chain, fallback_bridgeable);
        let needs_barrier = chain.barrier_count > 0
            || chain.break_reason == CommandChainBreakReason::BarrierRequired;
        let has_readback_risk = chain.fallback == FallbackKind::ReadbackRequired
            || break_detail == CommandChainBreakDetail::RequiresCpuReadback;
        let needs_upload_handle = resource_binds > 0;
        let submit_candidate = chain.kind == CommandChainKind::NativeHardware
            && !needs_upload_handle
            && !needs_barrier
            && chain.break_reason != CommandChainBreakReason::ChainCapacityOverflow
            && chain.break_reason != CommandChainBreakReason::SourcePlanOverflow;
        let command_capacity = u32::from(matches!(
            chain.break_reason,
            CommandChainBreakReason::ChainCapacityOverflow
                | CommandChainBreakReason::SourcePlanOverflow
        ));
        let item = CommandChainReadiness {
            chain_index: chain_index as u32,
            graph_pass_index: chain.graph_pass_index,
            first_pass: chain.first_pass,
            pass_count: chain.pass_count,
            first_op: chain.first_op,
            op_count: chain.op_count,
            kind: chain.kind,
            break_reason: chain.break_reason,
            break_detail,
            needs_gpu_read_resource: resource_binds > 0,
            needs_gpu_write_target: chain.kind == CommandChainKind::NativeHardware,
            needs_upload_handle,
            needs_barrier,
            has_readback_risk,
            fallback_bridgeable,
            submit_candidate,
            cost_pressure: CommandChainCostPressure {
                submit: chain.estimated_submit_count,
                context_restart: chain.estimated_context_restart_count,
                resource_bind: resource_binds,
                state_change: command_chain_state_change_count(list, chain),
                barrier_cache_ownership: chain.barrier_count
                    + u32::from(chain.cost.cache_flush_bytes > 0)
                    + u32::from(chain.cost.cache_invalidate_bytes > 0),
                fallback_allocation: chain.fallback_surface_count,
                fallback_composite: chain.synthetic_composite_count,
                command_capacity,
                ..CommandChainCostPressure::default()
            },
        };
        add_readiness_summary(&mut readiness, &item);
        readiness.items.push(item);
    }

    Ok(readiness)
}
