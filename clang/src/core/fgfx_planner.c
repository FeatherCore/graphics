#include "fgfx_planner_internal.h"

#include <string.h>

void fgfx_frame_plan_init(fgfx_frame_plan_t *plan,
                          fgfx_region_t *dirty,
                          fgfx_region_t *tiles,
                          fgfx_barrier_plan_t *barriers)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->dirty = dirty;
  plan->tiles = tiles;
  plan->barriers = barriers;
  plan->backend_kind = FGFX_PLAN_BACKEND_SOFT;
}

fgfx_status_t fgfx_frame_plan_build(fgfx_frame_plan_t *plan,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_backend_t *backend,
                                    const fgfx_tile_policy_t *policy)
{
  const fgfx_command_t *commands;
  const fgfx_backend_t *actual_backend;
  fgfx_plan_backend_t base_backend_kind;
  fgfx_caps_t soft_caps;
  fgfx_surface_t planned_surface;
  fgfx_planner_state_t state;
  fgfx_planner_state_t state_stack[FGFX_STATE_STACK_MAX];
  size_t state_depth = 0;
  uint32_t draw_op_count = 0;
  fgfx_status_t status;
  size_t i;

  if (plan == NULL || list == NULL || target == NULL ||
      plan->dirty == NULL || plan->tiles == NULL || plan->barriers == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  actual_backend = backend == NULL ? fgfx_soft_backend() : backend;
  if (actual_backend == NULL || actual_backend->get_caps == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(&plan->stats, 0, sizeof(plan->stats));
  memset(&plan->cost, 0, sizeof(plan->cost));
  memset(&plan->outcomes, 0, sizeof(plan->outcomes));
  plan->caps = actual_backend->get_caps(actual_backend);
  base_backend_kind = actual_backend == fgfx_soft_backend() ?
                      FGFX_PLAN_BACKEND_SOFT : FGFX_PLAN_BACKEND_NATIVE;
  plan->backend_kind = base_backend_kind;

  status = fgfx_display_list_analyze(list, target, policy, plan->dirty,
                                     plan->tiles);
  if (status != FGFX_OK)
    {
      return status;
    }

  if (plan->passes != NULL)
    {
      status = fgfx_build_render_passes(plan, list, target, base_backend_kind);
      if (status != FGFX_OK)
        {
          return status;
        }
    }
  else
    {
      fgfx_barrier_plan_clear(plan->barriers);
      planned_surface = *target;
      status = fgfx_surface_prepare(&planned_surface, FGFX_SURFACE_CPU_WRITE,
                                    plan->barriers);
      if (status != FGFX_OK)
        {
          return status;
        }

      plan->planned_surface_state = planned_surface.state;
    }

  commands = (const fgfx_command_t *)list->commands;
  for (i = 0; i < list->count; i++)
    {
      if (commands[i].kind == FGFX_CMD_BEGIN_LAYER)
        {
          plan->stats.layer_pass_count++;
          if (!plan->caps.layer)
            {
              plan->stats.layer_fallback_count++;
            }
        }

      if (!fgfx_cmd_is_state(&commands[i]))
        {
          draw_op_count++;
        }
    }

  plan->stats.op_count = draw_op_count;
  plan->stats.submit_count = draw_op_count == 0 ? 0u : 1u;
  plan->stats.barrier_count = (uint32_t)plan->barriers->count;
  plan->stats.pass_count = plan->passes == NULL ? 0u :
                           (uint32_t)plan->passes->count;
  plan->stats.dirty_overflow = plan->dirty->overflow;
  plan->stats.tile_overflow = plan->tiles->overflow;
  plan->stats.barrier_overflow = plan->barriers->overflow;
  plan->stats.pass_overflow = plan->passes != NULL &&
                              plan->passes->overflow;
  fgfx_build_virtual_fallbacks(plan, list, target);
  plan->stats.fallback_surface_count = plan->fallback_surfaces == NULL ? 0u :
      (uint32_t)plan->fallback_surfaces->count;
  plan->stats.synthetic_composite_count = plan->composites == NULL ? 0u :
      (uint32_t)plan->composites->count;
  plan->stats.fallback_surface_overflow = plan->fallback_surfaces != NULL &&
      plan->fallback_surfaces->overflow;
  plan->stats.synthetic_composite_overflow = plan->composites != NULL &&
      plan->composites->overflow;
  fgfx_frame_plan_count_fallbacks(plan);
  fgfx_frame_plan_count_fallback_cache(plan);

  soft_caps = fgfx_soft_backend()->get_caps(fgfx_soft_backend());
  fgfx_planner_state_init(&state, target);
  for (i = 0; i < list->count; i++)
    {
      bool backend_supported;
      bool soft_supported;

      if (fgfx_cmd_is_state(&commands[i]))
        {
          status = fgfx_planner_state_apply(&commands[i], target, &state,
                                            state_stack, &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      backend_supported =
        fgfx_command_supported_by_caps_state(&commands[i], &plan->caps,
                                             &state, target);
      soft_supported =
        fgfx_command_supported_by_caps_state(&commands[i], &soft_caps,
                                             &state, target);

      if (backend_supported && base_backend_kind == FGFX_PLAN_BACKEND_NATIVE)
        {
          plan->outcomes.native_hardware++;
          plan->stats.native_ops++;
        }
      else if (backend_supported &&
               base_backend_kind == FGFX_PLAN_BACKEND_SOFT)
        {
          plan->outcomes.software_op++;
          plan->stats.soft_ops++;
        }
      else if (!backend_supported && soft_supported)
        {
          plan->outcomes.software_fallback++;
          plan->stats.soft_ops++;
        }
      else
        {
          plan->outcomes.unsupported++;
          plan->stats.unsupported_ops++;
        }
    }

  if (plan->outcomes.software_fallback > 0 &&
      plan->stats.soft_ops > 0 && plan->stats.native_ops > 0)
    {
      plan->backend_kind = FGFX_PLAN_BACKEND_MIXED;
    }

  if (actual_backend->estimate != NULL)
    {
      status = actual_backend->estimate(actual_backend, list, target, plan,
                                        &plan->cost);
    }
  else
    {
      status = fgfx_default_estimate(list, target, plan, &plan->cost);
    }

  if (status != FGFX_OK)
    {
      return status;
    }

  plan->stats.submit_count = plan->cost.submit_count;
  plan->stats.barrier_count = plan->cost.barrier_count;
  plan->stats.estimated_submit_count = plan->cost.submit_count;
  plan->stats.estimated_barrier_count = plan->cost.barrier_count;

  return FGFX_OK;
}
