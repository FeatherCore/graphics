use super::*;

pub(super) const FALLBACK_PLACEMENT_BLOCKERS: [FallbackPlacementBlocker; 13] = [
    FallbackPlacementBlocker::RoleExcluded,
    FallbackPlacementBlocker::NotSoftwareFallback,
    FallbackPlacementBlocker::OrderedDependency,
    FallbackPlacementBlocker::ReadbackRequired,
    FallbackPlacementBlocker::MissingFallbackSurface,
    FallbackPlacementBlocker::MissingSyntheticComposite,
    FallbackPlacementBlocker::BridgeTargetMismatch,
    FallbackPlacementBlocker::WorkspaceCapacity,
    FallbackPlacementBlocker::BarrierRequired,
    FallbackPlacementBlocker::ResourceContractBlocker,
    FallbackPlacementBlocker::AbstractListNotReady,
    FallbackPlacementBlocker::SourcePlanOverflow,
    FallbackPlacementBlocker::PlacementCapacityOverflow,
];

pub(super) fn fallback_placement_add_blocker(
    placement: &mut FallbackPlacement,
    blocker: FallbackPlacementBlocker,
) {
    if blocker == FallbackPlacementBlocker::None {
        return;
    }
    if placement.primary_blocker == FallbackPlacementBlocker::None {
        placement.primary_blocker = blocker;
    }
    placement.blocker_mask |= blocker.bit();
}

pub(super) fn fallback_placement_add_summary(
    plan: &mut FallbackPlacementPlan,
    placement: &FallbackPlacement,
) {
    match placement.kind {
        FallbackPlacementKind::None => {}
        FallbackPlacementKind::OrderedDirect => plan.ordered_direct_count += 1,
        FallbackPlacementKind::IndependentPrerender => plan.independent_prerender_count += 1,
        FallbackPlacementKind::BridgedPrerender => plan.bridged_prerender_count += 1,
        FallbackPlacementKind::CacheReuseCandidate => plan.cache_reuse_candidate_count += 1,
        FallbackPlacementKind::Blocked => plan.blocked_count += 1,
    }
    if placement.bridgeable {
        plan.bridgeable_count += 1;
    }
    if placement.pre_renderable {
        plan.pre_renderable_count += 1;
    }
    if placement.cacheable {
        plan.cacheable_count += 1;
    }
    if placement.preserves_island {
        plan.preserves_island_count += 1;
    }
    plan.estimated_temporary_bytes = plan
        .estimated_temporary_bytes
        .saturating_add(placement.estimated_temporary_bytes);
    plan.synthetic_composite_count = plan
        .synthetic_composite_count
        .saturating_add(placement.synthetic_composite_count);

    for blocker in FALLBACK_PLACEMENT_BLOCKERS {
        if placement.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            FallbackPlacementBlocker::None => {}
            FallbackPlacementBlocker::RoleExcluded => plan.role_excluded_count += 1,
            FallbackPlacementBlocker::NotSoftwareFallback => plan.not_software_fallback_count += 1,
            FallbackPlacementBlocker::OrderedDependency => plan.ordered_dependency_count += 1,
            FallbackPlacementBlocker::ReadbackRequired => plan.readback_required_count += 1,
            FallbackPlacementBlocker::MissingFallbackSurface => {
                plan.missing_fallback_surface_count += 1
            }
            FallbackPlacementBlocker::MissingSyntheticComposite => {
                plan.missing_synthetic_composite_count += 1
            }
            FallbackPlacementBlocker::BridgeTargetMismatch => {
                plan.bridge_target_mismatch_count += 1
            }
            FallbackPlacementBlocker::WorkspaceCapacity => plan.workspace_capacity_count += 1,
            FallbackPlacementBlocker::BarrierRequired => plan.barrier_required_count += 1,
            FallbackPlacementBlocker::ResourceContractBlocker => {
                plan.resource_contract_blocker_count += 1
            }
            FallbackPlacementBlocker::AbstractListNotReady => {
                plan.abstract_list_not_ready_count += 1
            }
            FallbackPlacementBlocker::SourcePlanOverflow => plan.source_plan_overflow_count += 1,
            FallbackPlacementBlocker::PlacementCapacityOverflow => {
                plan.placement_capacity_overflow_count += 1
            }
        }
    }
}
