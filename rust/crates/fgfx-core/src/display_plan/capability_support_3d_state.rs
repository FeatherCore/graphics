use super::*;

// Backend-neutral 3D render-state capability support predicates.

pub(super) fn viewport_state_is_default(state: &RenderState3d) -> bool {
    state.viewport.is_default()
        && state.depth_min == 0.0
        && state.depth_max == 1.0
        && !state.depth_clip
}

pub(super) fn render_state_supported_by_caps(state: &RenderState3d, caps: &Caps) -> bool {
    if !viewport_state_is_default(state) && !caps.viewport_3d {
        return false;
    }
    if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
        return false;
    }
    if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
        return false;
    }
    if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
        return caps.depth_stencil;
    }
    true
}
