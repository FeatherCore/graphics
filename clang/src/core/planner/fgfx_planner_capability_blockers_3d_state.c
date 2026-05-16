/*
 * FGFX source note / FGFX 源码说明:
 * 3D render-state capability blocker attribution rules.
 * 3D render-state capability blocker 归因规则。
 */

#include "fgfx_planner_capability_internal.h"

void fgfx_capability_rule_add_3d_state_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps)
{
  if (state == NULL)
    {
      return;
    }

  if ((!fgfx_viewport_state_is_default(state) && !caps->viewport_3d) ||
      (state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_CANONICAL &&
       !caps->depth_clip_mode_3d) ||
      (!fgfx_sampler_is_default(&state->sampler) &&
       !caps->sampler_state_3d) ||
      ((state->stencil.enabled || state->depth_write ||
        state->depth_func != FGFX_DEPTH_ALWAYS) && !caps->depth_stencil))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
    }
}
