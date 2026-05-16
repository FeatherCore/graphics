use super::*;

// 3D render-state capability blocker attribution rules.

pub(super) fn capability_add_3d_state_blockers(
    rule: &mut CapabilityRule,
    state: &RenderState3d,
    caps: &Caps,
) {
    if (!viewport_state_is_default(state) && !caps.viewport_3d)
        || (state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d)
        || (!sampler_is_default(&state.sampler) && !caps.sampler_state_3d)
        || ((state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always)
            && !caps.depth_stencil)
    {
        capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
    }
}
