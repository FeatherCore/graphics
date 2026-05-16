/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral 3D render-state capability support predicates.
 * backend-neutral 3D render-state capability 支持谓词。
 */

#include "fgfx_planner_capability_internal.h"

bool fgfx_3d_state_supported_by_caps(const fgfx_3d_state_t *state,
                                            const fgfx_caps_t *caps)
{
  if (!fgfx_viewport_state_is_default(state) && !caps->viewport_3d)
    {
      return false;
    }

  if (state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_CANONICAL &&
      !caps->depth_clip_mode_3d)
    {
      return false;
    }

  if (!fgfx_sampler_is_default(&state->sampler) && !caps->sampler_state_3d)
    {
      return false;
    }

  if (state->stencil.enabled || state->depth_write ||
      state->depth_func != FGFX_DEPTH_ALWAYS)
    {
      return caps->depth_stencil;
    }

  return true;
}
