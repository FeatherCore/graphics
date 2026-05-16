/*
 * FGFX source note / FGFX 源码说明:
 * Render-pass outcome, access, and fallback classification helpers.
 * render-pass outcome、访问状态与 fallback 分类 helpers。
 */

#include "../fgfx_planner_pass_internal.h"
#include "fgfx_planner_capability_internal.h"

fgfx_render_pass_kind_t
fgfx_pass_kind_from_outcome(fgfx_plan_outcome_t outcome)
{
  if (outcome == FGFX_PLAN_OUTCOME_NATIVE_HARDWARE)
    {
      return FGFX_RENDER_PASS_NATIVE;
    }

  if (outcome == FGFX_PLAN_OUTCOME_UNSUPPORTED)
    {
      return FGFX_RENDER_PASS_UNSUPPORTED;
    }

  return FGFX_RENDER_PASS_SOFTWARE;
}

fgfx_fallback_kind_t
fgfx_fallback_kind_from_outcome(fgfx_plan_outcome_t outcome)
{
  return outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK ?
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE : FGFX_FALLBACK_NONE;
}

static bool fgfx_command_has_bounded_fallback(const fgfx_command_t *cmd,
                                              fgfx_rect_t bounds)
{
  if (cmd == NULL || fgfx_rect_is_empty(bounds))
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_MASK_BLEND:
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        return true;

      case FGFX_CMD_BLIT_AFFINE:
        return cmd->u.blit_affine.blend == FGFX_BLEND_SRC_OVER ||
               cmd->u.blit_affine.blend == FGFX_BLEND_ADD;

      case FGFX_CMD_DRAW_VERTICES:
      case FGFX_CMD_DRAW_MESH:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return false;

      default:
        return false;
    }
}

static bool fgfx_bounded_fallback_uses_non_default_state(
                                             const fgfx_command_t *cmd,
                                             fgfx_rect_t bounds,
                                             const fgfx_planner_state_t *state,
                                             const fgfx_surface_t *target)
{
  if (cmd == NULL || state == NULL || target == NULL ||
      !fgfx_command_has_bounded_fallback(cmd, bounds))
    {
      return false;
    }

  return !fgfx_rect_equal(state->state.clip, fgfx_target_bounds(target)) ||
         !fgfx_planner_pass_transform2d_is_identity(state->state.transform) ||
         state->state.opacity != 255;
}

fgfx_fallback_kind_t
fgfx_classify_fallback(const fgfx_command_t *cmd,
                       const fgfx_caps_t *caps,
                       fgfx_plan_outcome_t outcome,
                       fgfx_rect_t bounds,
                       const fgfx_planner_state_t *state,
                       const fgfx_surface_t *target)
{
  if (outcome != FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK)
    {
      return FGFX_FALLBACK_NONE;
    }

  if (cmd == NULL || caps == NULL || target == NULL)
    {
      return FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
    }

  if (fgfx_bounded_fallback_uses_non_default_state(cmd, bounds, state,
                                                   target))
    {
      return FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
    }

  if (!fgfx_caps_support_format(caps->surface_formats, target->format) ||
      !fgfx_caps_support_format(caps->texture_formats, target->format) ||
      !fgfx_caps_support_blend(caps, fgfx_command_blend(cmd)))
    {
      return FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
    }

  if (caps != NULL && caps->profile_2d && caps->blit &&
      caps->filter_nearest &&
      fgfx_command_has_bounded_fallback(cmd, bounds))
    {
      return FGFX_FALLBACK_INDEPENDENT_PRERENDER;
    }

  return FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
}

uint32_t fgfx_pass_access(fgfx_render_pass_kind_t kind)
{
  if (kind == FGFX_RENDER_PASS_NATIVE)
    {
      return FGFX_SURFACE_GPU_WRITE;
    }

  if (kind == FGFX_RENDER_PASS_SOFTWARE)
    {
      return FGFX_SURFACE_CPU_WRITE;
    }

  return 0;
}

fgfx_plan_outcome_t
fgfx_classify_command(const fgfx_command_t *cmd,
                      const fgfx_caps_t *caps,
                      const fgfx_caps_t *soft_caps,
                      fgfx_plan_backend_t backend_kind,
                      const fgfx_planner_state_t *state,
                      const fgfx_surface_t *target)
{
  bool backend_supported =
    fgfx_command_supported_by_caps_state(cmd, caps, state, target);
  bool soft_supported =
    fgfx_command_supported_by_caps_state(cmd, soft_caps, state, target);

  if (backend_supported && backend_kind == FGFX_PLAN_BACKEND_NATIVE)
    {
      return FGFX_PLAN_OUTCOME_NATIVE_HARDWARE;
    }

  if (backend_supported && backend_kind == FGFX_PLAN_BACKEND_SOFT)
    {
      return FGFX_PLAN_OUTCOME_SOFTWARE_OP;
    }

  if (!backend_supported && soft_supported)
    {
      return FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK;
    }

  return FGFX_PLAN_OUTCOME_UNSUPPORTED;
}
