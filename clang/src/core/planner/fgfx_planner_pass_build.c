/*
 * FGFX source note / FGFX 源码说明:
 * Render-pass construction.
 * render-pass 构建。
 */

#include "../fgfx_planner_pass_internal.h"

#include <string.h>

fgfx_status_t fgfx_build_render_passes(fgfx_frame_plan_t *plan,
                                              const fgfx_display_list_t *list,
                                              const fgfx_surface_t *target,
                                              fgfx_plan_backend_t backend_kind)
{
  const fgfx_command_t *commands;
  fgfx_caps_t soft_caps;
  fgfx_surface_t planned_surface;
  fgfx_planner_state_t state;
  fgfx_planner_state_t state_stack[FGFX_STATE_STACK_MAX];
  size_t state_depth = 0;
  uint32_t current_access = 0;
  fgfx_status_t status;
  size_t i;

  if (plan == NULL || list == NULL || target == NULL ||
      plan->passes == NULL || plan->barriers == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_render_pass_plan_clear(plan->passes);
  fgfx_barrier_plan_clear(plan->barriers);

  planned_surface = *target;
  commands = (const fgfx_command_t *)list->commands;
  soft_caps = fgfx_soft_backend()->get_caps(fgfx_soft_backend());
  fgfx_planner_state_init(&state, target);

  for (i = 0; i < list->count; i++)
    {
      fgfx_plan_outcome_t outcome;
      fgfx_render_pass_kind_t kind;
      fgfx_render_pass_t pass;
      fgfx_rect_t bounds;
      uint32_t desired_access;
      uint32_t barrier_first;

      if (fgfx_cmd_is_state(&commands[i]))
        {
          if (current_access != 0)
            {
              status = fgfx_surface_commit(&planned_surface, current_access);
              if (status != FGFX_OK)
                {
                  return status;
                }

              current_access = 0;
            }

          status = fgfx_planner_state_apply(&commands[i], target, &state,
                                            state_stack, &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      outcome = fgfx_classify_command(&commands[i], &plan->caps, &soft_caps,
                                      backend_kind, &state, target);
      kind = fgfx_pass_kind_from_outcome(outcome);
      desired_access = fgfx_pass_access(kind);
      if (current_access != desired_access)
        {
          if (current_access != 0)
            {
              status = fgfx_surface_commit(&planned_surface, current_access);
              if (status != FGFX_OK)
                {
                  return status;
                }
            }

          barrier_first = (uint32_t)plan->barriers->count;
          status = fgfx_surface_prepare(&planned_surface, desired_access,
                                        plan->barriers);
          if (status != FGFX_OK)
            {
              return status;
            }

          current_access = desired_access;
        }
      else
        {
          barrier_first = (uint32_t)plan->barriers->count;
        }

      bounds = fgfx_command_dirty_bounds_state(&commands[i], target,
                                               &state);

      memset(&pass, 0, sizeof(pass));
      pass.kind = kind;
      pass.outcome = outcome;
      pass.first_op = (uint32_t)i;
      pass.op_count = 1;
      pass.bounds = bounds;
      pass.barrier_first = barrier_first;
      pass.barrier_count = (uint32_t)plan->barriers->count - barrier_first;
      pass.fallback = fgfx_classify_fallback(&commands[i], &plan->caps,
                                             outcome, bounds, &state,
                                             target);
      pass.cost = fgfx_estimate_pass_cost(outcome, pass.op_count, bounds,
                                          target, pass.barrier_count,
                                          pass.fallback);

      status = fgfx_render_pass_plan_append(plan->passes, &pass, target);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  if (current_access != 0)
    {
      status = fgfx_surface_commit(&planned_surface, current_access);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  plan->planned_surface_state = planned_surface.state;
  if (plan->passes->overflow)
    {
      fgfx_plan_outcome_t outcome = backend_kind == FGFX_PLAN_BACKEND_NATIVE ?
                                    FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK :
                                    FGFX_PLAN_OUTCOME_SOFTWARE_OP;
      fgfx_render_pass_plan_conservative(plan->passes, list, target,
                                         plan->dirty,
                                         (uint32_t)plan->barriers->count,
                                         outcome);
    }

  return FGFX_OK;
}
