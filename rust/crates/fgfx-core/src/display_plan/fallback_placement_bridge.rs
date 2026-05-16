use super::*;

pub(super) fn fallback_placement_contract_for_island(
    contracts: &CommandIslandResourceContractPlan,
    island_index: u32,
) -> Option<&CommandIslandResourceContract> {
    contracts
        .contracts
        .iter()
        .find(|contract| contract.island_index == island_index)
}

pub(super) fn fallback_placement_abstract_list_for_island(
    abstract_lists: &AbstractCommandListManifest,
    island_index: u32,
) -> Option<&AbstractCommandList> {
    abstract_lists
        .lists
        .iter()
        .find(|list| list.island_index == island_index)
}

pub(super) fn fallback_placement_island_index_for_chain(
    islands: &CommandIslandPlan,
    chain_index: u32,
) -> u32 {
    islands
        .islands
        .iter()
        .position(|island| {
            chain_index >= island.first_chain
                && chain_index - island.first_chain < island.chain_count
        })
        .map(|index| index as u32)
        .unwrap_or(u32::MAX)
}

#[allow(clippy::type_complexity)]
pub(super) fn fallback_placement_find_bridge(
    plan: &FramePlan,
    chain: &CommandChain,
    island: &CommandIsland,
) -> (bool, u32, u32, FallbackCacheHint, bool, u32) {
    let mut found = false;
    let mut surface_index = u32::MAX;
    let mut composite_index = u32::MAX;
    let mut cache_hint = FallbackCacheHint::None;
    let mut cache_key_stable = false;
    let mut estimated_bytes = 0u32;
    let pass_end = chain.first_pass + chain.pass_count;

    for pass in chain.first_pass..pass_end {
        let mut pass_found = false;
        for (index, surface) in plan.fallback_surfaces.iter().enumerate() {
            if surface.producer_pass_index != pass {
                continue;
            }
            pass_found = true;
            found = true;
            if surface_index == u32::MAX {
                surface_index = index as u32;
            }
            if cache_hint == FallbackCacheHint::None {
                cache_hint = surface.cache_hint;
            }
            cache_key_stable |= surface.cache_key_stable;
            estimated_bytes = estimated_bytes.saturating_add(surface.estimated_bytes);

            for (composite_idx, composite) in plan.synthetic_composites.iter().enumerate() {
                if composite.source_surface_id == surface.id
                    && composite.eligible_backend == PlannedBackend::Native
                    && surface.composite_pass_index >= island.first_pass
                    && surface.composite_pass_index - island.first_pass < island.pass_count
                {
                    if composite_index == u32::MAX {
                        composite_index = composite_idx as u32;
                    }
                    break;
                }
            }
        }
        if !pass_found {
            return (false, u32::MAX, u32::MAX, FallbackCacheHint::None, false, 0);
        }
    }

    (
        found,
        surface_index,
        composite_index,
        cache_hint,
        cache_key_stable,
        estimated_bytes,
    )
}
