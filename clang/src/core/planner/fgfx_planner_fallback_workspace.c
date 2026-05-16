/*
 * FGFX source note / FGFX 源码说明:
 * Fallback workspace-budget accounting.
 * fallback workspace-budget 统计。
 */

#include "../fgfx_planner_internal.h"

#include <limits.h>
#include <string.h>

static uint32_t fgfx_fallback_workspace_budget_sat_add(uint32_t lhs,
                                                       uint32_t rhs)
{
  if (UINT32_MAX - lhs < rhs)
    {
      return UINT32_MAX;
    }

  return lhs + rhs;
}

static uint32_t fgfx_fallback_workspace_budget_blocker_bit(
                              fgfx_fallback_workspace_budget_blocker_t
                                blocker)
{
  if (blocker == FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_NONE)
    {
      return 0u;
    }

  return 1u << (uint32_t)blocker;
}

static void fgfx_fallback_workspace_budget_add_blocker(
                              fgfx_fallback_workspace_budget_item_t *item,
                              fgfx_fallback_workspace_budget_blocker_t
                                blocker)
{
  if (item == NULL ||
      blocker == FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_NONE)
    {
      return;
    }

  if (item->primary_blocker ==
      FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_NONE)
    {
      item->primary_blocker = blocker;
    }

  item->blocker_mask |= fgfx_fallback_workspace_budget_blocker_bit(blocker);
}

static bool fgfx_fallback_workspace_budget_has_blocker(
                              const fgfx_fallback_workspace_budget_item_t
                                *item,
                              fgfx_fallback_workspace_budget_blocker_t
                                blocker)
{
  return item != NULL &&
         (item->blocker_mask &
          fgfx_fallback_workspace_budget_blocker_bit(blocker)) != 0u;
}

static void fgfx_fallback_workspace_budget_add_summary(
                              fgfx_fallback_workspace_budget_report_t
                                *report,
                              const fgfx_fallback_workspace_budget_item_t
                                *item)
{
  if (report == NULL || item == NULL)
    {
      return;
    }

  switch (item->status)
    {
      case FGFX_FALLBACK_WORKSPACE_BUDGET_FIT:
        report->fit_count++;
        break;
      case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKED:
        report->blocked_count++;
        break;
      case FGFX_FALLBACK_WORKSPACE_BUDGET_OVER_BUDGET:
        report->over_budget_count++;
        break;
      case FGFX_FALLBACK_WORKSPACE_BUDGET_SKIPPED:
      default:
        report->skipped_count++;
        break;
    }

  if (item->bridgeable)
    {
      report->bridgeable_count++;
    }
  if (item->pre_renderable)
    {
      report->pre_renderable_count++;
    }
  if (item->cacheable)
    {
      report->cacheable_count++;
    }
  if (item->preserves_island)
    {
      report->preserves_island_count++;
    }

  report->estimated_temporary_bytes =
    fgfx_fallback_workspace_budget_sat_add(report->estimated_temporary_bytes,
                                           item->estimated_temporary_bytes);
  report->synthetic_composite_count =
    fgfx_fallback_workspace_budget_sat_add(report->synthetic_composite_count,
                                           item->synthetic_composite_count);

  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_ORDERED_DIRECT))
    {
      report->ordered_direct_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_NOT_WORKSPACE_CANDIDATE))
    {
      report->not_workspace_candidate_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_PLACEMENT_BLOCKED))
    {
      report->placement_blocked_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_TEMPORARY_BYTES))
    {
      report->temporary_bytes_over_budget_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_SYNTHETIC_COMPOSITES))
    {
      report->synthetic_composite_over_budget_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_SOURCE_PLACEMENT_OVERFLOW))
    {
      report->source_placement_overflow_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_SOURCE_PLAN_OVERFLOW))
    {
      report->source_plan_overflow_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_CHAIN_OVERFLOW))
    {
      report->chain_overflow_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_ISLAND_OVERFLOW))
    {
      report->island_overflow_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_REQUIREMENT_OVERFLOW))
    {
      report->requirement_overflow_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_CONTRACT_OVERFLOW))
    {
      report->contract_overflow_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_ABSTRACT_LIST_OVERFLOW))
    {
      report->abstract_list_overflow_count++;
    }
  if (fgfx_fallback_workspace_budget_has_blocker(
        item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_REPORT_CAPACITY_OVERFLOW))
    {
      report->report_capacity_overflow_count++;
    }
}

static bool fgfx_fallback_workspace_budget_push(
                              fgfx_fallback_workspace_budget_report_t
                                *report,
                              const fgfx_fallback_workspace_budget_item_t
                                *item)
{
  if (report == NULL || item == NULL)
    {
      return false;
    }
  if (report->count >= report->capacity)
    {
      report->report_overflow = true;
      report->report_capacity_overflow_count++;
      return false;
    }

  report->items[report->count++] = *item;
  fgfx_fallback_workspace_budget_add_summary(report, item);
  return true;
}

fgfx_status_t fgfx_fallback_placement_plan_build_workspace_budget_prepared(
                              fgfx_fallback_workspace_budget_report_t *report,
                              const fgfx_fallback_workspace_budget_policy_t
                                *policy,
                              const fgfx_fallback_placement_plan_t
                                *placements)
{
  fgfx_fallback_workspace_budget_policy_t budget_policy;
  size_t i;

  if (report == NULL || placements == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_fallback_workspace_budget_report_clear(report);
  budget_policy = policy != NULL ? *policy :
    fgfx_fallback_workspace_budget_policy_default_conservative();

  report->source_placement_overflow = placements->placement_overflow;
  report->source_plan_overflow = placements->source_plan_overflow;
  report->chain_overflow = placements->chain_overflow;
  report->island_overflow = placements->island_overflow;
  report->requirement_overflow = placements->requirement_overflow;
  report->contract_overflow = placements->contract_overflow;
  report->abstract_list_overflow = placements->abstract_list_overflow;

  /*
   * Workspace budgeting copies fallback-placement pressure into a conservative
   * temporary-memory view. It does not allocate fallback surfaces, touch caches,
   * or schedule prerenders.
   *
   * workspace budget 只是把 fallback placement 的压力复制到保守的临时内存视图；
   * 不分配 fallback surface，不访问 cache，也不调度 prerender。
   */
  for (i = 0; i < placements->count; i++)
    {
      const fgfx_fallback_placement_t *placement = &placements->placements[i];
      fgfx_fallback_workspace_budget_item_t item;
      bool workspace_candidate;

      memset(&item, 0, sizeof(item));
      item.source_placement_index = (uint32_t)i;
      item.chain_index = placement->chain_index;
      item.island_index = placement->island_index;
      item.graph_pass_index = placement->graph_pass_index;
      item.first_pass = placement->first_pass;
      item.pass_count = placement->pass_count;
      item.first_op = placement->first_op;
      item.op_count = placement->op_count;
      item.fallback = placement->fallback;
      item.placement_kind = placement->kind;
      item.placement_primary_blocker = placement->primary_blocker;
      item.placement_blocker_mask = placement->blocker_mask;
      item.fallback_surface_index = placement->fallback_surface_index;
      item.synthetic_composite_index = placement->synthetic_composite_index;
      item.cache_hint = placement->cache_hint;
      item.cache_key_stable = placement->cache_key_stable;
      item.bridgeable = placement->bridgeable;
      item.pre_renderable = placement->pre_renderable;
      item.cacheable = placement->cacheable;
      item.preserves_island = placement->preserves_island;
      item.estimated_temporary_bytes = placement->estimated_temporary_bytes;
      item.synthetic_composite_count = placement->synthetic_composite_count;
      item.status = FGFX_FALLBACK_WORKSPACE_BUDGET_SKIPPED;
      item.primary_blocker = FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_NONE;

      if (report->source_placement_overflow)
        {
          fgfx_fallback_workspace_budget_add_blocker(
            &item,
            FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_SOURCE_PLACEMENT_OVERFLOW);
        }
      if (report->source_plan_overflow)
        {
          fgfx_fallback_workspace_budget_add_blocker(
            &item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_SOURCE_PLAN_OVERFLOW);
        }
      if (report->chain_overflow)
        {
          fgfx_fallback_workspace_budget_add_blocker(
            &item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_CHAIN_OVERFLOW);
        }
      if (report->island_overflow)
        {
          fgfx_fallback_workspace_budget_add_blocker(
            &item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_ISLAND_OVERFLOW);
        }
      if (report->requirement_overflow)
        {
          fgfx_fallback_workspace_budget_add_blocker(
            &item,
            FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_REQUIREMENT_OVERFLOW);
        }
      if (report->contract_overflow)
        {
          fgfx_fallback_workspace_budget_add_blocker(
            &item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_CONTRACT_OVERFLOW);
        }
      if (report->abstract_list_overflow)
        {
          fgfx_fallback_workspace_budget_add_blocker(
            &item,
            FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_ABSTRACT_LIST_OVERFLOW);
        }

      workspace_candidate =
        placement->kind == FGFX_FALLBACK_PLACEMENT_BRIDGED_PRERENDER ||
        placement->kind == FGFX_FALLBACK_PLACEMENT_INDEPENDENT_PRERENDER ||
        placement->kind == FGFX_FALLBACK_PLACEMENT_CACHE_REUSE_CANDIDATE;

      if (placement->kind == FGFX_FALLBACK_PLACEMENT_ORDERED_DIRECT)
        {
          item.status = FGFX_FALLBACK_WORKSPACE_BUDGET_SKIPPED;
          fgfx_fallback_workspace_budget_add_blocker(
            &item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_ORDERED_DIRECT);
        }
      else if (placement->kind == FGFX_FALLBACK_PLACEMENT_BLOCKED ||
               placement->blocker_mask != 0u)
        {
          item.status = FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKED;
          fgfx_fallback_workspace_budget_add_blocker(
            &item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_PLACEMENT_BLOCKED);
        }
      else if (!workspace_candidate)
        {
          item.status = FGFX_FALLBACK_WORKSPACE_BUDGET_SKIPPED;
          fgfx_fallback_workspace_budget_add_blocker(
            &item,
            FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_NOT_WORKSPACE_CANDIDATE);
        }
      else if (placement->estimated_temporary_bytes >
               budget_policy.max_temporary_bytes)
        {
          item.status = FGFX_FALLBACK_WORKSPACE_BUDGET_OVER_BUDGET;
          fgfx_fallback_workspace_budget_add_blocker(
            &item, FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_TEMPORARY_BYTES);
        }
      else if (placement->synthetic_composite_count >
               budget_policy.max_synthetic_composites)
        {
          item.status = FGFX_FALLBACK_WORKSPACE_BUDGET_OVER_BUDGET;
          fgfx_fallback_workspace_budget_add_blocker(
            &item,
            FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_SYNTHETIC_COMPOSITES);
        }
      else
        {
          item.status = FGFX_FALLBACK_WORKSPACE_BUDGET_FIT;
        }

      if (!fgfx_fallback_workspace_budget_push(report, &item))
        {
          if (report->count > 0u)
            {
              fgfx_fallback_workspace_budget_add_blocker(
                &report->items[report->count - 1u],
                FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_REPORT_CAPACITY_OVERFLOW);
            }
          return FGFX_OK;
        }
    }

  return FGFX_OK;
}
