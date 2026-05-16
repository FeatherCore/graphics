use super::*;

pub(super) fn build_fallback_placements_prepared(
    plan: &FramePlan,
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    requirements: &ResourceRequirementManifest,
    contracts: &CommandIslandResourceContractPlan,
    abstract_lists: &AbstractCommandListManifest,
    placement_capacity: usize,
) -> FgfxResult<FallbackPlacementPlan> {
    let mut placements = FallbackPlacementPlan::new(placement_capacity);
    placements.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || requirements.source_plan_overflow
        || contracts.source_plan_overflow
        || abstract_lists.source_plan_overflow;
    placements.chain_overflow = chains.chain_overflow
        || islands.chain_overflow
        || requirements.chain_overflow
        || contracts.chain_overflow
        || abstract_lists.chain_overflow;
    placements.island_overflow = islands.island_overflow || contracts.island_overflow;
    placements.requirement_overflow = requirements.requirement_overflow
        || requirements.readiness_overflow
        || requirements.fallback_surface_overflow
        || requirements.synthetic_composite_overflow
        || contracts.requirement_overflow
        || contracts.source_requirement_overflow
        || contracts.fallback_bridge_overflow;
    placements.contract_overflow = contracts.contract_overflow
        || contracts.requirement_overflow
        || contracts.fallback_bridge_overflow;
    placements.abstract_list_overflow = abstract_lists.list_overflow
        || abstract_lists.packet_overflow
        || abstract_lists.contract_overflow
        || abstract_lists.dry_run_overflow
        || abstract_lists.chain_overflow
        || abstract_lists.source_plan_overflow;

    for (chain_index, chain) in chains.chains.iter().enumerate() {
        if !command_chain_fallback(chain) {
            placements.non_fallback_chain_count += 1;
            continue;
        }

        if placements.placements.len() >= placements.capacity {
            placements.placement_overflow = true;
            if let Some(last) = placements.placements.last_mut() {
                fallback_placement_add_blocker(
                    last,
                    FallbackPlacementBlocker::PlacementCapacityOverflow,
                );
            }
            placements.placement_capacity_overflow_count += 1;
            return Ok(placements);
        }

        let island_index = fallback_placement_island_index_for_chain(islands, chain_index as u32);
        let island = if island_index == u32::MAX {
            None
        } else {
            islands.islands.get(island_index as usize)
        };
        let contract = if island_index == u32::MAX {
            None
        } else {
            fallback_placement_contract_for_island(contracts, island_index)
        };
        let abstract_list = if island_index == u32::MAX {
            None
        } else {
            fallback_placement_abstract_list_for_island(abstract_lists, island_index)
        };

        let mut placement = FallbackPlacement {
            chain_index: chain_index as u32,
            island_index,
            graph_pass_index: chain.graph_pass_index,
            first_pass: chain.first_pass,
            pass_count: chain.pass_count,
            first_op: chain.first_op,
            op_count: chain.op_count,
            fallback: chain.fallback,
            fallback_surface_index: u32::MAX,
            synthetic_composite_index: u32::MAX,
            cache_hint: FallbackCacheHint::None,
            cache_key_stable: false,
            bridgeable: false,
            pre_renderable: false,
            cacheable: false,
            preserves_island: false,
            estimated_temporary_bytes: 0,
            synthetic_composite_count: 0,
            kind: FallbackPlacementKind::None,
            primary_blocker: FallbackPlacementBlocker::None,
            blocker_mask: 0,
        };

        if placements.source_plan_overflow
            || placements.chain_overflow
            || placements.island_overflow
        {
            fallback_placement_add_blocker(
                &mut placement,
                FallbackPlacementBlocker::SourcePlanOverflow,
            );
        }
        if placements.requirement_overflow
            || placements.contract_overflow
            || plan.stats.fallback_surface_overflow
            || plan.stats.synthetic_composite_overflow
        {
            fallback_placement_add_blocker(
                &mut placement,
                FallbackPlacementBlocker::WorkspaceCapacity,
            );
        }
        if chain.barrier_count > 0 || chain.break_reason == CommandChainBreakReason::BarrierRequired
        {
            fallback_placement_add_blocker(
                &mut placement,
                FallbackPlacementBlocker::BarrierRequired,
            );
        }
        if let Some(contract) = contract {
            if contract.blocker_mask != 0 {
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::ResourceContractBlocker,
                );
            }
            if contract.blocker_mask & CommandIslandContractBlocker::BarrierRequired.bit() != 0 {
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::BarrierRequired,
                );
            }
            if contract.blocker_mask & CommandIslandContractBlocker::ReadbackRisk.bit() != 0 {
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::ReadbackRequired,
                );
            }
        }
        if let Some(list) = abstract_list {
            if !list.ready_for_future_submit {
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::AbstractListNotReady,
                );
                if list.blocker_mask & AbstractCommandListBlocker::RoleExcluded.bit() != 0 {
                    fallback_placement_add_blocker(
                        &mut placement,
                        FallbackPlacementBlocker::RoleExcluded,
                    );
                }
            }
        }

        let (has_surface, surface_index, composite_index, cache_hint, cache_key_stable, bytes) =
            island
                .map(|island| fallback_placement_find_bridge(plan, chain, island))
                .unwrap_or((false, u32::MAX, u32::MAX, FallbackCacheHint::None, false, 0));
        placement.fallback_surface_index = surface_index;
        placement.synthetic_composite_index = composite_index;
        placement.cache_hint = cache_hint;
        placement.cache_key_stable = cache_key_stable;
        placement.estimated_temporary_bytes = bytes;
        let has_composite = composite_index != u32::MAX;
        placement.synthetic_composite_count = if has_composite {
            chain.synthetic_composite_count
        } else {
            0
        };
        placement.cacheable = cache_hint != FallbackCacheHint::None && cache_key_stable;
        placement.bridgeable = island
            .map(|island| island.bridged_fallback_count > 0 && has_surface && has_composite)
            .unwrap_or(false);
        placement.preserves_island = placement.bridgeable;
        placement.pre_renderable =
            chain.fallback == FallbackKind::IndependentPrerender && has_surface && has_composite;

        match chain.fallback {
            FallbackKind::OrderedDirectSoftware => {
                placement.kind = FallbackPlacementKind::OrderedDirect;
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::OrderedDependency,
                );
            }
            FallbackKind::ReadbackRequired => {
                placement.kind = FallbackPlacementKind::Blocked;
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::ReadbackRequired,
                );
            }
            FallbackKind::IndependentPrerender => {
                if !has_surface {
                    fallback_placement_add_blocker(
                        &mut placement,
                        FallbackPlacementBlocker::MissingFallbackSurface,
                    );
                }
                if !has_composite {
                    fallback_placement_add_blocker(
                        &mut placement,
                        FallbackPlacementBlocker::MissingSyntheticComposite,
                    );
                }
                placement.kind = if placement.blocker_mask != 0 {
                    FallbackPlacementKind::Blocked
                } else if placement.preserves_island {
                    FallbackPlacementKind::BridgedPrerender
                } else if placement.cacheable {
                    FallbackPlacementKind::CacheReuseCandidate
                } else {
                    FallbackPlacementKind::IndependentPrerender
                };
            }
            FallbackKind::None => {
                placement.kind = FallbackPlacementKind::Blocked;
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::NotSoftwareFallback,
                );
            }
        }

        fallback_placement_add_summary(&mut placements, &placement);
        placements.placements.push(placement);
    }

    Ok(placements)
}
