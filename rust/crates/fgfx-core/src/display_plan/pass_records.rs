use super::*;

pub(super) fn push_render_pass(
    passes: &mut Vec<RenderPass>,
    capacity: usize,
    pass: RenderPass,
    target: &Surface,
) -> bool {
    if let Some(last) = passes.last_mut() {
        if last.outcome == pass.outcome
            && last.fallback == pass.fallback
            && last.first_op + last.op_count == pass.first_op
        {
            last.op_count += pass.op_count;
            last.bounds = last.bounds.union(pass.bounds);
            last.barrier_count += pass.barrier_count;
            last.cost = estimate_pass_cost(
                last.outcome,
                last.op_count,
                last.bounds,
                target,
                last.barrier_count,
                last.fallback,
            );
            return false;
        }
    }

    if passes.len() == capacity {
        return true;
    }

    passes.push(pass);
    false
}

pub(super) fn build_conservative_pass(
    list: &DisplayList,
    target: &Surface,
    dirty: &Region,
    barrier_count: u32,
    backend_kind: PlannedBackend,
) -> RenderPass {
    let outcome = if backend_kind == PlannedBackend::Native {
        PlanOutcome::SoftwareFallback
    } else {
        PlanOutcome::SoftwareOp
    };
    let mut bounds = dirty.bounds();
    if bounds.is_empty() {
        bounds = target.bounds();
    }

    RenderPass {
        kind: pass_kind_from_outcome(outcome),
        outcome,
        first_op: 0,
        op_count: list.commands.len() as u32,
        bounds,
        cost: estimate_pass_cost(
            outcome,
            list.commands.len() as u32,
            bounds,
            target,
            barrier_count,
            FallbackKind::OrderedDirectSoftware,
        ),
        barrier_first: 0,
        barrier_count,
        fallback: if outcome == PlanOutcome::SoftwareFallback {
            FallbackKind::OrderedDirectSoftware
        } else {
            FallbackKind::None
        },
    }
}
