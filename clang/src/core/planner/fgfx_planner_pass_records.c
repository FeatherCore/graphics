/*
 * FGFX source note / FGFX 源码说明:
 * Render-pass record assembly and conservative overflow plan helpers.
 * render-pass 记录组装与 overflow 保守计划 helpers。
 */

#include "../fgfx_planner_pass_internal.h"

#include <string.h>

void fgfx_render_pass_plan_conservative(fgfx_render_pass_plan_t *plan,
                                               const fgfx_display_list_t *list,
                                               const fgfx_surface_t *target,
                                               const fgfx_region_t *dirty,
                                               uint32_t barrier_count,
                                               fgfx_plan_outcome_t outcome)
{
  fgfx_rect_t bounds;

  if (plan == NULL)
    {
      return;
    }

  plan->overflow = true;
  if (plan->passes == NULL || plan->capacity == 0)
    {
      plan->count = 0;
      return;
    }

  bounds = fgfx_region_bounds(dirty);
  if (fgfx_rect_is_empty(bounds))
    {
      bounds = fgfx_target_bounds(target);
    }

  memset(&plan->passes[0], 0, sizeof(plan->passes[0]));
  plan->passes[0].kind = fgfx_pass_kind_from_outcome(outcome);
  plan->passes[0].outcome = outcome;
  plan->passes[0].first_op = 0;
  plan->passes[0].op_count = list == NULL ? 0u : (uint32_t)list->count;
  plan->passes[0].bounds = bounds;
  plan->passes[0].barrier_first = 0;
  plan->passes[0].barrier_count = barrier_count;
  plan->passes[0].fallback = outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK ?
                              FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE :
                              fgfx_fallback_kind_from_outcome(outcome);
  plan->passes[0].cost = fgfx_estimate_pass_cost(outcome,
                                                 plan->passes[0].op_count,
                                                 bounds,
                                                 target,
                                                 barrier_count,
                                                 plan->passes[0].fallback);
  plan->count = 1;
}

fgfx_status_t fgfx_render_pass_plan_append(
                                  fgfx_render_pass_plan_t *plan,
                                  const fgfx_render_pass_t *pass,
                                  const fgfx_surface_t *target)
{
  fgfx_render_pass_t *last;

  if (plan == NULL || pass == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (plan->overflow)
    {
      return FGFX_OK;
    }

  if (plan->count > 0)
    {
      last = &plan->passes[plan->count - 1];
      if (last->outcome == pass->outcome &&
          last->fallback == pass->fallback &&
          last->first_op + last->op_count == pass->first_op)
        {
          last->op_count += pass->op_count;
          last->bounds = fgfx_rect_union(last->bounds, pass->bounds);
          last->barrier_count += pass->barrier_count;
          last->cost = fgfx_estimate_pass_cost(last->outcome,
                                               last->op_count,
                                               last->bounds,
                                               target,
                                               last->barrier_count,
                                               last->fallback);
          return FGFX_OK;
        }
    }

  if (plan->passes == NULL || plan->count >= plan->capacity)
    {
      plan->overflow = true;
      return FGFX_OK;
    }

  plan->passes[plan->count++] = *pass;
  return FGFX_OK;
}
