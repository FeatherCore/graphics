/*
 * FGFX source note / FGFX 源码说明:
 * Command-chain readiness report construction.
 * command chain readiness 报告构建。
 */

#include "fgfx_planner_chain_internal.h"

#include <string.h>

static bool fgfx_command_chain_fallback_bridgeable(
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_command_chain_plan_t *chains,
                                      size_t index)
{
  const fgfx_command_chain_t *previous;
  const fgfx_command_chain_t *chain;
  const fgfx_command_chain_t *next;

  if (plan == NULL || chains == NULL || index >= chains->count ||
      index == 0 || index + 1u >= chains->count)
    {
      return false;
    }

  previous = &chains->chains[index - 1u];
  chain = &chains->chains[index];
  next = &chains->chains[index + 1u];
  return fgfx_command_chain_native(previous) &&
         fgfx_command_chain_fallback(chain) &&
         fgfx_command_island_bridge_reason(plan, chain, next) ==
           FGFX_COMMAND_ISLAND_BREAK_NONE;
}

static fgfx_command_chain_break_detail_t
fgfx_command_chain_break_detail(const fgfx_command_chain_t *chain,
                                bool fallback_bridgeable)
{
  if (chain == NULL)
    {
      return FGFX_COMMAND_CHAIN_BREAK_DETAIL_NONE;
    }

  switch (chain->break_reason)
    {
      case FGFX_COMMAND_CHAIN_BREAK_NONE:
        if (chain->kind == FGFX_COMMAND_CHAIN_UNSUPPORTED)
          {
            return FGFX_COMMAND_CHAIN_BREAK_DETAIL_UNSUPPORTED_OP;
          }
        if (chain->fallback == FGFX_FALLBACK_READBACK_REQUIRED)
          {
            return FGFX_COMMAND_CHAIN_BREAK_DETAIL_REQUIRES_CPU_READBACK;
          }
        return FGFX_COMMAND_CHAIN_BREAK_DETAIL_NONE;

      case FGFX_COMMAND_CHAIN_BREAK_UNSUPPORTED:
        return FGFX_COMMAND_CHAIN_BREAK_DETAIL_UNSUPPORTED_OP;
      case FGFX_COMMAND_CHAIN_BREAK_STATE_NOT_ENCODABLE:
        return FGFX_COMMAND_CHAIN_BREAK_DETAIL_STATE_NOT_ENCODABLE;
      case FGFX_COMMAND_CHAIN_BREAK_BARRIER_REQUIRED:
        return FGFX_COMMAND_CHAIN_BREAK_DETAIL_BARRIER_REQUIRED;
      case FGFX_COMMAND_CHAIN_BREAK_CHAIN_CAPACITY_OVERFLOW:
      case FGFX_COMMAND_CHAIN_BREAK_SOURCE_PLAN_OVERFLOW:
        return FGFX_COMMAND_CHAIN_BREAK_DETAIL_COMMAND_CAPACITY;
      case FGFX_COMMAND_CHAIN_BREAK_ORDERED_SOFTWARE:
        return FGFX_COMMAND_CHAIN_BREAK_DETAIL_SEMANTIC_ORDER_DEPENDENCY;
      case FGFX_COMMAND_CHAIN_BREAK_SOFTWARE_FALLBACK:
        if (chain->fallback == FGFX_FALLBACK_READBACK_REQUIRED)
          {
            return FGFX_COMMAND_CHAIN_BREAK_DETAIL_REQUIRES_CPU_READBACK;
          }
        if (!fallback_bridgeable)
          {
            return FGFX_COMMAND_CHAIN_BREAK_DETAIL_FALLBACK_WORKSPACE_SHORTAGE;
          }
        return FGFX_COMMAND_CHAIN_BREAK_DETAIL_NONE;
      case FGFX_COMMAND_CHAIN_BREAK_OUTCOME_CHANGE:
      case FGFX_COMMAND_CHAIN_BREAK_FALLBACK_KIND_CHANGE:
        return FGFX_COMMAND_CHAIN_BREAK_DETAIL_SEMANTIC_ORDER_DEPENDENCY;
    }

  return FGFX_COMMAND_CHAIN_BREAK_DETAIL_NONE;
}

static void fgfx_command_chain_readiness_plan_add_summary(
                              fgfx_command_chain_readiness_plan_t *plan,
                              const fgfx_command_chain_readiness_t *item)
{
  if (plan == NULL || item == NULL)
    {
      return;
    }

  if (item->submit_candidate)
    {
      plan->submit_candidate_count++;
    }
  if (item->fallback_bridgeable)
    {
      plan->fallback_bridgeable_count++;
    }
  if (item->needs_gpu_read_resource)
    {
      plan->needs_gpu_read_resource_count++;
    }
  if (item->needs_gpu_write_target)
    {
      plan->needs_gpu_write_target_count++;
    }
  if (item->needs_upload_handle)
    {
      plan->needs_upload_handle_count++;
    }
  if (item->needs_barrier)
    {
      plan->needs_barrier_count++;
    }
  if (item->has_readback_risk)
    {
      plan->readback_risk_count++;
    }
  if (item->break_detail ==
      FGFX_COMMAND_CHAIN_BREAK_DETAIL_UNSUPPORTED_OP)
    {
      plan->unsupported_break_count++;
    }
  if (item->cost_pressure.command_capacity > 0)
    {
      plan->command_capacity_pressure_count++;
    }
}

fgfx_status_t fgfx_command_chain_plan_build_readiness_prepared(
                              fgfx_command_chain_readiness_plan_t *readiness,
                              const fgfx_frame_plan_t *plan,
                              const fgfx_display_list_t *list,
                              const fgfx_command_chain_plan_t *chains,
                              const fgfx_command_island_plan_t *islands)
{
  size_t i;

  if (readiness == NULL || plan == NULL || list == NULL ||
      chains == NULL || islands == NULL || plan->passes == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_command_chain_readiness_plan_clear(readiness);
  readiness->chain_overflow = chains->chain_overflow ||
                              islands->chain_overflow;
  readiness->source_plan_overflow = chains->source_pass_overflow ||
                                    islands->source_plan_overflow;

  for (i = 0; i < chains->count; i++)
    {
      const fgfx_command_chain_t *chain = &chains->chains[i];
      fgfx_command_chain_readiness_t *item;
      uint32_t op_end = chain->first_op + chain->op_count;
      uint32_t pass_end = chain->first_pass + chain->pass_count;
      uint32_t resource_binds;
      bool fallback_bridgeable;

      if ((chain->op_count > 0 &&
           (chain->first_op >= list->count ||
            chain->op_count > list->count - chain->first_op)) ||
          (chain->pass_count > 0 &&
           (plan->passes == NULL ||
            chain->first_pass >= plan->passes->count ||
            chain->pass_count > plan->passes->count - chain->first_pass)) ||
          op_end < chain->first_op || pass_end < chain->first_pass)
        {
          return FGFX_ERR_INVALID;
        }

      if (readiness->items == NULL || readiness->count >= readiness->capacity)
        {
          readiness->readiness_overflow = true;
          return FGFX_OK;
        }

      resource_binds = fgfx_command_chain_resource_bind_count(list, chain);
      fallback_bridgeable = fgfx_command_chain_fallback_bridgeable(plan,
                                                                   chains, i);
      item = &readiness->items[readiness->count];
      memset(item, 0, sizeof(*item));
      item->chain_index = (uint32_t)i;
      item->graph_pass_index = chain->graph_pass_index;
      item->first_pass = chain->first_pass;
      item->pass_count = chain->pass_count;
      item->first_op = chain->first_op;
      item->op_count = chain->op_count;
      item->kind = chain->kind;
      item->break_reason = chain->break_reason;
      item->fallback_bridgeable = fallback_bridgeable;
      item->break_detail =
        fgfx_command_chain_break_detail(chain, fallback_bridgeable);
      item->needs_gpu_read_resource = resource_binds > 0;
      item->needs_gpu_write_target =
        chain->kind == FGFX_COMMAND_CHAIN_NATIVE_HARDWARE;
      item->needs_upload_handle = item->needs_gpu_read_resource;
      item->needs_barrier =
        chain->barrier_count > 0 ||
        chain->break_reason == FGFX_COMMAND_CHAIN_BREAK_BARRIER_REQUIRED;
      item->has_readback_risk =
        chain->fallback == FGFX_FALLBACK_READBACK_REQUIRED ||
        item->break_detail ==
          FGFX_COMMAND_CHAIN_BREAK_DETAIL_REQUIRES_CPU_READBACK;
      item->submit_candidate =
        chain->kind == FGFX_COMMAND_CHAIN_NATIVE_HARDWARE &&
        !item->needs_upload_handle &&
        !item->needs_barrier &&
        chain->break_reason !=
          FGFX_COMMAND_CHAIN_BREAK_CHAIN_CAPACITY_OVERFLOW &&
        chain->break_reason !=
          FGFX_COMMAND_CHAIN_BREAK_SOURCE_PLAN_OVERFLOW;
      item->cost_pressure.submit = chain->estimated_submit_count;
      item->cost_pressure.context_restart =
        chain->estimated_context_restart_count;
      item->cost_pressure.resource_bind = resource_binds;
      item->cost_pressure.state_change =
        fgfx_command_chain_state_change_count(list, chain);
      item->cost_pressure.barrier_cache_ownership = chain->barrier_count;
      if (chain->cost.cache_flush_bytes > 0)
        {
          item->cost_pressure.barrier_cache_ownership++;
        }
      if (chain->cost.cache_invalidate_bytes > 0)
        {
          item->cost_pressure.barrier_cache_ownership++;
        }
      item->cost_pressure.fallback_allocation =
        chain->fallback_surface_count;
      item->cost_pressure.fallback_composite =
        chain->synthetic_composite_count;
      if (chain->break_reason ==
            FGFX_COMMAND_CHAIN_BREAK_CHAIN_CAPACITY_OVERFLOW ||
          chain->break_reason ==
            FGFX_COMMAND_CHAIN_BREAK_SOURCE_PLAN_OVERFLOW)
        {
          item->cost_pressure.command_capacity = 1u;
        }

      fgfx_command_chain_readiness_plan_add_summary(readiness, item);
      readiness->count++;
    }

  return FGFX_OK;
}
