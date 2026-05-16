/*
 * FGFX source note / FGFX 源码说明:
 * Fallback placement blockers and summaries.
 * fallback placement blocker 与汇总。
 */

#include "fgfx_planner_fallback_placement_internal.h"

uint32_t fgfx_fallback_placement_blocker_bit(
                              fgfx_fallback_placement_blocker_t blocker)
{
  if (blocker == FGFX_FALLBACK_PLACEMENT_BLOCKER_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)blocker;
}

void fgfx_fallback_placement_add_blocker(
                              fgfx_fallback_placement_t *placement,
                              fgfx_fallback_placement_blocker_t blocker)
{
  if (placement == NULL ||
      blocker == FGFX_FALLBACK_PLACEMENT_BLOCKER_NONE)
    {
      return;
    }

  if (placement->primary_blocker == FGFX_FALLBACK_PLACEMENT_BLOCKER_NONE)
    {
      placement->primary_blocker = blocker;
    }
  placement->blocker_mask |= fgfx_fallback_placement_blocker_bit(blocker);
}

void fgfx_fallback_placement_add_summary(
                              fgfx_fallback_placement_plan_t *plan,
                              const fgfx_fallback_placement_t *placement)
{
  fgfx_fallback_placement_blocker_t blocker;

  if (plan == NULL || placement == NULL)
    {
      return;
    }

  switch (placement->kind)
    {
      case FGFX_FALLBACK_PLACEMENT_ORDERED_DIRECT:
        plan->ordered_direct_count++;
        break;
      case FGFX_FALLBACK_PLACEMENT_INDEPENDENT_PRERENDER:
        plan->independent_prerender_count++;
        break;
      case FGFX_FALLBACK_PLACEMENT_BRIDGED_PRERENDER:
        plan->bridged_prerender_count++;
        break;
      case FGFX_FALLBACK_PLACEMENT_CACHE_REUSE_CANDIDATE:
        plan->cache_reuse_candidate_count++;
        break;
      case FGFX_FALLBACK_PLACEMENT_BLOCKED:
        plan->blocked_count++;
        break;
      case FGFX_FALLBACK_PLACEMENT_NONE:
        break;
    }

  if (placement->bridgeable)
    {
      plan->bridgeable_count++;
    }
  if (placement->pre_renderable)
    {
      plan->pre_renderable_count++;
    }
  if (placement->cacheable)
    {
      plan->cacheable_count++;
    }
  if (placement->preserves_island)
    {
      plan->preserves_island_count++;
    }
  plan->estimated_temporary_bytes += placement->estimated_temporary_bytes;
  plan->synthetic_composite_count += placement->synthetic_composite_count;

  for (blocker = FGFX_FALLBACK_PLACEMENT_BLOCKER_ROLE_EXCLUDED;
       blocker <=
         FGFX_FALLBACK_PLACEMENT_BLOCKER_PLACEMENT_CAPACITY_OVERFLOW;
       blocker = (fgfx_fallback_placement_blocker_t)((uint32_t)blocker + 1u))
    {
      if ((placement->blocker_mask &
           fgfx_fallback_placement_blocker_bit(blocker)) == 0u)
        {
          continue;
        }

      switch (blocker)
        {
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_ROLE_EXCLUDED:
            plan->role_excluded_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_NOT_SOFTWARE_FALLBACK:
            plan->not_software_fallback_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_ORDERED_DEPENDENCY:
            plan->ordered_dependency_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_READBACK_REQUIRED:
            plan->readback_required_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_MISSING_FALLBACK_SURFACE:
            plan->missing_fallback_surface_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_MISSING_SYNTHETIC_COMPOSITE:
            plan->missing_synthetic_composite_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_BRIDGE_TARGET_MISMATCH:
            plan->bridge_target_mismatch_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_WORKSPACE_CAPACITY:
            plan->workspace_capacity_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_BARRIER_REQUIRED:
            plan->barrier_required_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_RESOURCE_CONTRACT_BLOCKER:
            plan->resource_contract_blocker_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_ABSTRACT_LIST_NOT_READY:
            plan->abstract_list_not_ready_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_SOURCE_PLAN_OVERFLOW:
            plan->source_plan_overflow_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_PLACEMENT_CAPACITY_OVERFLOW:
            plan->placement_capacity_overflow_count++;
            break;
          case FGFX_FALLBACK_PLACEMENT_BLOCKER_NONE:
            break;
        }
    }
}
