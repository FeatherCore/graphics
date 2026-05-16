/*
 * FGFX source note / FGFX 源码说明:
 * Command-island construction and bridge decisions.
 * command island 构建与 bridge 判定。
 */

#include "fgfx_planner_chain_internal.h"

#include <string.h>

static bool fgfx_composite_bridges_surface(
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_fallback_surface_t *surface,
                                      const fgfx_command_chain_t *next_native)
{
  uint32_t next_first;
  uint32_t next_end;
  size_t i;

  if (plan == NULL || surface == NULL || next_native == NULL ||
      plan->composites == NULL)
    {
      return false;
    }

  next_first = next_native->first_pass;
  next_end = next_native->first_pass + next_native->pass_count;
  if (surface->composite_pass_index < next_first ||
      surface->composite_pass_index >= next_end)
    {
      return false;
    }

  for (i = 0; i < plan->composites->count; i++)
    {
      const fgfx_composite_t *composite = &plan->composites->composites[i];
      if (composite->source_surface_id == surface->id &&
          composite->eligible_backend == FGFX_PLAN_BACKEND_NATIVE)
        {
          return true;
        }
    }

  return false;
}

fgfx_command_island_break_reason_t
fgfx_command_island_bridge_reason(const fgfx_frame_plan_t *plan,
                                  const fgfx_command_chain_t *fallback,
                                  const fgfx_command_chain_t *next_native)
{
  uint32_t pass;
  uint32_t pass_end;

  if (plan == NULL || fallback == NULL)
    {
      return FGFX_COMMAND_ISLAND_BREAK_MISSING_BRIDGE;
    }

  if (plan->stats.fallback_surface_overflow ||
      plan->stats.synthetic_composite_overflow)
    {
      return FGFX_COMMAND_ISLAND_BREAK_FALLBACK_OVERFLOW;
    }

  if (fallback->fallback == FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE)
    {
      return FGFX_COMMAND_ISLAND_BREAK_ORDERED_SOFTWARE;
    }

  if (fallback->fallback == FGFX_FALLBACK_READBACK_REQUIRED)
    {
      return FGFX_COMMAND_ISLAND_BREAK_READBACK_REQUIRED;
    }

  if (fallback->fallback != FGFX_FALLBACK_INDEPENDENT_PRERENDER ||
      !fgfx_command_chain_native(next_native))
    {
      return FGFX_COMMAND_ISLAND_BREAK_MISSING_BRIDGE;
    }

  if (plan->fallback_surfaces == NULL || plan->composites == NULL)
    {
      return FGFX_COMMAND_ISLAND_BREAK_MISSING_BRIDGE;
    }

  pass_end = fallback->first_pass + fallback->pass_count;
  for (pass = fallback->first_pass; pass < pass_end; pass++)
    {
      bool found_surface = false;
      size_t i;

      for (i = 0; i < plan->fallback_surfaces->count; i++)
        {
          const fgfx_fallback_surface_t *surface =
            &plan->fallback_surfaces->surfaces[i];
          if (surface->producer_pass_index != pass)
            {
              continue;
            }

          found_surface = true;
          if (!fgfx_composite_bridges_surface(plan, surface, next_native))
            {
              return FGFX_COMMAND_ISLAND_BREAK_MISSING_BRIDGE;
            }
        }

      if (!found_surface)
        {
          return FGFX_COMMAND_ISLAND_BREAK_MISSING_BRIDGE;
        }
    }

  return FGFX_COMMAND_ISLAND_BREAK_NONE;
}

static fgfx_command_island_break_reason_t
fgfx_command_island_native_boundary_reason(
                                      const fgfx_command_chain_t *previous,
                                      const fgfx_command_chain_t *next)
{
  if (previous == NULL || next == NULL)
    {
      return FGFX_COMMAND_ISLAND_BREAK_NONE;
    }

  if (previous->break_reason ==
      FGFX_COMMAND_CHAIN_BREAK_CHAIN_CAPACITY_OVERFLOW)
    {
      return FGFX_COMMAND_ISLAND_BREAK_CHAIN_OVERFLOW;
    }

  if (previous->break_reason ==
      FGFX_COMMAND_CHAIN_BREAK_SOURCE_PLAN_OVERFLOW)
    {
      return FGFX_COMMAND_ISLAND_BREAK_SOURCE_PLAN_OVERFLOW;
    }

  if (previous->break_reason == FGFX_COMMAND_CHAIN_BREAK_BARRIER_REQUIRED ||
      next->barrier_count > 0)
    {
      return FGFX_COMMAND_ISLAND_BREAK_BARRIER_REQUIRED;
    }

  if (previous->break_reason == FGFX_COMMAND_CHAIN_BREAK_UNSUPPORTED)
    {
      return FGFX_COMMAND_ISLAND_BREAK_UNSUPPORTED;
    }

  if (previous->break_reason == FGFX_COMMAND_CHAIN_BREAK_ORDERED_SOFTWARE)
    {
      return FGFX_COMMAND_ISLAND_BREAK_ORDERED_SOFTWARE;
    }

  if (previous->break_reason == FGFX_COMMAND_CHAIN_BREAK_SOFTWARE_FALLBACK ||
      previous->break_reason ==
        FGFX_COMMAND_CHAIN_BREAK_STATE_NOT_ENCODABLE)
    {
      return FGFX_COMMAND_ISLAND_BREAK_MISSING_BRIDGE;
    }

  return FGFX_COMMAND_ISLAND_BREAK_NONE;
}

static void fgfx_command_island_add_chain(
                                      fgfx_command_island_t *island,
                                      const fgfx_command_chain_t *chain,
                                      bool bridged_fallback)
{
  uint32_t pass_end;
  uint32_t op_end;

  if (island == NULL || chain == NULL)
    {
      return;
    }

  pass_end = chain->first_pass + chain->pass_count;
  op_end = chain->first_op + chain->op_count;
  island->chain_count++;
  if (pass_end > island->first_pass)
    {
      island->pass_count = pass_end - island->first_pass;
    }
  if (op_end > island->first_op)
    {
      island->op_count = op_end - island->first_op;
    }
  if (chain->kind == FGFX_COMMAND_CHAIN_NATIVE_HARDWARE)
    {
      island->native_chain_count++;
    }
  if (bridged_fallback)
    {
      island->bridged_fallback_count += chain->pass_count;
    }
  island->fallback_surface_count += chain->fallback_surface_count;
  island->synthetic_composite_count += chain->synthetic_composite_count;
  island->barrier_count += chain->barrier_count;
  fgfx_cost_add(&island->cost, &chain->cost);
}

static void fgfx_command_island_plan_add_summary(
                                      fgfx_command_island_plan_t *plan,
                                      const fgfx_command_island_t *island)
{
  if (plan == NULL || island == NULL)
    {
      return;
    }

  plan->native_island_count++;
  if (island->bridged_fallback_count > 0)
    {
      plan->bridged_island_count++;
    }
  plan->bridged_fallback_count += island->bridged_fallback_count;
  plan->fallback_surface_count += island->fallback_surface_count;
  plan->synthetic_composite_count += island->synthetic_composite_count;
  plan->barrier_count += island->barrier_count;
  plan->estimated_submit_count += island->estimated_submit_count;
  plan->estimated_context_restart_count +=
    island->estimated_context_restart_count;
}

fgfx_status_t fgfx_command_chain_plan_build_islands_prepared(
                                    fgfx_command_island_plan_t *islands,
                                    const fgfx_frame_plan_t *plan,
                                    const fgfx_command_chain_plan_t *chains)
{
  size_t i;

  if (islands == NULL || plan == NULL || chains == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_command_island_plan_clear(islands);
  islands->chain_overflow = chains->chain_overflow;
  islands->source_plan_overflow = chains->source_pass_overflow;
  islands->fallback_surface_overflow = plan->stats.fallback_surface_overflow;
  islands->synthetic_composite_overflow =
    plan->stats.synthetic_composite_overflow;

  for (i = 0; i < chains->count;)
    {
      fgfx_command_island_t *island;
      size_t j;

      if (!fgfx_command_chain_native(&chains->chains[i]))
        {
          i++;
          continue;
        }

      if (islands->islands == NULL || islands->count >= islands->capacity)
        {
          islands->island_overflow = true;
          if (islands->count > 0)
            {
              islands->islands[islands->count - 1].break_reason =
                FGFX_COMMAND_ISLAND_BREAK_ISLAND_CAPACITY_OVERFLOW;
            }
          return FGFX_OK;
        }

      island = &islands->islands[islands->count];
      memset(island, 0, sizeof(*island));
      island->graph_pass_index = chains->chains[i].graph_pass_index;
      island->first_chain = (uint32_t)i;
      island->first_pass = chains->chains[i].first_pass;
      island->first_op = chains->chains[i].first_op;
      island->estimated_submit_count = 1u;
      island->estimated_context_restart_count =
        islands->count == 0 ? 0u : 1u;
      fgfx_command_island_add_chain(island, &chains->chains[i], false);

      j = i + 1u;
      while (j < chains->count)
        {
          const fgfx_command_chain_t *next = &chains->chains[j];
          fgfx_command_island_break_reason_t reason;

          if (fgfx_command_chain_native(next))
            {
              reason = fgfx_command_island_native_boundary_reason(
                  &chains->chains[j - 1u], next);
              if (reason != FGFX_COMMAND_ISLAND_BREAK_NONE)
                {
                  island->break_reason = reason;
                  break;
                }
              fgfx_command_island_add_chain(island, next, false);
              j++;
              continue;
            }

          if (fgfx_command_chain_fallback(next))
            {
              const fgfx_command_chain_t *after =
                j + 1u < chains->count ? &chains->chains[j + 1u] : NULL;
              reason = fgfx_command_island_bridge_reason(plan, next, after);
              if (reason != FGFX_COMMAND_ISLAND_BREAK_NONE)
                {
                  island->break_reason = reason;
                  break;
                }
              fgfx_command_island_add_chain(island, next, true);
              fgfx_command_island_add_chain(island, after, false);
              j += 2u;
              continue;
            }

          island->break_reason =
            next->kind == FGFX_COMMAND_CHAIN_UNSUPPORTED ?
              FGFX_COMMAND_ISLAND_BREAK_UNSUPPORTED :
              FGFX_COMMAND_ISLAND_BREAK_ORDERED_SOFTWARE;
          break;
        }

      if (j >= chains->count &&
          island->break_reason == FGFX_COMMAND_ISLAND_BREAK_NONE)
        {
          if (chains->chain_overflow)
            {
              island->break_reason =
                FGFX_COMMAND_ISLAND_BREAK_CHAIN_OVERFLOW;
            }
          else if (chains->source_pass_overflow)
            {
              island->break_reason =
                FGFX_COMMAND_ISLAND_BREAK_SOURCE_PLAN_OVERFLOW;
            }
        }

      fgfx_command_island_plan_add_summary(islands, island);
      islands->count++;
      i = j;
    }

  return FGFX_OK;
}
