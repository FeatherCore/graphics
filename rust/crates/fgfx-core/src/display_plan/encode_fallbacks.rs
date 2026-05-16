use super::*;

pub(super) fn next_native_pass(passes: &[RenderPass], pass_index: usize) -> u32 {
    passes
        .iter()
        .enumerate()
        .skip(pass_index + 1)
        .find(|(_, pass)| pass.kind == RenderPassKind::Native)
        .map(|(index, _)| index as u32)
        .unwrap_or(pass_index as u32)
}

pub(super) fn downgrade_fallback_pass(pass: &mut RenderPass, target: &Surface) {
    pass.fallback = FallbackKind::OrderedDirectSoftware;
    pass.cost = estimate_pass_cost(
        pass.outcome,
        pass.op_count,
        pass.bounds,
        target,
        pass.barrier_count,
        pass.fallback,
    );
}

pub(super) fn build_virtual_fallbacks(
    list: &DisplayList,
    passes: &mut [RenderPass],
    target: &Surface,
    surface_capacity: usize,
    composite_capacity: usize,
) -> (Vec<FallbackSurface>, Vec<SyntheticComposite>, bool, bool) {
    let mut surfaces = if surface_capacity == usize::MAX {
        Vec::new()
    } else {
        Vec::with_capacity(surface_capacity)
    };
    let mut composites = if composite_capacity == usize::MAX {
        Vec::new()
    } else {
        Vec::with_capacity(composite_capacity)
    };
    let mut surface_overflow = false;
    let mut composite_overflow = false;

    for pass_index in 0..passes.len() {
        if passes[pass_index].fallback != FallbackKind::IndependentPrerender {
            continue;
        }

        if surfaces.len() == surface_capacity || composites.len() == composite_capacity {
            surface_overflow = true;
            composite_overflow = true;
            downgrade_fallback_pass(&mut passes[pass_index], target);
            continue;
        }

        let bounds = passes[pass_index].bounds.normalize();
        let stride = bounds.w.max(0) as u32 * target.format.bytes_per_pixel() as u32;
        let estimated_bytes = stride * bounds.h.max(0) as u32;
        let id = surfaces.len() as u32;
        let composite_pass_index = next_native_pass(passes, pass_index);
        let first_op = passes[pass_index].first_op;
        let op_count = passes[pass_index].op_count;
        let command = list.commands.get(first_op as usize);
        let blend = command.map(command_blend).unwrap_or(Blend::Replace);

        surfaces.push(FallbackSurface {
            id,
            bounds,
            format: target.format,
            stride,
            estimated_bytes,
            producer_pass_index: pass_index as u32,
            composite_pass_index,
            cache_hint: command_cache_hint(command),
            cache_key: command_cache_key(command, bounds),
            cache_key_stable: command_cache_key_stable(command),
            dependent_resource_id: command_dependent_resource_id(command),
        });
        composites.push(SyntheticComposite {
            source_surface_id: id,
            target_bounds: bounds,
            blend,
            insert_after_op: first_op + op_count - 1,
            eligible_backend: PlannedBackend::Native,
        });
    }

    (surfaces, composites, surface_overflow, composite_overflow)
}
