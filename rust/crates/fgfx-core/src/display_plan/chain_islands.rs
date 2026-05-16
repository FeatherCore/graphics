use super::*;

pub(super) fn command_chain_native(chain: Option<&CommandChain>) -> bool {
    matches!(
        chain.map(|chain| chain.kind),
        Some(CommandChainKind::NativeHardware)
    )
}

pub(super) fn command_chain_fallback(chain: &CommandChain) -> bool {
    chain.kind == CommandChainKind::SoftwareFallback
}

pub(super) fn composite_bridges_surface(
    plan: &FramePlan,
    surface: &FallbackSurface,
    next_native: &CommandChain,
) -> bool {
    let next_first = next_native.first_pass;
    let next_end = next_native.first_pass + next_native.pass_count;
    if surface.composite_pass_index < next_first || surface.composite_pass_index >= next_end {
        return false;
    }
    plan.synthetic_composites.iter().any(|composite| {
        composite.source_surface_id == surface.id
            && composite.eligible_backend == PlannedBackend::Native
    })
}

pub(super) fn command_island_bridge_reason(
    plan: &FramePlan,
    fallback: &CommandChain,
    next_native: Option<&CommandChain>,
) -> CommandIslandBreakReason {
    if plan.stats.fallback_surface_overflow || plan.stats.synthetic_composite_overflow {
        return CommandIslandBreakReason::FallbackOverflow;
    }
    if fallback.fallback == FallbackKind::OrderedDirectSoftware {
        return CommandIslandBreakReason::OrderedSoftware;
    }
    if fallback.fallback == FallbackKind::ReadbackRequired {
        return CommandIslandBreakReason::ReadbackRequired;
    }
    let Some(next_native) = next_native else {
        return CommandIslandBreakReason::MissingBridge;
    };
    if fallback.fallback != FallbackKind::IndependentPrerender
        || next_native.kind != CommandChainKind::NativeHardware
    {
        return CommandIslandBreakReason::MissingBridge;
    }

    let pass_end = fallback.first_pass + fallback.pass_count;
    for pass_index in fallback.first_pass..pass_end {
        let mut found_surface = false;
        for surface in plan
            .fallback_surfaces
            .iter()
            .filter(|surface| surface.producer_pass_index == pass_index)
        {
            found_surface = true;
            if !composite_bridges_surface(plan, surface, next_native) {
                return CommandIslandBreakReason::MissingBridge;
            }
        }
        if !found_surface {
            return CommandIslandBreakReason::MissingBridge;
        }
    }

    CommandIslandBreakReason::None
}

pub(super) fn command_island_native_boundary_reason(
    previous: &CommandChain,
    next: &CommandChain,
) -> CommandIslandBreakReason {
    match previous.break_reason {
        CommandChainBreakReason::ChainCapacityOverflow => CommandIslandBreakReason::ChainOverflow,
        CommandChainBreakReason::SourcePlanOverflow => CommandIslandBreakReason::SourcePlanOverflow,
        CommandChainBreakReason::BarrierRequired if next.barrier_count > 0 => {
            CommandIslandBreakReason::BarrierRequired
        }
        CommandChainBreakReason::BarrierRequired => CommandIslandBreakReason::BarrierRequired,
        CommandChainBreakReason::Unsupported => CommandIslandBreakReason::Unsupported,
        CommandChainBreakReason::OrderedSoftware => CommandIslandBreakReason::OrderedSoftware,
        CommandChainBreakReason::SoftwareFallback | CommandChainBreakReason::StateNotEncodable => {
            CommandIslandBreakReason::MissingBridge
        }
        _ if next.barrier_count > 0 => CommandIslandBreakReason::BarrierRequired,
        _ => CommandIslandBreakReason::None,
    }
}

pub(super) fn add_chain_to_island(
    island: &mut CommandIsland,
    chain: &CommandChain,
    bridged_fallback: bool,
) {
    let pass_end = chain.first_pass + chain.pass_count;
    let op_end = chain.first_op + chain.op_count;
    island.chain_count += 1;
    if pass_end > island.first_pass {
        island.pass_count = pass_end - island.first_pass;
    }
    if op_end > island.first_op {
        island.op_count = op_end - island.first_op;
    }
    if chain.kind == CommandChainKind::NativeHardware {
        island.native_chain_count += 1;
    }
    if bridged_fallback {
        island.bridged_fallback_count += chain.pass_count;
    }
    island.fallback_surface_count += chain.fallback_surface_count;
    island.synthetic_composite_count += chain.synthetic_composite_count;
    island.barrier_count += chain.barrier_count;
    cost_add(&mut island.cost, &chain.cost);
}

pub(super) fn add_island_summary(plan: &mut CommandIslandPlan, island: &CommandIsland) {
    plan.native_island_count += 1;
    if island.bridged_fallback_count > 0 {
        plan.bridged_island_count += 1;
    }
    plan.bridged_fallback_count += island.bridged_fallback_count;
    plan.fallback_surface_count += island.fallback_surface_count;
    plan.synthetic_composite_count += island.synthetic_composite_count;
    plan.barrier_count += island.barrier_count;
    plan.estimated_submit_count += island.estimated_submit_count;
    plan.estimated_context_restart_count += island.estimated_context_restart_count;
}

pub(super) fn build_command_islands_prepared(
    plan: &FramePlan,
    chains: &CommandChainPlan,
    island_capacity: usize,
) -> FgfxResult<CommandIslandPlan> {
    let mut islands = CommandIslandPlan::new(island_capacity);
    islands.chain_overflow = chains.chain_overflow;
    islands.source_plan_overflow = chains.source_pass_overflow;
    islands.fallback_surface_overflow = plan.stats.fallback_surface_overflow;
    islands.synthetic_composite_overflow = plan.stats.synthetic_composite_overflow;

    let mut index = 0;
    while index < chains.chains.len() {
        let chain = &chains.chains[index];
        if !command_chain_native(Some(chain)) {
            index += 1;
            continue;
        }

        if islands.islands.len() == island_capacity {
            islands.island_overflow = true;
            if let Some(last) = islands.islands.last_mut() {
                last.break_reason = CommandIslandBreakReason::IslandCapacityOverflow;
            }
            return Ok(islands);
        }

        let estimated_context_restart_count = u32::from(!islands.islands.is_empty());
        let mut island = CommandIsland {
            graph_pass_index: chain.graph_pass_index,
            first_chain: index as u32,
            chain_count: 0,
            first_pass: chain.first_pass,
            pass_count: 0,
            first_op: chain.first_op,
            op_count: 0,
            native_chain_count: 0,
            bridged_fallback_count: 0,
            fallback_surface_count: 0,
            synthetic_composite_count: 0,
            barrier_count: 0,
            estimated_submit_count: 1,
            estimated_context_restart_count,
            cost: CostEstimate::default(),
            break_reason: CommandIslandBreakReason::None,
        };
        add_chain_to_island(&mut island, chain, false);

        let mut next_index = index + 1;
        while next_index < chains.chains.len() {
            let next = &chains.chains[next_index];
            if command_chain_native(Some(next)) {
                let reason =
                    command_island_native_boundary_reason(&chains.chains[next_index - 1], next);
                if reason != CommandIslandBreakReason::None {
                    island.break_reason = reason;
                    break;
                }
                add_chain_to_island(&mut island, next, false);
                next_index += 1;
                continue;
            }

            if command_chain_fallback(next) {
                let after = chains.chains.get(next_index + 1);
                let reason = command_island_bridge_reason(plan, next, after);
                if reason != CommandIslandBreakReason::None {
                    island.break_reason = reason;
                    break;
                }
                // `command_island_bridge_reason` has already proven `after`
                // exists and is native, so the unwrap documents a checked
                // invariant rather than accepting malformed input.
                //
                // `command_island_bridge_reason` 已确认 `after` 存在且是 native，
                // 所以这里的 unwrap 是已检查不变量的记录，不是接受坏输入。
                add_chain_to_island(&mut island, next, true);
                add_chain_to_island(&mut island, after.expect("bridge validated"), false);
                next_index += 2;
                continue;
            }

            island.break_reason = if next.kind == CommandChainKind::Unsupported {
                CommandIslandBreakReason::Unsupported
            } else {
                CommandIslandBreakReason::OrderedSoftware
            };
            break;
        }

        if next_index >= chains.chains.len()
            && island.break_reason == CommandIslandBreakReason::None
        {
            if chains.chain_overflow {
                island.break_reason = CommandIslandBreakReason::ChainOverflow;
            } else if chains.source_pass_overflow {
                island.break_reason = CommandIslandBreakReason::SourcePlanOverflow;
            }
        }

        add_island_summary(&mut islands, &island);
        islands.islands.push(island);
        index = next_index;
    }

    Ok(islands)
}
