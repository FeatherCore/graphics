/*
 * FGFX source note / FGFX 源码说明:
 * Render-pass cost estimates.
 * render-pass cost 估算。
 */

#include "../fgfx_planner_pass_internal.h"

#include <string.h>

static bool fgfx_barrier_has_op(const fgfx_barrier_plan_t *plan,
                                fgfx_barrier_op_t op)
{
  size_t i;

  if (plan == NULL)
    {
      return false;
    }

  for (i = 0; i < plan->count; i++)
    {
      if (plan->ops[i] == op)
        {
          return true;
        }
    }

  return false;
}

fgfx_status_t fgfx_default_estimate(const fgfx_display_list_t *list,
                                           const fgfx_surface_t *target,
                                           const fgfx_frame_plan_t *plan,
                                           fgfx_cost_t *cost)
{
  uint64_t dirty_area;
  uint64_t bytes_per_pixel;

  if (list == NULL || target == NULL || plan == NULL || cost == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(cost, 0, sizeof(*cost));
  dirty_area = fgfx_region_area(plan->dirty);
  bytes_per_pixel = target->format == FGFX_FORMAT_RGB565 ? 2u :
                    target->format == FGFX_FORMAT_A8 ? 1u : 4u;

  cost->cpu_cycles = (uint64_t)list->count * 120u + dirty_area * 12u +
                     (uint64_t)plan->barriers->count * 80u;
  cost->bus_bytes_read = dirty_area * bytes_per_pixel;
  cost->bus_bytes_written = dirty_area * bytes_per_pixel;
  cost->submit_count = plan->stats.submit_count;
  cost->barrier_count = (uint32_t)plan->barriers->count;
  cost->command_bytes = (uint32_t)list->count * 32u;

  if (fgfx_barrier_has_op(plan->barriers, FGFX_BARRIER_FLUSH_CPU))
    {
      cost->cache_flush_bytes = (uint32_t)(dirty_area * bytes_per_pixel);
    }

  if (fgfx_barrier_has_op(plan->barriers, FGFX_BARRIER_INVALIDATE_CPU))
    {
      cost->cache_invalidate_bytes = (uint32_t)(dirty_area * bytes_per_pixel);
    }

  return FGFX_OK;
}

fgfx_cost_t fgfx_estimate_pass_cost(fgfx_plan_outcome_t outcome,
                                           uint32_t op_count,
                                           fgfx_rect_t bounds,
                                           const fgfx_surface_t *target,
                                           uint32_t barrier_count,
                                           fgfx_fallback_kind_t fallback)
{
  fgfx_cost_t cost;
  uint64_t area;
  uint64_t bytes;

  memset(&cost, 0, sizeof(cost));
  area = fgfx_rect_area(bounds);
  bytes = area * (uint64_t)fgfx_surface_bytes_per_pixel(target);

  cost.bus_bytes_read = bytes;
  cost.bus_bytes_written = bytes;
  cost.barrier_count = barrier_count;
  cost.command_bytes = op_count * 32u;
  if (fallback == FGFX_FALLBACK_INDEPENDENT_PRERENDER)
    {
      cost.temporary_bytes = (uint32_t)bytes;
    }

  if (outcome == FGFX_PLAN_OUTCOME_NATIVE_HARDWARE)
    {
      cost.cpu_cycles = (uint64_t)op_count * 24u;
      cost.gpu_cycles = (uint64_t)op_count * 96u + area * 4u;
      cost.submit_count = op_count == 0 ? 0u : 1u;
    }
  else if (outcome == FGFX_PLAN_OUTCOME_UNSUPPORTED)
    {
      cost.quality_loss = 1;
    }
  else
    {
      cost.cpu_cycles = (uint64_t)op_count * 96u + area * 10u +
                         (uint64_t)barrier_count * 64u;
    }

  return cost;
}
