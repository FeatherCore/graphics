use super::*;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PlanEncodeResult {
    Continue,
    PassConsumed,
    Abort,
}

pub trait PlanEncoder {
    fn frame_begin(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn caps(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn plan_summary(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn barrier(
        &mut self,
        _pass_index: usize,
        _barrier_index: usize,
        _barrier: BarrierOp,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn pass_begin(
        &mut self,
        _pass_index: usize,
        _pass: &RenderPass,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn op(
        &mut self,
        _pass_index: usize,
        _op_index: usize,
        _pass: &RenderPass,
        _command: &Command,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn pass_end(
        &mut self,
        _pass_index: usize,
        _pass: &RenderPass,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn fallback_surface(
        &mut self,
        _surface_index: usize,
        _surface: &FallbackSurface,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn synthetic_composite(
        &mut self,
        _composite_index: usize,
        _composite: &SyntheticComposite,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn frame_end(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }
}

pub(super) fn encode_result(result: PlanEncodeResult) -> FgfxResult<PlanEncodeResult> {
    if result == PlanEncodeResult::Abort {
        Err(FgfxError::unsupported("plan encoder aborted"))
    } else {
        Ok(result)
    }
}

pub fn encode_frame_plan<E: PlanEncoder + ?Sized>(
    encoder: &mut E,
    list: &DisplayList,
    target: &Surface,
    plan: &FramePlan,
) -> FgfxResult<()> {
    encode_result(encoder.frame_begin(list, target, plan))?;
    encode_result(encoder.caps(list, target, plan))?;
    encode_result(encoder.plan_summary(list, target, plan))?;

    for (pass_index, pass) in plan.passes.iter().enumerate() {
        for barrier_index in pass.barrier_first..pass.barrier_first + pass.barrier_count {
            let Some(barrier) = plan.barriers.ops.get(barrier_index as usize).copied() else {
                break;
            };
            encode_result(encoder.barrier(
                pass_index,
                barrier_index as usize,
                barrier,
                list,
                target,
                plan,
            ))?;
        }

        let consumed = encode_result(encoder.pass_begin(pass_index, pass, list, target, plan))?
            == PlanEncodeResult::PassConsumed;

        if !consumed {
            for op_offset in 0..pass.op_count {
                let op_index = pass.first_op + op_offset;
                let Some(command) = list.commands.get(op_index as usize) else {
                    break;
                };
                encode_result(encoder.op(
                    pass_index,
                    op_index as usize,
                    pass,
                    command,
                    list,
                    target,
                    plan,
                ))?;
            }
        }

        encode_result(encoder.pass_end(pass_index, pass, list, target, plan))?;
    }

    for (surface_index, surface) in plan.fallback_surfaces.iter().enumerate() {
        encode_result(encoder.fallback_surface(surface_index, surface, list, target, plan))?;
    }

    for (composite_index, composite) in plan.synthetic_composites.iter().enumerate() {
        encode_result(encoder.synthetic_composite(composite_index, composite, list, target, plan))?;
    }

    encode_result(encoder.frame_end(list, target, plan))?;
    Ok(())
}
