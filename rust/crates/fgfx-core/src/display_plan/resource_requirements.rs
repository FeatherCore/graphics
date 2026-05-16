use super::*;

pub(super) fn build_resource_requirements_prepared(
    plan: &FramePlan,
    list: &DisplayList,
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    readiness: &CommandChainReadinessPlan,
    requirement_capacity: usize,
) -> FgfxResult<ResourceRequirementManifest> {
    if readiness.items.len() != chains.chains.len() {
        return Err(FgfxError::invalid(
            "prepared resource requirements need one readiness item per chain",
        ));
    }

    let mut manifest = ResourceRequirementManifest::new(requirement_capacity);
    manifest.readiness_overflow = readiness.readiness_overflow;
    manifest.chain_overflow =
        chains.chain_overflow || islands.chain_overflow || readiness.chain_overflow;
    manifest.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || readiness.source_plan_overflow;
    manifest.fallback_surface_overflow = islands.fallback_surface_overflow;
    manifest.synthetic_composite_overflow = islands.synthetic_composite_overflow;

    for (chain_index, chain) in chains.chains.iter().enumerate() {
        if chain.op_count > 0
            && (chain.first_op as usize >= list.commands.len()
                || chain.op_count as usize > list.commands.len() - chain.first_op as usize)
        {
            return Err(FgfxError::invalid(
                "prepared resource requirement op range is invalid",
            ));
        }
        if chain.pass_count > 0
            && (chain.first_pass as usize >= plan.passes.len()
                || chain.pass_count as usize > plan.passes.len() - chain.first_pass as usize)
        {
            return Err(FgfxError::invalid(
                "prepared resource requirement pass range is invalid",
            ));
        }

        let readiness_item = &readiness.items[chain_index];
        if readiness_item.chain_index != chain_index as u32 {
            return Err(FgfxError::invalid(
                "prepared resource requirement readiness index is invalid",
            ));
        }
        let chain_index_u32 = chain_index as u32;
        let island_index = command_chain_island_index(islands, chain_index_u32);
        let pass_index = chain.first_pass;

        if readiness_item.needs_gpu_write_target
            && !push_resource_requirement(
                &mut manifest,
                chain_index_u32,
                island_index,
                chain,
                pass_index,
                chain.first_op,
                u32::MAX,
                ResourceRequirementKind::GpuWriteTarget,
                0,
                0,
                true,
                SurfaceState::GPU_WRITE,
                SurfaceState::empty(),
                0,
                0,
                0,
            )
        {
            return Ok(manifest);
        }

        for op_index in chain.first_op..chain.first_op + chain.op_count {
            if !add_command_resource_requirements(
                &mut manifest,
                plan,
                chain,
                chain_index_u32,
                island_index,
                op_index,
                &list.commands[op_index as usize],
            ) {
                return Ok(manifest);
            }
        }

        if readiness_item.needs_barrier
            && !push_resource_requirement(
                &mut manifest,
                chain_index_u32,
                island_index,
                chain,
                pass_index,
                chain.first_op,
                u32::MAX,
                ResourceRequirementKind::Barrier,
                0,
                0,
                true,
                SurfaceState::GPU_READ | SurfaceState::GPU_WRITE,
                SurfaceState::empty(),
                if chain.barrier_count > 0 {
                    chain.barrier_count
                } else {
                    1
                },
                0,
                0,
            )
        {
            return Ok(manifest);
        }

        if chain.fallback_surface_count > 0
            && !push_resource_requirement(
                &mut manifest,
                chain_index_u32,
                island_index,
                chain,
                pass_index,
                chain.first_op,
                u32::MAX,
                ResourceRequirementKind::FallbackSurface,
                0,
                0,
                true,
                SurfaceState::GPU_READ | SurfaceState::GPU_WRITE,
                SurfaceState::empty(),
                0,
                chain.fallback_surface_count,
                0,
            )
        {
            return Ok(manifest);
        }

        if chain.synthetic_composite_count > 0
            && !push_resource_requirement(
                &mut manifest,
                chain_index_u32,
                island_index,
                chain,
                pass_index,
                chain.first_op,
                u32::MAX,
                ResourceRequirementKind::SyntheticComposite,
                0,
                0,
                true,
                SurfaceState::GPU_READ | SurfaceState::GPU_WRITE,
                SurfaceState::empty(),
                0,
                0,
                chain.synthetic_composite_count,
            )
        {
            return Ok(manifest);
        }

        if readiness_item.has_readback_risk
            && !push_resource_requirement(
                &mut manifest,
                chain_index_u32,
                island_index,
                chain,
                pass_index,
                chain.first_op,
                u32::MAX,
                ResourceRequirementKind::ReadbackRisk,
                0,
                0,
                true,
                SurfaceState::CPU_READ,
                SurfaceState::empty(),
                0,
                0,
                0,
            )
        {
            return Ok(manifest);
        }
    }

    Ok(manifest)
}
