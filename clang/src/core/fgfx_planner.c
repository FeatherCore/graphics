/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_planner_internal.h"

#include <string.h>

/*
 * Plan/report init helpers preserve caller-owned storage while clearing counts.
 * This is the central C-side invariant for all analysis scaffolds: callers keep
 * the arrays, FGFX fills partial results, and overflow is reported explicitly.
 *
 * plan/report 初始化会保留调用方拥有的 storage，同时清空计数。所有 C 侧分析
 * scaffold 都遵守这个不变量：数组归调用方所有，FGFX 写入可用的部分结果，
 * overflow 通过显式标志返回。
 */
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

void fgfx_command_chain_plan_init(fgfx_command_chain_plan_t *plan,
                                  fgfx_command_chain_t *storage,
                                  size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->chains = storage;
  plan->capacity = capacity;
}

void fgfx_command_chain_plan_clear(fgfx_command_chain_plan_t *plan)
{
  fgfx_command_chain_t *chains;
  size_t capacity;

  if (plan == NULL)
    {
      return;
    }

  chains = plan->chains;
  capacity = plan->capacity;
  memset(plan, 0, sizeof(*plan));
  plan->chains = chains;
  plan->capacity = capacity;
}

void fgfx_command_island_plan_init(fgfx_command_island_plan_t *plan,
                                   fgfx_command_island_t *storage,
                                   size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->islands = storage;
  plan->capacity = capacity;
}

void fgfx_command_island_plan_clear(fgfx_command_island_plan_t *plan)
{
  fgfx_command_island_t *islands;
  size_t capacity;

  if (plan == NULL)
    {
      return;
    }

  islands = plan->islands;
  capacity = plan->capacity;
  memset(plan, 0, sizeof(*plan));
  plan->islands = islands;
  plan->capacity = capacity;
}

void fgfx_command_chain_readiness_plan_init(
                              fgfx_command_chain_readiness_plan_t *plan,
                              fgfx_command_chain_readiness_t *storage,
                              size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->items = storage;
  plan->capacity = capacity;
}

void fgfx_command_chain_readiness_plan_clear(
                              fgfx_command_chain_readiness_plan_t *plan)
{
  fgfx_command_chain_readiness_t *items;
  size_t capacity;

  if (plan == NULL)
    {
      return;
    }

  items = plan->items;
  capacity = plan->capacity;
  memset(plan, 0, sizeof(*plan));
  plan->items = items;
  plan->capacity = capacity;
}

void fgfx_resource_requirement_manifest_init(
                              fgfx_resource_requirement_manifest_t *manifest,
                              fgfx_resource_requirement_t *storage,
                              size_t capacity)
{
  if (manifest == NULL)
    {
      return;
    }

  memset(manifest, 0, sizeof(*manifest));
  manifest->items = storage;
  manifest->capacity = capacity;
}

void fgfx_resource_requirement_manifest_clear(
                              fgfx_resource_requirement_manifest_t *manifest)
{
  fgfx_resource_requirement_t *items;
  size_t capacity;

  if (manifest == NULL)
    {
      return;
    }

  items = manifest->items;
  capacity = manifest->capacity;
  memset(manifest, 0, sizeof(*manifest));
  manifest->items = items;
  manifest->capacity = capacity;
}

void fgfx_command_island_resource_contract_plan_init(
                              fgfx_command_island_resource_contract_plan_t
                                *plan,
                              fgfx_command_island_resource_contract_t
                                *contract_storage,
                              size_t contract_capacity,
                              fgfx_command_island_resource_requirement_t
                                *requirement_storage,
                              size_t requirement_capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->contracts = contract_storage;
  plan->capacity = contract_capacity;
  plan->requirements = requirement_storage;
  plan->requirement_capacity = requirement_capacity;
}

void fgfx_command_island_resource_contract_plan_clear(
                              fgfx_command_island_resource_contract_plan_t
                                *plan)
{
  fgfx_command_island_resource_contract_t *contracts;
  fgfx_command_island_resource_requirement_t *requirements;
  size_t capacity;
  size_t requirement_capacity;

  if (plan == NULL)
    {
      return;
    }

  contracts = plan->contracts;
  capacity = plan->capacity;
  requirements = plan->requirements;
  requirement_capacity = plan->requirement_capacity;
  memset(plan, 0, sizeof(*plan));
  plan->contracts = contracts;
  plan->capacity = capacity;
  plan->requirements = requirements;
  plan->requirement_capacity = requirement_capacity;
}

void fgfx_abstract_command_list_manifest_init(
                              fgfx_abstract_command_list_manifest_t *manifest,
                              fgfx_abstract_command_list_t *list_storage,
                              size_t list_capacity,
                              fgfx_abstract_command_packet_t *packet_storage,
                              size_t packet_capacity)
{
  if (manifest == NULL)
    {
      return;
    }

  memset(manifest, 0, sizeof(*manifest));
  manifest->lists = list_storage;
  manifest->capacity = list_capacity;
  manifest->packets = packet_storage;
  manifest->packet_capacity = packet_capacity;
}

void fgfx_abstract_command_list_manifest_clear(
                              fgfx_abstract_command_list_manifest_t
                                *manifest)
{
  fgfx_abstract_command_list_t *lists;
  fgfx_abstract_command_packet_t *packets;
  size_t capacity;
  size_t packet_capacity;

  if (manifest == NULL)
    {
      return;
    }

  lists = manifest->lists;
  capacity = manifest->capacity;
  packets = manifest->packets;
  packet_capacity = manifest->packet_capacity;
  memset(manifest, 0, sizeof(*manifest));
  manifest->lists = lists;
  manifest->capacity = capacity;
  manifest->packets = packets;
  manifest->packet_capacity = packet_capacity;
}

fgfx_command_list_capacity_policy_t
fgfx_command_list_capacity_policy_default_conservative(void)
{
  fgfx_command_list_capacity_policy_t policy;

  policy.max_packets = UINT32_MAX;
  policy.max_command_packets = UINT32_MAX;
  policy.max_barrier_packets = UINT32_MAX;
  policy.max_bind_packets = UINT32_MAX;
  policy.max_fallback_bridge_packets = UINT32_MAX;
  policy.max_estimated_bytes = UINT32_MAX;
  return policy;
}

void fgfx_command_list_split_plan_init(
                              fgfx_command_list_split_plan_t *plan,
                              fgfx_command_list_split_segment_t *storage,
                              size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->segments = storage;
  plan->capacity = capacity;
}

void fgfx_command_list_split_plan_clear(
                              fgfx_command_list_split_plan_t *plan)
{
  fgfx_command_list_split_segment_t *segments;
  size_t capacity;

  if (plan == NULL)
    {
      return;
    }

  segments = plan->segments;
  capacity = plan->capacity;
  memset(plan, 0, sizeof(*plan));
  plan->segments = segments;
  plan->capacity = capacity;
}

void fgfx_encode_adapter_report_init(
                              fgfx_encode_adapter_report_t *report,
                              fgfx_encode_adapter_item_t *storage,
                              size_t capacity)
{
  if (report == NULL)
    {
      return;
    }

  memset(report, 0, sizeof(*report));
  report->items = storage;
  report->capacity = capacity;
}

void fgfx_encode_adapter_report_clear(
                              fgfx_encode_adapter_report_t *report)
{
  fgfx_encode_adapter_item_t *items;
  size_t capacity;

  if (report == NULL)
    {
      return;
    }

  items = report->items;
  capacity = report->capacity;
  memset(report, 0, sizeof(*report));
  report->items = items;
  report->capacity = capacity;
}

void fgfx_fallback_placement_plan_init(
                              fgfx_fallback_placement_plan_t *plan,
                              fgfx_fallback_placement_t *storage,
                              size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->placements = storage;
  plan->capacity = capacity;
}

void fgfx_fallback_placement_plan_clear(
                              fgfx_fallback_placement_plan_t *plan)
{
  fgfx_fallback_placement_t *placements;
  size_t capacity;

  if (plan == NULL)
    {
      return;
    }

  placements = plan->placements;
  capacity = plan->capacity;
  memset(plan, 0, sizeof(*plan));
  plan->placements = placements;
  plan->capacity = capacity;
}

fgfx_fallback_workspace_budget_policy_t
fgfx_fallback_workspace_budget_policy_default_conservative(void)
{
  fgfx_fallback_workspace_budget_policy_t policy;

  policy.max_temporary_bytes = UINT32_MAX;
  policy.max_synthetic_composites = UINT32_MAX;
  return policy;
}

void fgfx_fallback_workspace_budget_report_init(
                              fgfx_fallback_workspace_budget_report_t
                                *report,
                              fgfx_fallback_workspace_budget_item_t *storage,
                              size_t capacity)
{
  if (report == NULL)
    {
      return;
    }

  memset(report, 0, sizeof(*report));
  report->items = storage;
  report->capacity = capacity;
}

void fgfx_fallback_workspace_budget_report_clear(
                              fgfx_fallback_workspace_budget_report_t
                                *report)
{
  fgfx_fallback_workspace_budget_item_t *items;
  size_t capacity;

  if (report == NULL)
    {
      return;
    }

  items = report->items;
  capacity = report->capacity;
  memset(report, 0, sizeof(*report));
  report->items = items;
  report->capacity = capacity;
}

void fgfx_capability_rule_report_init(
                              fgfx_capability_rule_report_t *report,
                              fgfx_capability_rule_t *storage,
                              size_t capacity)
{
  if (report == NULL)
    {
      return;
    }

  memset(report, 0, sizeof(*report));
  report->rules = storage;
  report->capacity = capacity;
}

void fgfx_capability_rule_report_clear(
                              fgfx_capability_rule_report_t *report)
{
  fgfx_capability_rule_t *rules;
  size_t capacity;

  if (report == NULL)
    {
      return;
    }

  rules = report->rules;
  capacity = report->capacity;
  memset(report, 0, sizeof(*report));
  report->rules = rules;
  report->capacity = capacity;
}

fgfx_cost_policy_t fgfx_cost_policy_default_conservative(void)
{
  fgfx_cost_policy_t policy;

  memset(&policy, 0, sizeof(policy));
  policy.max_submit = 1u;
  policy.max_context_restart = 1u;
  policy.max_target_switch = 0u;
  policy.max_resource_bind = 0u;
  policy.max_state_change = UINT32_MAX;
  policy.max_barrier_cache_ownership = 0u;
  policy.max_fallback_allocation = 0u;
  policy.max_fallback_composite = 0u;
  policy.max_command_capacity = 0u;
  policy.hardware_candidate = true;
  policy.allow_missing_upload_handle = false;
  policy.allow_required_barrier = false;
  policy.allow_readback_risk = false;
  policy.allow_fallback_bridge_dependency = false;
  return policy;
}

void fgfx_cost_policy_report_init(
                              fgfx_cost_policy_report_t *report,
                              fgfx_cost_policy_decision_t *storage,
                              size_t capacity)
{
  if (report == NULL)
    {
      return;
    }

  memset(report, 0, sizeof(*report));
  report->decisions = storage;
  report->capacity = capacity;
}

void fgfx_cost_policy_report_clear(
                              fgfx_cost_policy_report_t *report)
{
  fgfx_cost_policy_decision_t *decisions;
  size_t capacity;

  if (report == NULL)
    {
      return;
    }

  decisions = report->decisions;
  capacity = report->capacity;
  memset(report, 0, sizeof(*report));
  report->decisions = decisions;
  report->capacity = capacity;
}

void fgfx_dry_run_encode_report_init(
                              fgfx_dry_run_encode_report_t *report,
                              fgfx_dry_run_encode_item_t *storage,
                              size_t capacity)
{
  if (report == NULL)
    {
      return;
    }

  memset(report, 0, sizeof(*report));
  report->items = storage;
  report->capacity = capacity;
}

void fgfx_dry_run_encode_report_clear(
                              fgfx_dry_run_encode_report_t *report)
{
  fgfx_dry_run_encode_item_t *items;
  size_t capacity;

  if (report == NULL)
    {
      return;
    }

  items = report->items;
  capacity = report->capacity;
  memset(report, 0, sizeof(*report));
  report->items = items;
  report->capacity = capacity;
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

static void fgfx_cost_add(fgfx_cost_t *dst, const fgfx_cost_t *src);

static bool fgfx_command_chain_native(const fgfx_command_chain_t *chain)
{
  return chain != NULL &&
         chain->kind == FGFX_COMMAND_CHAIN_NATIVE_HARDWARE;
}

static bool fgfx_command_chain_fallback(const fgfx_command_chain_t *chain)
{
  return chain != NULL &&
         chain->kind == FGFX_COMMAND_CHAIN_SOFTWARE_FALLBACK;
}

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

static fgfx_command_island_break_reason_t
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

static bool fgfx_texture_reads_resource(const fgfx_texture_t *texture)
{
  if (texture == NULL)
    {
      return false;
    }

  return fgfx_texture_has_resource_identity(texture) ||
         fgfx_surface_has_resource_identity(texture->surface);
}

static bool fgfx_material_reads_resource(const fgfx_material_t *material)
{
  if (material == NULL)
    {
      return false;
    }

  return fgfx_material_has_resource_identity(material) ||
         fgfx_texture_reads_resource(material->texture);
}

static uint32_t fgfx_mesh_resource_bind_count(const fgfx_mesh_t *mesh)
{
  uint32_t count = 0;

  if (mesh == NULL)
    {
      return 0;
    }

  if (fgfx_mesh_has_resource_identity(mesh))
    {
      count++;
    }
  if (fgfx_vertex_buffer_has_resource_identity(&mesh->vertex_buffer))
    {
      count++;
    }
  if (mesh->index_buffer != NULL &&
      fgfx_index_buffer_has_resource_identity(mesh->index_buffer))
    {
      count++;
    }

  return count;
}

static uint32_t fgfx_vertex_array_resource_bind_count(
                                      const fgfx_vertex_array_t *array)
{
  if (array == NULL || array->index_buffer == NULL)
    {
      return 0;
    }

  return fgfx_index_buffer_has_resource_identity(array->index_buffer) ? 1u : 0u;
}

static uint32_t fgfx_command_resource_bind_count(const fgfx_command_t *cmd)
{
  uint32_t count = 0;

  if (cmd == NULL)
    {
      return 0;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_BLIT:
        return fgfx_surface_has_resource_identity(cmd->u.blit.src) ? 1u : 0u;
      case FGFX_CMD_BLIT_AFFINE:
        return fgfx_surface_has_resource_identity(cmd->u.blit_affine.src) ?
               1u : 0u;
      case FGFX_CMD_MASK_BLEND:
        return fgfx_surface_has_resource_identity(cmd->u.mask_blend.mask) ?
               1u : 0u;

      case FGFX_CMD_DRAW_VERTICES:
        return fgfx_surface_has_resource_identity(
                 cmd->u.draw_vertices.texture) ? 1u : 0u;
      case FGFX_CMD_DRAW_MESH:
        count += fgfx_mesh_resource_bind_count(cmd->u.draw_mesh.mesh);
        if (fgfx_surface_has_resource_identity(cmd->u.draw_mesh.texture))
          {
            count++;
          }
        return count;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return fgfx_material_reads_resource(
                 cmd->u.draw_vertices_material.material) ? 1u : 0u;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        count += fgfx_mesh_resource_bind_count(cmd->u.draw_mesh_material.mesh);
        if (fgfx_material_reads_resource(
              cmd->u.draw_mesh_material.material))
          {
            count++;
          }
        return count;

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return fgfx_surface_has_resource_identity(
                 cmd->u.draw_vertices_transform.texture) ? 1u : 0u;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        count += fgfx_mesh_resource_bind_count(
                   cmd->u.draw_mesh_transform.mesh);
        if (fgfx_surface_has_resource_identity(
              cmd->u.draw_mesh_transform.texture))
          {
            count++;
          }
        return count;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return fgfx_material_reads_resource(
                 cmd->u.draw_vertices_material_transform.material) ? 1u : 0u;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        count += fgfx_mesh_resource_bind_count(
                   cmd->u.draw_mesh_material_transform.mesh);
        if (fgfx_material_reads_resource(
              cmd->u.draw_mesh_material_transform.material))
          {
            count++;
          }
        return count;

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        count += fgfx_vertex_array_resource_bind_count(
                   cmd->u.draw_vertex_array.array);
        if (fgfx_surface_has_resource_identity(
              cmd->u.draw_vertex_array.texture))
          {
            count++;
          }
        return count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        count += fgfx_vertex_array_resource_bind_count(
                   cmd->u.draw_vertex_array_material.array);
        if (fgfx_material_reads_resource(
              cmd->u.draw_vertex_array_material.material))
          {
            count++;
          }
        return count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        count += fgfx_vertex_array_resource_bind_count(
                   cmd->u.draw_vertex_array_transform.array);
        if (fgfx_surface_has_resource_identity(
              cmd->u.draw_vertex_array_transform.texture))
          {
            count++;
          }
        return count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        count += fgfx_vertex_array_resource_bind_count(
                   cmd->u.draw_vertex_array_material_transform.array);
        if (fgfx_material_reads_resource(
              cmd->u.draw_vertex_array_material_transform.material))
          {
            count++;
          }
        return count;

      default:
        return 0;
    }
}

static uint32_t fgfx_command_chain_resource_bind_count(
                                      const fgfx_display_list_t *list,
                                      const fgfx_command_chain_t *chain)
{
  const fgfx_command_t *commands;
  uint32_t end;
  uint32_t count = 0;
  uint32_t i;

  if (list == NULL || chain == NULL || chain->op_count == 0)
    {
      return 0;
    }

  commands = (const fgfx_command_t *)list->commands;
  end = chain->first_op + chain->op_count;
  for (i = chain->first_op; i < end; i++)
    {
      count += fgfx_command_resource_bind_count(&commands[i]);
    }

  return count;
}

static uint32_t fgfx_command_chain_state_change_count(
                                      const fgfx_display_list_t *list,
                                      const fgfx_command_chain_t *chain)
{
  const fgfx_command_t *commands;
  uint32_t end;
  uint32_t count = 0;
  uint32_t i;

  if (list == NULL || chain == NULL || chain->op_count == 0)
    {
      return 0;
    }

  commands = (const fgfx_command_t *)list->commands;
  end = chain->first_op + chain->op_count;
  for (i = chain->first_op; i < end; i++)
    {
      if (fgfx_cmd_is_state(&commands[i]))
        {
          count++;
        }
    }

  return count;
}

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

static uint32_t fgfx_command_chain_find_island(
                                      const fgfx_command_island_plan_t *islands,
                                      uint32_t chain_index)
{
  size_t i;

  if (islands == NULL)
    {
      return UINT32_MAX;
    }

  for (i = 0; i < islands->count; i++)
    {
      const fgfx_command_island_t *island = &islands->islands[i];
      if (chain_index >= island->first_chain &&
          chain_index - island->first_chain < island->chain_count)
        {
          return (uint32_t)i;
        }
    }

  return UINT32_MAX;
}

static uint32_t fgfx_command_chain_pass_for_op(
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_command_chain_t *chain,
                                      uint32_t op_index)
{
  uint32_t end;
  uint32_t pass_index;

  if (plan == NULL || chain == NULL || plan->passes == NULL ||
      chain->pass_count == 0)
    {
      return chain != NULL ? chain->first_pass : 0u;
    }

  end = chain->first_pass + chain->pass_count;
  for (pass_index = chain->first_pass; pass_index < end; pass_index++)
    {
      const fgfx_render_pass_t *pass = &plan->passes->passes[pass_index];
      if (op_index >= pass->first_op &&
          op_index - pass->first_op < pass->op_count)
        {
          return pass_index;
        }
    }

  return chain->first_pass;
}

static void fgfx_resource_requirement_manifest_add_summary(
                              fgfx_resource_requirement_manifest_t *manifest,
                              const fgfx_resource_requirement_t *item)
{
  if (manifest == NULL || item == NULL)
    {
      return;
    }

  switch (item->kind)
    {
      case FGFX_RESOURCE_REQUIREMENT_GPU_READ_RESOURCE:
        manifest->gpu_read_resource_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_GPU_WRITE_TARGET:
        manifest->gpu_write_target_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_UPLOAD_HANDLE:
        manifest->upload_handle_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_BARRIER:
        manifest->barrier_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_FALLBACK_SURFACE:
        manifest->fallback_surface_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_SYNTHETIC_COMPOSITE:
        manifest->synthetic_composite_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_READBACK_RISK:
        manifest->readback_risk_count++;
        break;
    }

  if (item->anonymous)
    {
      manifest->anonymous_count++;
    }
}

static bool fgfx_resource_requirement_manifest_add(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              fgfx_resource_requirement_kind_t kind,
                              uint64_t resource_id,
                              uint64_t generation,
                              bool anonymous,
                              uint32_t desired_access,
                              uint32_t completed_access,
                              uint32_t barrier_count,
                              uint32_t fallback_surface_count,
                              uint32_t synthetic_composite_count)
{
  fgfx_resource_requirement_t *item;

  if (manifest == NULL)
    {
      return false;
    }

  if (manifest->items == NULL || manifest->count >= manifest->capacity)
    {
      manifest->requirement_overflow = true;
      return false;
    }

  item = &manifest->items[manifest->count];
  memset(item, 0, sizeof(*item));
  item->chain_index = chain_index;
  item->island_index = island_index;
  item->graph_pass_index = chain != NULL ? chain->graph_pass_index : 0u;
  item->pass_index = pass_index;
  item->op_index = op_index;
  item->command_kind = command_kind;
  item->kind = kind;
  item->resource_id = resource_id;
  item->generation = generation;
  item->anonymous = anonymous;
  item->desired_access = desired_access;
  item->completed_access = completed_access;
  item->barrier_count = barrier_count;
  item->fallback_surface_count = fallback_surface_count;
  item->synthetic_composite_count = synthetic_composite_count;
  fgfx_resource_requirement_manifest_add_summary(manifest, item);
  manifest->count++;
  return true;
}

static bool fgfx_resource_requirement_add_ref(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              uint64_t resource_id,
                              uint64_t generation)
{
  if (resource_id == 0 || generation == 0)
    {
      return true;
    }

  return fgfx_resource_requirement_manifest_add(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, FGFX_RESOURCE_REQUIREMENT_GPU_READ_RESOURCE,
           resource_id, generation, false, FGFX_SURFACE_GPU_READ, 0u,
           0u, 0u, 0u) &&
         fgfx_resource_requirement_manifest_add(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, FGFX_RESOURCE_REQUIREMENT_UPLOAD_HANDLE,
           resource_id, generation, false, FGFX_SURFACE_GPU_READ, 0u,
           0u, 0u, 0u);
}

static bool fgfx_resource_requirement_add_surface(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_surface_t *surface)
{
  if (!fgfx_surface_has_resource_identity(surface))
    {
      return true;
    }

  return fgfx_resource_requirement_add_ref(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, surface->resource_id, surface->generation);
}

static bool fgfx_resource_requirement_add_texture(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_texture_t *texture)
{
  if (texture == NULL)
    {
      return true;
    }

  if (fgfx_texture_has_resource_identity(texture))
    {
      return fgfx_resource_requirement_add_ref(
               manifest, chain_index, island_index, chain, pass_index,
               op_index, command_kind, texture->resource_id,
               texture->generation);
    }

  return fgfx_resource_requirement_add_surface(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, texture->surface);
}

static bool fgfx_resource_requirement_add_material(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_material_t *material)
{
  if (material == NULL)
    {
      return true;
    }

  if (fgfx_material_has_resource_identity(material))
    {
      return fgfx_resource_requirement_add_ref(
               manifest, chain_index, island_index, chain, pass_index,
               op_index, command_kind, material->resource_id,
               material->generation);
    }

  return fgfx_resource_requirement_add_texture(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, material->texture);
}

static bool fgfx_resource_requirement_add_mesh(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_mesh_t *mesh)
{
  if (mesh == NULL)
    {
      return true;
    }

  if (fgfx_mesh_has_resource_identity(mesh) &&
      !fgfx_resource_requirement_add_ref(
        manifest, chain_index, island_index, chain, pass_index, op_index,
        command_kind, mesh->resource_id, mesh->generation))
    {
      return false;
    }
  if (fgfx_vertex_buffer_has_resource_identity(&mesh->vertex_buffer) &&
      !fgfx_resource_requirement_add_ref(
        manifest, chain_index, island_index, chain, pass_index, op_index,
        command_kind, mesh->vertex_buffer.resource_id,
        mesh->vertex_buffer.generation))
    {
      return false;
    }
  if (mesh->index_buffer != NULL &&
      fgfx_index_buffer_has_resource_identity(mesh->index_buffer) &&
      !fgfx_resource_requirement_add_ref(
        manifest, chain_index, island_index, chain, pass_index, op_index,
        command_kind, mesh->index_buffer->resource_id,
        mesh->index_buffer->generation))
    {
      return false;
    }

  return true;
}

static bool fgfx_resource_requirement_add_vertex_array(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_vertex_array_t *array)
{
  if (array == NULL || array->index_buffer == NULL ||
      !fgfx_index_buffer_has_resource_identity(array->index_buffer))
    {
      return true;
    }

  return fgfx_resource_requirement_add_ref(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, array->index_buffer->resource_id,
           array->index_buffer->generation);
}

static bool fgfx_resource_requirement_add_command_inputs(
                              fgfx_resource_requirement_manifest_t *manifest,
                              const fgfx_frame_plan_t *plan,
                              const fgfx_command_chain_t *chain,
                              uint32_t chain_index,
                              uint32_t island_index,
                              uint32_t op_index,
                              const fgfx_command_t *cmd)
{
  uint32_t pass_index;
  uint32_t command_kind;

  if (cmd == NULL)
    {
      return true;
    }

  pass_index = fgfx_command_chain_pass_for_op(plan, chain, op_index);
  command_kind = (uint32_t)cmd->kind;
  switch (cmd->kind)
    {
      case FGFX_CMD_BLIT:
        return fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.blit.src);
      case FGFX_CMD_BLIT_AFFINE:
        return fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.blit_affine.src);
      case FGFX_CMD_MASK_BLEND:
        return fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.mask_blend.mask);

      case FGFX_CMD_DRAW_VERTICES:
        return fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_vertices.texture);
      case FGFX_CMD_DRAW_MESH:
        return fgfx_resource_requirement_add_mesh(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_mesh.mesh) &&
               fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_mesh.texture);
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertices_material.material);
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return fgfx_resource_requirement_add_mesh(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_mesh_material.mesh) &&
               fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_mesh_material.material);

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertices_transform.texture);
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return fgfx_resource_requirement_add_mesh(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_mesh_transform.mesh) &&
               fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_mesh_transform.texture);
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertices_material_transform.material);
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return fgfx_resource_requirement_add_mesh(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_mesh_material_transform.mesh) &&
               fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_mesh_material_transform.material);

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return fgfx_resource_requirement_add_vertex_array(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_vertex_array.array) &&
               fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_vertex_array.texture);
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return fgfx_resource_requirement_add_vertex_array(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_material.array) &&
               fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_material.material);
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return fgfx_resource_requirement_add_vertex_array(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_transform.array) &&
               fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_transform.texture);
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return fgfx_resource_requirement_add_vertex_array(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_material_transform.array) &&
               fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_material_transform.material);

      default:
        return true;
    }
}

fgfx_status_t fgfx_command_chain_plan_build_resource_requirements_prepared(
                              fgfx_resource_requirement_manifest_t *manifest,
                              const fgfx_frame_plan_t *plan,
                              const fgfx_display_list_t *list,
                              const fgfx_command_chain_plan_t *chains,
                              const fgfx_command_island_plan_t *islands,
                              const fgfx_command_chain_readiness_plan_t
                                *readiness)
{
  const fgfx_command_t *commands;
  size_t i;

  if (manifest == NULL || plan == NULL || list == NULL || chains == NULL ||
      islands == NULL || readiness == NULL || plan->passes == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_resource_requirement_manifest_clear(manifest);
  manifest->readiness_overflow = readiness->readiness_overflow;
  manifest->chain_overflow = chains->chain_overflow ||
                             islands->chain_overflow ||
                             readiness->chain_overflow;
  manifest->source_plan_overflow = chains->source_pass_overflow ||
                                   islands->source_plan_overflow ||
                                   readiness->source_plan_overflow;
  manifest->fallback_surface_overflow = islands->fallback_surface_overflow;
  manifest->synthetic_composite_overflow =
    islands->synthetic_composite_overflow;

  if (readiness->count != chains->count)
    {
      return FGFX_ERR_INVALID;
    }

  commands = (const fgfx_command_t *)list->commands;
  for (i = 0; i < chains->count; i++)
    {
      const fgfx_command_chain_t *chain = &chains->chains[i];
      const fgfx_command_chain_readiness_t *ready = &readiness->items[i];
      uint32_t island_index = fgfx_command_chain_find_island(islands,
                                                             (uint32_t)i);
      uint32_t pass_index = chain->first_pass;
      uint32_t op_end = chain->first_op + chain->op_count;
      uint32_t pass_end = chain->first_pass + chain->pass_count;
      uint32_t op_index;

      if (ready->chain_index != i)
        {
          return FGFX_ERR_INVALID;
        }
      if ((chain->op_count > 0 &&
           (chain->first_op >= list->count ||
            chain->op_count > list->count - chain->first_op)) ||
          (chain->pass_count > 0 &&
           (chain->first_pass >= plan->passes->count ||
            chain->pass_count > plan->passes->count - chain->first_pass)) ||
          op_end < chain->first_op || pass_end < chain->first_pass)
        {
          return FGFX_ERR_INVALID;
        }

      if (ready->needs_gpu_write_target &&
          !fgfx_resource_requirement_manifest_add(
            manifest, (uint32_t)i, island_index, chain, pass_index,
            chain->first_op, UINT32_MAX,
            FGFX_RESOURCE_REQUIREMENT_GPU_WRITE_TARGET,
            0u, 0u, true, FGFX_SURFACE_GPU_WRITE, 0u, 0u, 0u, 0u))
        {
          return FGFX_OK;
        }

      for (op_index = chain->first_op; op_index < op_end; op_index++)
        {
          if (!fgfx_resource_requirement_add_command_inputs(
                manifest, plan, chain, (uint32_t)i, island_index, op_index,
                &commands[op_index]))
            {
              return FGFX_OK;
            }
        }

      if (ready->needs_barrier &&
          !fgfx_resource_requirement_manifest_add(
            manifest, (uint32_t)i, island_index, chain, pass_index,
            chain->first_op, UINT32_MAX,
            FGFX_RESOURCE_REQUIREMENT_BARRIER, 0u, 0u, true,
            FGFX_SURFACE_GPU_READ | FGFX_SURFACE_GPU_WRITE, 0u,
            chain->barrier_count > 0 ? chain->barrier_count : 1u,
            0u, 0u))
        {
          return FGFX_OK;
        }

      if (chain->fallback_surface_count > 0 &&
          !fgfx_resource_requirement_manifest_add(
            manifest, (uint32_t)i, island_index, chain, pass_index,
            chain->first_op, UINT32_MAX,
            FGFX_RESOURCE_REQUIREMENT_FALLBACK_SURFACE, 0u, 0u, true,
            FGFX_SURFACE_GPU_READ | FGFX_SURFACE_GPU_WRITE, 0u, 0u,
            chain->fallback_surface_count, 0u))
        {
          return FGFX_OK;
        }

      if (chain->synthetic_composite_count > 0 &&
          !fgfx_resource_requirement_manifest_add(
            manifest, (uint32_t)i, island_index, chain, pass_index,
            chain->first_op, UINT32_MAX,
            FGFX_RESOURCE_REQUIREMENT_SYNTHETIC_COMPOSITE, 0u, 0u, true,
            FGFX_SURFACE_GPU_READ | FGFX_SURFACE_GPU_WRITE, 0u, 0u,
            0u, chain->synthetic_composite_count))
        {
          return FGFX_OK;
        }

      if (ready->has_readback_risk &&
          !fgfx_resource_requirement_manifest_add(
            manifest, (uint32_t)i, island_index, chain, pass_index,
            chain->first_op, UINT32_MAX,
            FGFX_RESOURCE_REQUIREMENT_READBACK_RISK, 0u, 0u, true,
            FGFX_SURFACE_CPU_READ, 0u, 0u, 0u, 0u))
        {
          return FGFX_OK;
        }
    }

  return FGFX_OK;
}

static uint32_t fgfx_command_island_contract_blocker_bit(
                              fgfx_command_island_contract_blocker_t blocker)
{
  if (blocker == FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)blocker;
}

static void fgfx_command_island_contract_add_blocker(
                              fgfx_command_island_resource_contract_t
                                *contract,
                              fgfx_command_island_contract_blocker_t blocker)
{
  if (contract == NULL ||
      blocker == FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_NONE)
    {
      return;
    }

  contract->blocker_mask |=
    fgfx_command_island_contract_blocker_bit(blocker);
}

static void fgfx_command_island_contract_add_summary(
                              fgfx_command_island_resource_contract_plan_t
                                *plan,
                              const fgfx_command_island_resource_contract_t
                                *contract)
{
  if (plan == NULL || contract == NULL)
    {
      return;
    }

  plan->gpu_read_resource_count += contract->gpu_read_resource_count;
  plan->gpu_write_target_count += contract->gpu_write_target_count;
  plan->upload_handle_count += contract->upload_handle_count;
  plan->barrier_count += contract->barrier_count;
  plan->fallback_surface_count += contract->fallback_surface_count;
  plan->synthetic_composite_count += contract->synthetic_composite_count;
  plan->readback_risk_count += contract->readback_risk_count;
  plan->anonymous_count += contract->anonymous_count;
  if (contract->bridge_satisfied)
    {
      plan->bridge_satisfied_count++;
    }
  if (contract->submit_precondition_satisfied)
    {
      plan->submit_precondition_satisfied_count++;
    }
}

static void fgfx_command_island_contract_add_requirement_summary(
                              fgfx_command_island_resource_contract_t
                                *contract,
                              const fgfx_resource_requirement_t *requirement)
{
  if (contract == NULL || requirement == NULL)
    {
      return;
    }

  switch (requirement->kind)
    {
      case FGFX_RESOURCE_REQUIREMENT_GPU_READ_RESOURCE:
        contract->gpu_read_resource_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_GPU_WRITE_TARGET:
        contract->gpu_write_target_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_UPLOAD_HANDLE:
        contract->upload_handle_count++;
        fgfx_command_island_contract_add_blocker(
          contract,
          FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_MISSING_UPLOAD_HANDLE);
        break;
      case FGFX_RESOURCE_REQUIREMENT_BARRIER:
        contract->barrier_count += requirement->barrier_count > 0u ?
          requirement->barrier_count : 1u;
        fgfx_command_island_contract_add_blocker(
          contract,
          FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_BARRIER_REQUIRED);
        break;
      case FGFX_RESOURCE_REQUIREMENT_FALLBACK_SURFACE:
        contract->fallback_surface_count +=
          requirement->fallback_surface_count > 0u ?
          requirement->fallback_surface_count : 1u;
        break;
      case FGFX_RESOURCE_REQUIREMENT_SYNTHETIC_COMPOSITE:
        contract->synthetic_composite_count +=
          requirement->synthetic_composite_count > 0u ?
          requirement->synthetic_composite_count : 1u;
        break;
      case FGFX_RESOURCE_REQUIREMENT_READBACK_RISK:
        contract->readback_risk_count++;
        fgfx_command_island_contract_add_blocker(
          contract, FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_READBACK_RISK);
        break;
    }

  if (requirement->anonymous)
    {
      contract->anonymous_count++;
    }
}

static bool fgfx_command_island_contract_copy_requirement(
                              fgfx_command_island_resource_contract_plan_t
                                *plan,
                              fgfx_command_island_resource_contract_t
                                *contract,
                              const fgfx_resource_requirement_t *source,
                              uint32_t source_index)
{
  fgfx_command_island_resource_requirement_t *dst;

  if (plan == NULL || contract == NULL || source == NULL)
    {
      return false;
    }

  if (plan->requirements == NULL ||
      plan->requirement_count >= plan->requirement_capacity)
    {
      plan->requirement_overflow = true;
      fgfx_command_island_contract_add_blocker(
        contract,
        FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_REQUIREMENT_CAPACITY_OVERFLOW);
      return false;
    }

  dst = &plan->requirements[plan->requirement_count];
  memset(dst, 0, sizeof(*dst));
  dst->source_requirement_index = source_index;
  dst->island_index = source->island_index;
  dst->chain_index = source->chain_index;
  dst->graph_pass_index = source->graph_pass_index;
  dst->pass_index = source->pass_index;
  dst->op_index = source->op_index;
  dst->command_kind = source->command_kind;
  dst->kind = source->kind;
  dst->resource_id = source->resource_id;
  dst->generation = source->generation;
  dst->anonymous = source->anonymous;
  dst->desired_access = source->desired_access;
  dst->completed_access = source->completed_access;
  dst->barrier_count = source->barrier_count;
  dst->fallback_surface_count = source->fallback_surface_count;
  dst->synthetic_composite_count = source->synthetic_composite_count;

  plan->requirement_count++;
  contract->requirement_count++;
  fgfx_command_island_contract_add_requirement_summary(contract, source);
  return true;
}

static void fgfx_command_island_contract_add_source_blockers(
                              fgfx_command_island_resource_contract_plan_t
                                *plan,
                              fgfx_command_island_resource_contract_t
                                *contract)
{
  if (plan == NULL || contract == NULL)
    {
      return;
    }

  if (plan->source_requirement_overflow)
    {
      fgfx_command_island_contract_add_blocker(
        contract, FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_REQUIREMENT_OVERFLOW);
    }
  if (plan->island_overflow)
    {
      fgfx_command_island_contract_add_blocker(
        contract, FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_ISLAND_OVERFLOW);
    }
  if (plan->chain_overflow)
    {
      fgfx_command_island_contract_add_blocker(
        contract, FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_CHAIN_OVERFLOW);
    }
  if (plan->source_plan_overflow)
    {
      fgfx_command_island_contract_add_blocker(
        contract, FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_SOURCE_PLAN_OVERFLOW);
    }
  if (plan->fallback_bridge_overflow)
    {
      fgfx_command_island_contract_add_blocker(
        contract,
        FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_FALLBACK_BRIDGE_OVERFLOW);
    }
}

fgfx_status_t fgfx_command_island_plan_build_resource_contracts_prepared(
                              fgfx_command_island_resource_contract_plan_t
                                *contracts,
                              const fgfx_command_chain_plan_t *chains,
                              const fgfx_command_island_plan_t *islands,
                              const fgfx_resource_requirement_manifest_t
                                *requirements)
{
  size_t i;

  if (contracts == NULL || chains == NULL || islands == NULL ||
      requirements == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_command_island_resource_contract_plan_clear(contracts);
  contracts->source_requirement_overflow = requirements->requirement_overflow;
  contracts->island_overflow = islands->island_overflow;
  contracts->chain_overflow = chains->chain_overflow ||
                              islands->chain_overflow ||
                              requirements->chain_overflow;
  contracts->source_plan_overflow = chains->source_pass_overflow ||
                                    islands->source_plan_overflow ||
                                    requirements->source_plan_overflow;
  contracts->fallback_bridge_overflow =
    islands->fallback_surface_overflow ||
    islands->synthetic_composite_overflow ||
    requirements->fallback_surface_overflow ||
    requirements->synthetic_composite_overflow;

  for (i = 0; i < requirements->count; i++)
    {
      const fgfx_resource_requirement_t *requirement =
        &requirements->items[i];
      if (requirement->island_index == UINT32_MAX)
        {
          contracts->unassigned_requirement_count++;
          continue;
        }
      if (requirement->island_index >= islands->count)
        {
          return FGFX_ERR_INVALID;
        }
    }

  for (i = 0; i < islands->count; i++)
    {
      const fgfx_command_island_t *island = &islands->islands[i];
      fgfx_command_island_resource_contract_t *contract;
      size_t j;

      if (contracts->contracts == NULL ||
          contracts->count >= contracts->capacity)
        {
          contracts->contract_overflow = true;
          if (contracts->count > 0)
            {
              fgfx_command_island_contract_add_blocker(
                &contracts->contracts[contracts->count - 1],
                FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_CONTRACT_CAPACITY_OVERFLOW);
            }
          return FGFX_OK;
        }

      contract = &contracts->contracts[contracts->count];
      memset(contract, 0, sizeof(*contract));
      contract->island_index = (uint32_t)i;
      contract->graph_pass_index = island->graph_pass_index;
      contract->first_chain = island->first_chain;
      contract->chain_count = island->chain_count;
      contract->first_pass = island->first_pass;
      contract->pass_count = island->pass_count;
      contract->first_op = island->first_op;
      contract->op_count = island->op_count;
      contract->first_requirement = (uint32_t)contracts->requirement_count;

      fgfx_command_island_contract_add_source_blockers(contracts, contract);

      for (j = 0; j < requirements->count; j++)
        {
          const fgfx_resource_requirement_t *requirement =
            &requirements->items[j];
          if (requirement->island_index != i)
            {
              continue;
            }
          if (!fgfx_command_island_contract_copy_requirement(
                contracts, contract, requirement, (uint32_t)j))
            {
              break;
            }
        }

      contract->bridge_satisfied =
        island->bridged_fallback_count == 0u ||
        (!contracts->fallback_bridge_overflow &&
         contract->fallback_surface_count >= island->fallback_surface_count &&
         contract->synthetic_composite_count >=
           island->synthetic_composite_count);
      if (!contract->bridge_satisfied)
        {
          fgfx_command_island_contract_add_blocker(
            contract,
            FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_MISSING_FALLBACK_BRIDGE);
        }
      contract->submit_precondition_satisfied = contract->blocker_mask == 0u;

      fgfx_command_island_contract_add_summary(contracts, contract);
      contracts->count++;
    }

  return FGFX_OK;
}

static uint32_t fgfx_cost_policy_reason_bit(fgfx_cost_policy_reason_t reason)
{
  if (reason == FGFX_COST_POLICY_REASON_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)reason;
}

static void fgfx_cost_policy_decision_add_reason(
                              fgfx_cost_policy_decision_t *decision,
                              fgfx_cost_policy_reason_t reason)
{
  if (decision == NULL || reason == FGFX_COST_POLICY_REASON_NONE)
    {
      return;
    }
  if (decision->primary_reason == FGFX_COST_POLICY_REASON_NONE)
    {
      decision->primary_reason = reason;
    }
  decision->reason_mask |= fgfx_cost_policy_reason_bit(reason);
}

static uint32_t fgfx_cost_policy_chain_requirement_count(
                              const fgfx_resource_requirement_manifest_t
                                *requirements,
                              uint32_t chain_index)
{
  uint32_t count = 0;
  size_t i;

  if (requirements == NULL)
    {
      return 0;
    }

  for (i = 0; i < requirements->count; i++)
    {
      if (requirements->items[i].chain_index == chain_index)
        {
          count++;
        }
    }

  return count;
}

static void fgfx_cost_policy_report_add_reason_summary(
                              fgfx_cost_policy_report_t *report,
                              fgfx_cost_policy_reason_t reason)
{
  if (report == NULL)
    {
      return;
    }

  switch (reason)
    {
      case FGFX_COST_POLICY_REASON_ROLE_EXCLUDED:
        report->role_excluded_count++;
        break;
      case FGFX_COST_POLICY_REASON_NOT_NATIVE:
        report->not_native_count++;
        break;
      case FGFX_COST_POLICY_REASON_NOT_SUBMIT_CANDIDATE:
        report->not_submit_candidate_count++;
        break;
      case FGFX_COST_POLICY_REASON_MISSING_UPLOAD_HANDLE:
        report->missing_upload_handle_count++;
        break;
      case FGFX_COST_POLICY_REASON_BARRIER_REQUIRED:
        report->barrier_required_count++;
        break;
      case FGFX_COST_POLICY_REASON_READBACK_RISK:
        report->readback_risk_count++;
        break;
      case FGFX_COST_POLICY_REASON_FALLBACK_BRIDGE_REQUIRED:
        report->fallback_bridge_required_count++;
        break;
      case FGFX_COST_POLICY_REASON_COST_SUBMIT:
        report->cost_submit_count++;
        break;
      case FGFX_COST_POLICY_REASON_COST_CONTEXT_RESTART:
        report->cost_context_restart_count++;
        break;
      case FGFX_COST_POLICY_REASON_COST_TARGET_SWITCH:
        report->cost_target_switch_count++;
        break;
      case FGFX_COST_POLICY_REASON_COST_RESOURCE_BIND:
        report->cost_resource_bind_count++;
        break;
      case FGFX_COST_POLICY_REASON_COST_STATE_CHANGE:
        report->cost_state_change_count++;
        break;
      case FGFX_COST_POLICY_REASON_COST_BARRIER_CACHE_OWNERSHIP:
        report->cost_barrier_cache_ownership_count++;
        break;
      case FGFX_COST_POLICY_REASON_COST_FALLBACK_ALLOCATION:
        report->cost_fallback_allocation_count++;
        break;
      case FGFX_COST_POLICY_REASON_COST_FALLBACK_COMPOSITE:
        report->cost_fallback_composite_count++;
        break;
      case FGFX_COST_POLICY_REASON_COST_COMMAND_CAPACITY:
        report->cost_command_capacity_count++;
        break;
      case FGFX_COST_POLICY_REASON_READINESS_OVERFLOW:
        report->readiness_overflow_count++;
        break;
      case FGFX_COST_POLICY_REASON_RESOURCE_REQUIREMENT_OVERFLOW:
        report->resource_requirement_overflow_count++;
        break;
      case FGFX_COST_POLICY_REASON_CHAIN_OVERFLOW:
        report->chain_overflow_count++;
        break;
      case FGFX_COST_POLICY_REASON_SOURCE_PLAN_OVERFLOW:
        report->source_plan_overflow_count++;
        break;
      case FGFX_COST_POLICY_REASON_NONE:
        break;
    }
}

static void fgfx_cost_policy_report_add_summary(
                              fgfx_cost_policy_report_t *report,
                              const fgfx_cost_policy_decision_t *decision)
{
  fgfx_cost_policy_reason_t reason;

  if (report == NULL || decision == NULL)
    {
      return;
    }

  if (decision->accepted)
    {
      report->accepted_count++;
      return;
    }

  report->blocked_count++;
  for (reason = FGFX_COST_POLICY_REASON_ROLE_EXCLUDED;
       reason <= FGFX_COST_POLICY_REASON_SOURCE_PLAN_OVERFLOW;
       reason = (fgfx_cost_policy_reason_t)((uint32_t)reason + 1u))
    {
      if ((decision->reason_mask & fgfx_cost_policy_reason_bit(reason)) != 0u)
        {
          fgfx_cost_policy_report_add_reason_summary(report, reason);
        }
    }
}

static void fgfx_cost_policy_evaluate_pressure(
                              fgfx_cost_policy_decision_t *decision,
                              const fgfx_cost_policy_t *policy)
{
  const fgfx_command_chain_cost_pressure_t *pressure;

  if (decision == NULL || policy == NULL)
    {
      return;
    }

  pressure = &decision->cost_pressure;
  if (pressure->submit > policy->max_submit)
    {
      fgfx_cost_policy_decision_add_reason(
          decision, FGFX_COST_POLICY_REASON_COST_SUBMIT);
    }
  if (pressure->context_restart > policy->max_context_restart)
    {
      fgfx_cost_policy_decision_add_reason(
          decision, FGFX_COST_POLICY_REASON_COST_CONTEXT_RESTART);
    }
  if (pressure->target_switch > policy->max_target_switch)
    {
      fgfx_cost_policy_decision_add_reason(
          decision, FGFX_COST_POLICY_REASON_COST_TARGET_SWITCH);
    }
  if (pressure->resource_bind > policy->max_resource_bind)
    {
      fgfx_cost_policy_decision_add_reason(
          decision, FGFX_COST_POLICY_REASON_COST_RESOURCE_BIND);
    }
  if (pressure->state_change > policy->max_state_change)
    {
      fgfx_cost_policy_decision_add_reason(
          decision, FGFX_COST_POLICY_REASON_COST_STATE_CHANGE);
    }
  if (pressure->barrier_cache_ownership >
      policy->max_barrier_cache_ownership)
    {
      fgfx_cost_policy_decision_add_reason(
          decision, FGFX_COST_POLICY_REASON_COST_BARRIER_CACHE_OWNERSHIP);
    }
  if (pressure->fallback_allocation > policy->max_fallback_allocation)
    {
      fgfx_cost_policy_decision_add_reason(
          decision, FGFX_COST_POLICY_REASON_COST_FALLBACK_ALLOCATION);
    }
  if (pressure->fallback_composite > policy->max_fallback_composite)
    {
      fgfx_cost_policy_decision_add_reason(
          decision, FGFX_COST_POLICY_REASON_COST_FALLBACK_COMPOSITE);
    }
  if (pressure->command_capacity > policy->max_command_capacity)
    {
      fgfx_cost_policy_decision_add_reason(
          decision, FGFX_COST_POLICY_REASON_COST_COMMAND_CAPACITY);
    }
}

fgfx_status_t fgfx_command_chain_evaluate_cost_policy_prepared(
                              fgfx_cost_policy_report_t *report,
                              const fgfx_cost_policy_t *policy,
                              const fgfx_command_chain_plan_t *chains,
                              const fgfx_command_island_plan_t *islands,
                              const fgfx_command_chain_readiness_plan_t
                                *readiness,
                              const fgfx_resource_requirement_manifest_t
                                *requirements)
{
  fgfx_cost_policy_t default_policy;
  size_t i;

  if (report == NULL || chains == NULL || islands == NULL ||
      readiness == NULL || requirements == NULL)
    {
      return FGFX_ERR_INVALID;
    }
  if (readiness->count != chains->count)
    {
      return FGFX_ERR_INVALID;
    }

  default_policy = fgfx_cost_policy_default_conservative();
  if (policy == NULL)
    {
      policy = &default_policy;
    }

  fgfx_cost_policy_report_clear(report);
  report->readiness_overflow = readiness->readiness_overflow;
  report->requirement_overflow = requirements->requirement_overflow;
  report->chain_overflow = chains->chain_overflow ||
                           islands->chain_overflow ||
                           readiness->chain_overflow ||
                           requirements->chain_overflow;
  report->source_plan_overflow = chains->source_pass_overflow ||
                                 islands->source_plan_overflow ||
                                 readiness->source_plan_overflow ||
                                 requirements->source_plan_overflow;

  for (i = 0; i < chains->count; i++)
    {
      const fgfx_command_chain_t *chain = &chains->chains[i];
      const fgfx_command_chain_readiness_t *ready = &readiness->items[i];
      fgfx_cost_policy_decision_t *decision;

      if (ready->chain_index != i)
        {
          return FGFX_ERR_INVALID;
        }
      if (report->decisions == NULL || report->count >= report->capacity)
        {
          report->decision_overflow = true;
          return FGFX_OK;
        }

      decision = &report->decisions[report->count];
      memset(decision, 0, sizeof(*decision));
      decision->chain_index = (uint32_t)i;
      decision->graph_pass_index = chain->graph_pass_index;
      decision->original_submit_candidate = ready->submit_candidate;
      decision->primary_reason = FGFX_COST_POLICY_REASON_NONE;
      decision->needs_upload_handle = ready->needs_upload_handle;
      decision->needs_barrier = ready->needs_barrier;
      decision->has_readback_risk = ready->has_readback_risk;
      decision->fallback_bridgeable = ready->fallback_bridgeable;
      decision->resource_requirement_count =
        fgfx_cost_policy_chain_requirement_count(requirements, (uint32_t)i);
      decision->cost_pressure = ready->cost_pressure;

      if (!policy->hardware_candidate)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_ROLE_EXCLUDED);
        }
      if (chain->kind != FGFX_COMMAND_CHAIN_NATIVE_HARDWARE)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_NOT_NATIVE);
        }
      if (!ready->submit_candidate)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_NOT_SUBMIT_CANDIDATE);
        }
      if (ready->needs_upload_handle &&
          !policy->allow_missing_upload_handle)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_MISSING_UPLOAD_HANDLE);
        }
      if (ready->needs_barrier && !policy->allow_required_barrier)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_BARRIER_REQUIRED);
        }
      if (ready->has_readback_risk && !policy->allow_readback_risk)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_READBACK_RISK);
        }
      if (ready->fallback_bridgeable &&
          !policy->allow_fallback_bridge_dependency)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_FALLBACK_BRIDGE_REQUIRED);
        }
      if (readiness->readiness_overflow)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_READINESS_OVERFLOW);
        }
      if (requirements->requirement_overflow)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_RESOURCE_REQUIREMENT_OVERFLOW);
        }
      if (report->chain_overflow)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_CHAIN_OVERFLOW);
        }
      if (report->source_plan_overflow)
        {
          fgfx_cost_policy_decision_add_reason(
              decision, FGFX_COST_POLICY_REASON_SOURCE_PLAN_OVERFLOW);
        }
      fgfx_cost_policy_evaluate_pressure(decision, policy);

      decision->accepted =
        decision->reason_mask == 0u &&
        policy->hardware_candidate &&
        ready->submit_candidate &&
        chain->kind == FGFX_COMMAND_CHAIN_NATIVE_HARDWARE;
      fgfx_cost_policy_report_add_summary(report, decision);
      report->count++;
    }

  return FGFX_OK;
}

static uint32_t fgfx_dry_run_encode_blocker_bit(
                              fgfx_dry_run_encode_blocker_t blocker)
{
  if (blocker == FGFX_DRY_RUN_ENCODE_BLOCKER_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)blocker;
}

static void fgfx_dry_run_encode_item_add_blocker(
                              fgfx_dry_run_encode_item_t *item,
                              fgfx_dry_run_encode_blocker_t blocker)
{
  if (item == NULL || blocker == FGFX_DRY_RUN_ENCODE_BLOCKER_NONE)
    {
      return;
    }
  if (item->primary_blocker == FGFX_DRY_RUN_ENCODE_BLOCKER_NONE)
    {
      item->primary_blocker = blocker;
    }
  item->blocker_mask |= fgfx_dry_run_encode_blocker_bit(blocker);
}

static void fgfx_dry_run_encode_add_blocker_summary(
                              fgfx_dry_run_encode_report_t *report,
                              fgfx_dry_run_encode_blocker_t blocker)
{
  if (report == NULL)
    {
      return;
    }

  switch (blocker)
    {
      case FGFX_DRY_RUN_ENCODE_BLOCKER_ROLE_EXCLUDED:
        report->role_excluded_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_NOT_NATIVE:
        report->not_native_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_COST_POLICY_BLOCKED:
        report->cost_policy_blocked_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_MISSING_UPLOAD_HANDLE:
        report->missing_upload_handle_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_BARRIER_REQUIRED:
        report->barrier_required_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_READBACK_RISK:
        report->readback_risk_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_FALLBACK_BRIDGE_REQUIRED:
        report->fallback_bridge_required_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_CAPABILITY_BLOCKER:
        report->capability_blocker_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_RESOURCE_REQUIREMENT_BLOCKER:
        report->resource_requirement_blocker_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_COMMAND_LIST_UNAVAILABLE:
        report->command_list_unavailable_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_COMMAND_CAPACITY:
        report->command_capacity_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_STATE_NOT_ENCODABLE:
        report->state_not_encodable_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_UNSUPPORTED_OP:
        report->unsupported_op_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_VALIDATION_FAILED:
        report->validation_failed_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_SOURCE_OVERFLOW:
        report->source_overflow_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_REPORT_OVERFLOW:
        report->report_overflow_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKER_NONE:
        break;
    }
}

static void fgfx_dry_run_encode_add_cost_reason(
                              fgfx_dry_run_encode_item_t *item,
                              fgfx_cost_policy_reason_t reason)
{
  if (item == NULL)
    {
      return;
    }

  switch (reason)
    {
      case FGFX_COST_POLICY_REASON_ROLE_EXCLUDED:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_ROLE_EXCLUDED);
        break;
      case FGFX_COST_POLICY_REASON_NOT_NATIVE:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_NOT_NATIVE);
        break;
      case FGFX_COST_POLICY_REASON_MISSING_UPLOAD_HANDLE:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_MISSING_UPLOAD_HANDLE);
        break;
      case FGFX_COST_POLICY_REASON_BARRIER_REQUIRED:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_BARRIER_REQUIRED);
        break;
      case FGFX_COST_POLICY_REASON_READBACK_RISK:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_READBACK_RISK);
        break;
      case FGFX_COST_POLICY_REASON_FALLBACK_BRIDGE_REQUIRED:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_FALLBACK_BRIDGE_REQUIRED);
        break;
      case FGFX_COST_POLICY_REASON_COST_COMMAND_CAPACITY:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_COMMAND_CAPACITY);
        break;
      case FGFX_COST_POLICY_REASON_READINESS_OVERFLOW:
      case FGFX_COST_POLICY_REASON_RESOURCE_REQUIREMENT_OVERFLOW:
      case FGFX_COST_POLICY_REASON_CHAIN_OVERFLOW:
      case FGFX_COST_POLICY_REASON_SOURCE_PLAN_OVERFLOW:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_SOURCE_OVERFLOW);
        break;
      case FGFX_COST_POLICY_REASON_NOT_SUBMIT_CANDIDATE:
      case FGFX_COST_POLICY_REASON_COST_SUBMIT:
      case FGFX_COST_POLICY_REASON_COST_CONTEXT_RESTART:
      case FGFX_COST_POLICY_REASON_COST_TARGET_SWITCH:
      case FGFX_COST_POLICY_REASON_COST_RESOURCE_BIND:
      case FGFX_COST_POLICY_REASON_COST_STATE_CHANGE:
      case FGFX_COST_POLICY_REASON_COST_BARRIER_CACHE_OWNERSHIP:
      case FGFX_COST_POLICY_REASON_COST_FALLBACK_ALLOCATION:
      case FGFX_COST_POLICY_REASON_COST_FALLBACK_COMPOSITE:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_COST_POLICY_BLOCKED);
        break;
      case FGFX_COST_POLICY_REASON_NONE:
        break;
    }
}

static void fgfx_dry_run_encode_add_capability_blocker(
                              fgfx_dry_run_encode_item_t *item,
                              fgfx_capability_blocker_t blocker)
{
  if (item == NULL || blocker == FGFX_CAPABILITY_BLOCKER_NONE)
    {
      return;
    }

  fgfx_dry_run_encode_item_add_blocker(
      item, FGFX_DRY_RUN_ENCODE_BLOCKER_CAPABILITY_BLOCKER);
  switch (blocker)
    {
      case FGFX_CAPABILITY_BLOCKER_COMMAND_LIST_UNAVAILABLE:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_COMMAND_LIST_UNAVAILABLE);
        break;
      case FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_STATE_NOT_ENCODABLE);
        break;
      case FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_VALIDATION_FAILED);
        break;
      case FGFX_CAPABILITY_BLOCKER_PROFILE_DISABLED:
      case FGFX_CAPABILITY_BLOCKER_OP_UNSUPPORTED:
      case FGFX_CAPABILITY_BLOCKER_SOURCE_FORMAT_UNSUPPORTED:
      case FGFX_CAPABILITY_BLOCKER_TARGET_FORMAT_UNSUPPORTED:
      case FGFX_CAPABILITY_BLOCKER_BLEND_MODE_UNSUPPORTED:
      case FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE:
      case FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED:
      case FGFX_CAPABILITY_BLOCKER_MATERIAL_UNSUPPORTED:
      case FGFX_CAPABILITY_BLOCKER_VERTEX_LAYOUT_UNSUPPORTED:
      case FGFX_CAPABILITY_BLOCKER_TEXTURE_FEEDBACK_UNSUPPORTED:
        fgfx_dry_run_encode_item_add_blocker(
            item, FGFX_DRY_RUN_ENCODE_BLOCKER_UNSUPPORTED_OP);
        break;
      case FGFX_CAPABILITY_BLOCKER_NONE:
        break;
    }
}

static void fgfx_dry_run_encode_add_cost_policy_blockers(
                              fgfx_dry_run_encode_item_t *item,
                              const fgfx_cost_policy_decision_t *decision)
{
  fgfx_cost_policy_reason_t reason;

  if (item == NULL || decision == NULL)
    {
      return;
    }

  if (!decision->accepted)
    {
      fgfx_dry_run_encode_item_add_blocker(
          item, FGFX_DRY_RUN_ENCODE_BLOCKER_COST_POLICY_BLOCKED);
    }

  for (reason = FGFX_COST_POLICY_REASON_ROLE_EXCLUDED;
       reason <= FGFX_COST_POLICY_REASON_SOURCE_PLAN_OVERFLOW;
       reason = (fgfx_cost_policy_reason_t)((uint32_t)reason + 1u))
    {
      if ((decision->reason_mask & fgfx_cost_policy_reason_bit(reason)) != 0u)
        {
          fgfx_dry_run_encode_add_cost_reason(item, reason);
        }
    }
}

static uint32_t fgfx_dry_run_encode_requirement_count(
                              const fgfx_resource_requirement_manifest_t
                                *requirements,
                              uint32_t chain_index)
{
  uint32_t count = 0;
  size_t i;

  for (i = 0; i < requirements->count; i++)
    {
      if (requirements->items[i].chain_index == chain_index)
        {
          count++;
        }
    }

  return count;
}

static void fgfx_dry_run_encode_add_requirement_blockers(
                              fgfx_dry_run_encode_item_t *item,
                              const fgfx_resource_requirement_manifest_t
                                *requirements,
                              uint32_t chain_index)
{
  size_t i;

  if (item == NULL || requirements == NULL)
    {
      return;
    }

  for (i = 0; i < requirements->count; i++)
    {
      const fgfx_resource_requirement_t *requirement =
        &requirements->items[i];
      if (requirement->chain_index != chain_index)
        {
          continue;
        }
      switch (requirement->kind)
        {
          case FGFX_RESOURCE_REQUIREMENT_UPLOAD_HANDLE:
            fgfx_dry_run_encode_item_add_blocker(
                item,
                FGFX_DRY_RUN_ENCODE_BLOCKER_RESOURCE_REQUIREMENT_BLOCKER);
            fgfx_dry_run_encode_item_add_blocker(
                item,
                FGFX_DRY_RUN_ENCODE_BLOCKER_MISSING_UPLOAD_HANDLE);
            break;
          case FGFX_RESOURCE_REQUIREMENT_BARRIER:
            fgfx_dry_run_encode_item_add_blocker(
                item,
                FGFX_DRY_RUN_ENCODE_BLOCKER_RESOURCE_REQUIREMENT_BLOCKER);
            fgfx_dry_run_encode_item_add_blocker(
                item, FGFX_DRY_RUN_ENCODE_BLOCKER_BARRIER_REQUIRED);
            break;
          case FGFX_RESOURCE_REQUIREMENT_READBACK_RISK:
            fgfx_dry_run_encode_item_add_blocker(
                item,
                FGFX_DRY_RUN_ENCODE_BLOCKER_RESOURCE_REQUIREMENT_BLOCKER);
            fgfx_dry_run_encode_item_add_blocker(
                item, FGFX_DRY_RUN_ENCODE_BLOCKER_READBACK_RISK);
            break;
          case FGFX_RESOURCE_REQUIREMENT_FALLBACK_SURFACE:
          case FGFX_RESOURCE_REQUIREMENT_SYNTHETIC_COMPOSITE:
            fgfx_dry_run_encode_item_add_blocker(
                item,
                FGFX_DRY_RUN_ENCODE_BLOCKER_FALLBACK_BRIDGE_REQUIRED);
            break;
          case FGFX_RESOURCE_REQUIREMENT_GPU_READ_RESOURCE:
          case FGFX_RESOURCE_REQUIREMENT_GPU_WRITE_TARGET:
            break;
        }
    }
}

static bool fgfx_dry_run_encode_rule_in_chain(
                              const fgfx_capability_rule_t *rule,
                              const fgfx_command_chain_t *chain)
{
  if (rule == NULL || chain == NULL)
    {
      return false;
    }
  if (rule->graph_pass_index != chain->graph_pass_index)
    {
      return false;
    }
  return rule->op_index >= chain->first_op &&
         rule->op_index - chain->first_op < chain->op_count;
}

static void fgfx_dry_run_encode_add_capability_blockers(
                              fgfx_dry_run_encode_item_t *item,
                              const fgfx_capability_rule_report_t *rules,
                              const fgfx_command_chain_t *chain)
{
  size_t i;

  if (item == NULL || rules == NULL || chain == NULL)
    {
      return;
    }

  for (i = 0; i < rules->count; i++)
    {
      const fgfx_capability_rule_t *rule = &rules->rules[i];
      if (!fgfx_dry_run_encode_rule_in_chain(rule, chain))
        {
          continue;
        }
      item->capability_blocker_mask |= rule->blocker_mask;
      if (!rule->native_supported)
        {
          fgfx_dry_run_encode_item_add_blocker(
              item, FGFX_DRY_RUN_ENCODE_BLOCKER_CAPABILITY_BLOCKER);
        }
      fgfx_dry_run_encode_add_capability_blocker(item,
                                                rule->primary_blocker);
    }
}

static void fgfx_dry_run_encode_add_overflow_blockers(
                              fgfx_dry_run_encode_item_t *item,
                              const fgfx_dry_run_encode_report_t *report)
{
  if (item == NULL || report == NULL)
    {
      return;
    }
  if (report->readiness_overflow || report->requirement_overflow ||
      report->capability_rule_overflow || report->cost_policy_overflow ||
      report->chain_overflow || report->source_plan_overflow)
    {
      fgfx_dry_run_encode_item_add_blocker(
          item, FGFX_DRY_RUN_ENCODE_BLOCKER_SOURCE_OVERFLOW);
    }
}

static void fgfx_dry_run_encode_add_item_summary(
                              fgfx_dry_run_encode_report_t *report,
                              const fgfx_dry_run_encode_item_t *item)
{
  fgfx_dry_run_encode_blocker_t blocker;

  if (report == NULL || item == NULL)
    {
      return;
    }

  switch (item->status)
    {
      case FGFX_DRY_RUN_ENCODE_ENCODED:
        report->encoded_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_BLOCKED:
        report->blocked_count++;
        break;
      case FGFX_DRY_RUN_ENCODE_SKIPPED:
        report->skipped_count++;
        break;
    }

  for (blocker = FGFX_DRY_RUN_ENCODE_BLOCKER_ROLE_EXCLUDED;
       blocker <= FGFX_DRY_RUN_ENCODE_BLOCKER_REPORT_OVERFLOW;
       blocker = (fgfx_dry_run_encode_blocker_t)((uint32_t)blocker + 1u))
    {
      if ((item->blocker_mask &
           fgfx_dry_run_encode_blocker_bit(blocker)) != 0u)
        {
          fgfx_dry_run_encode_add_blocker_summary(report, blocker);
        }
    }
  report->estimated_command_count += item->estimated_command_count;
  report->estimated_command_bytes += item->estimated_command_bytes;
}

fgfx_status_t fgfx_command_chain_dry_run_encode_prepared(
                              fgfx_dry_run_encode_report_t *report,
                              const fgfx_command_chain_plan_t *chains,
                              const fgfx_command_island_plan_t *islands,
                              const fgfx_command_chain_readiness_plan_t
                                *readiness,
                              const fgfx_resource_requirement_manifest_t
                                *requirements,
                              const fgfx_capability_rule_report_t
                                *capability_rules,
                              const fgfx_cost_policy_report_t
                                *cost_policy)
{
  size_t i;

  if (report == NULL || chains == NULL || islands == NULL ||
      readiness == NULL || requirements == NULL ||
      capability_rules == NULL || cost_policy == NULL)
    {
      return FGFX_ERR_INVALID;
    }
  if (readiness->count != chains->count ||
      cost_policy->count != chains->count)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_dry_run_encode_report_clear(report);
  report->readiness_overflow = readiness->readiness_overflow;
  report->requirement_overflow = requirements->requirement_overflow;
  report->capability_rule_overflow = capability_rules->rule_overflow;
  report->cost_policy_overflow = cost_policy->decision_overflow;
  report->chain_overflow = chains->chain_overflow ||
                           islands->chain_overflow ||
                           readiness->chain_overflow ||
                           requirements->chain_overflow ||
                           cost_policy->chain_overflow;
  report->source_plan_overflow = chains->source_pass_overflow ||
                                 islands->source_plan_overflow ||
                                 readiness->source_plan_overflow ||
                                 requirements->source_plan_overflow ||
                                 capability_rules->source_pass_overflow ||
                                 cost_policy->source_plan_overflow;

  for (i = 0; i < chains->count; i++)
    {
      const fgfx_command_chain_t *chain = &chains->chains[i];
      const fgfx_command_chain_readiness_t *ready = &readiness->items[i];
      const fgfx_cost_policy_decision_t *decision =
        &cost_policy->decisions[i];
      fgfx_dry_run_encode_item_t *item;
      bool role_excluded;
      bool not_native;

      if (ready->chain_index != i || decision->chain_index != i)
        {
          return FGFX_ERR_INVALID;
        }
      if (report->items == NULL || report->count >= report->capacity)
        {
          report->item_overflow = true;
          report->report_overflow_count++;
          return FGFX_OK;
        }

      item = &report->items[report->count];
      memset(item, 0, sizeof(*item));
      item->chain_index = (uint32_t)i;
      item->graph_pass_index = chain->graph_pass_index;
      item->first_pass = chain->first_pass;
      item->pass_count = chain->pass_count;
      item->first_op = chain->first_op;
      item->op_count = chain->op_count;
      item->primary_blocker = FGFX_DRY_RUN_ENCODE_BLOCKER_NONE;
      item->cost_policy_accepted = decision->accepted;
      item->cost_policy_reason_mask = decision->reason_mask;
      item->resource_requirement_count =
        fgfx_dry_run_encode_requirement_count(requirements, (uint32_t)i);
      item->cost_pressure = decision->cost_pressure;
      item->estimated_command_count =
        chain->op_count + chain->barrier_count +
        chain->fallback_surface_count + chain->synthetic_composite_count +
        item->cost_pressure.resource_bind + item->cost_pressure.state_change;
      item->estimated_command_bytes = item->estimated_command_count * 16u;

      fgfx_dry_run_encode_add_cost_policy_blockers(item, decision);
      fgfx_dry_run_encode_add_requirement_blockers(item, requirements,
                                                  (uint32_t)i);
      fgfx_dry_run_encode_add_capability_blockers(item, capability_rules,
                                                 chain);
      fgfx_dry_run_encode_add_overflow_blockers(item, report);

      role_excluded =
        (item->blocker_mask &
         fgfx_dry_run_encode_blocker_bit(
           FGFX_DRY_RUN_ENCODE_BLOCKER_ROLE_EXCLUDED)) != 0u;
      not_native =
        chain->kind != FGFX_COMMAND_CHAIN_NATIVE_HARDWARE ||
        (item->blocker_mask &
         fgfx_dry_run_encode_blocker_bit(
           FGFX_DRY_RUN_ENCODE_BLOCKER_NOT_NATIVE)) != 0u;

      if (item->blocker_mask == 0u && decision->accepted &&
          chain->kind == FGFX_COMMAND_CHAIN_NATIVE_HARDWARE)
        {
          item->status = FGFX_DRY_RUN_ENCODE_ENCODED;
        }
      else if (role_excluded || not_native)
        {
          item->status = FGFX_DRY_RUN_ENCODE_SKIPPED;
        }
      else
        {
          item->status = FGFX_DRY_RUN_ENCODE_BLOCKED;
        }

      fgfx_dry_run_encode_add_item_summary(report, item);
      report->count++;
    }

  return FGFX_OK;
}

static uint32_t fgfx_abstract_command_list_blocker_bit(
                              fgfx_abstract_command_list_blocker_t blocker)
{
  if (blocker == FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)blocker;
}

static void fgfx_abstract_command_list_add_blocker(
                              fgfx_abstract_command_list_t *list,
                              fgfx_abstract_command_list_blocker_t blocker)
{
  if (list == NULL || blocker == FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_NONE)
    {
      return;
    }
  if (list->primary_blocker == FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_NONE)
    {
      list->primary_blocker = blocker;
    }
  list->blocker_mask |= fgfx_abstract_command_list_blocker_bit(blocker);
}

static fgfx_abstract_command_packet_kind_t
fgfx_abstract_command_packet_kind_from_requirement(
                              fgfx_resource_requirement_kind_t kind)
{
  switch (kind)
    {
      case FGFX_RESOURCE_REQUIREMENT_GPU_WRITE_TARGET:
        return FGFX_ABSTRACT_COMMAND_PACKET_BIND_TARGET;
      case FGFX_RESOURCE_REQUIREMENT_GPU_READ_RESOURCE:
      case FGFX_RESOURCE_REQUIREMENT_UPLOAD_HANDLE:
        return FGFX_ABSTRACT_COMMAND_PACKET_BIND_RESOURCE;
      case FGFX_RESOURCE_REQUIREMENT_BARRIER:
        return FGFX_ABSTRACT_COMMAND_PACKET_BARRIER;
      case FGFX_RESOURCE_REQUIREMENT_FALLBACK_SURFACE:
        return FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_SURFACE;
      case FGFX_RESOURCE_REQUIREMENT_SYNTHETIC_COMPOSITE:
        return FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_COMPOSITE;
      case FGFX_RESOURCE_REQUIREMENT_READBACK_RISK:
        return FGFX_ABSTRACT_COMMAND_PACKET_READBACK_BLOCKER;
    }
  return FGFX_ABSTRACT_COMMAND_PACKET_COMMAND;
}

static void fgfx_abstract_command_list_add_packet_summary(
                              fgfx_abstract_command_list_manifest_t *manifest,
                              fgfx_abstract_command_list_t *list,
                              fgfx_abstract_command_packet_kind_t kind)
{
  switch (kind)
    {
      case FGFX_ABSTRACT_COMMAND_PACKET_BIND_TARGET:
        list->bind_target_count++;
        manifest->bind_target_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_BIND_RESOURCE:
        list->bind_resource_count++;
        manifest->bind_resource_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_BARRIER:
        list->barrier_count++;
        manifest->barrier_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_COMMAND:
        list->command_count++;
        manifest->command_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_SURFACE:
        list->fallback_surface_count++;
        manifest->fallback_surface_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_COMPOSITE:
        list->fallback_composite_count++;
        manifest->fallback_composite_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_READBACK_BLOCKER:
        list->readback_blocker_count++;
        manifest->readback_blocker_count++;
        break;
    }
  list->estimated_packet_count++;
  list->estimated_packet_bytes += 16u;
  manifest->estimated_packet_count++;
  manifest->estimated_packet_bytes += 16u;
}

static bool fgfx_abstract_command_list_add_packet(
                              fgfx_abstract_command_list_manifest_t *manifest,
                              fgfx_abstract_command_list_t *list,
                              fgfx_abstract_command_packet_kind_t kind,
                              uint32_t island_index,
                              uint32_t chain_index,
                              uint32_t graph_pass_index,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              uint32_t source_requirement_index,
                              uint64_t resource_id,
                              uint64_t generation,
                              bool anonymous,
                              uint32_t desired_access,
                              uint32_t completed_access)
{
  fgfx_abstract_command_packet_t *packet;

  if (manifest == NULL || list == NULL)
    {
      return false;
    }
  if (manifest->packets == NULL ||
      manifest->packet_count >= manifest->packet_capacity)
    {
      manifest->packet_overflow = true;
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_PACKET_CAPACITY_OVERFLOW);
      return false;
    }

  packet = &manifest->packets[manifest->packet_count];
  memset(packet, 0, sizeof(*packet));
  packet->list_index = (uint32_t)manifest->count;
  packet->island_index = island_index;
  packet->chain_index = chain_index;
  packet->graph_pass_index = graph_pass_index;
  packet->pass_index = pass_index;
  packet->op_index = op_index;
  packet->command_kind = command_kind;
  packet->source_requirement_index = source_requirement_index;
  packet->kind = kind;
  packet->resource_id = resource_id;
  packet->generation = generation;
  packet->anonymous = anonymous;
  packet->desired_access = desired_access;
  packet->completed_access = completed_access;
  manifest->packet_count++;
  list->packet_count++;
  fgfx_abstract_command_list_add_packet_summary(manifest, list, kind);
  return true;
}

static void fgfx_abstract_command_list_add_contract_blockers(
                              fgfx_abstract_command_list_t *list,
                              uint32_t contract_blocker_mask)
{
  if (contract_blocker_mask == 0u)
    {
      return;
    }

  fgfx_abstract_command_list_add_blocker(
    list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_RESOURCE_CONTRACT_BLOCKER);
  if ((contract_blocker_mask &
       fgfx_command_island_contract_blocker_bit(
         FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_MISSING_UPLOAD_HANDLE)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_MISSING_UPLOAD_HANDLE);
    }
  if ((contract_blocker_mask &
       fgfx_command_island_contract_blocker_bit(
         FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_BARRIER_REQUIRED)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_BARRIER_REQUIRED);
    }
  if ((contract_blocker_mask &
       fgfx_command_island_contract_blocker_bit(
         FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_READBACK_RISK)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_READBACK_RISK);
    }
  if ((contract_blocker_mask &
       (fgfx_command_island_contract_blocker_bit(
          FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_MISSING_FALLBACK_BRIDGE) |
        fgfx_command_island_contract_blocker_bit(
          FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_FALLBACK_BRIDGE_OVERFLOW))) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_FALLBACK_BRIDGE_REQUIRED);
    }
  if ((contract_blocker_mask &
       (fgfx_command_island_contract_blocker_bit(
          FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_REQUIREMENT_OVERFLOW) |
        fgfx_command_island_contract_blocker_bit(
          FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_ISLAND_OVERFLOW) |
        fgfx_command_island_contract_blocker_bit(
          FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_CHAIN_OVERFLOW) |
        fgfx_command_island_contract_blocker_bit(
          FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_SOURCE_PLAN_OVERFLOW) |
        fgfx_command_island_contract_blocker_bit(
          FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_CONTRACT_CAPACITY_OVERFLOW) |
        fgfx_command_island_contract_blocker_bit(
          FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_REQUIREMENT_CAPACITY_OVERFLOW))) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_SOURCE_OVERFLOW);
    }
}

static void fgfx_abstract_command_list_add_dry_run_blockers(
                              fgfx_abstract_command_list_t *list,
                              const fgfx_dry_run_encode_item_t *dry_run)
{
  if (dry_run == NULL)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_SOURCE_OVERFLOW);
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_DRY_RUN_NOT_ENCODED);
      return;
    }
  if (dry_run->status != FGFX_DRY_RUN_ENCODE_ENCODED)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_DRY_RUN_NOT_ENCODED);
    }
  if ((dry_run->blocker_mask &
       fgfx_dry_run_encode_blocker_bit(
         FGFX_DRY_RUN_ENCODE_BLOCKER_ROLE_EXCLUDED)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_ROLE_EXCLUDED);
    }
  if ((dry_run->blocker_mask &
       fgfx_dry_run_encode_blocker_bit(
         FGFX_DRY_RUN_ENCODE_BLOCKER_MISSING_UPLOAD_HANDLE)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_MISSING_UPLOAD_HANDLE);
    }
  if ((dry_run->blocker_mask &
       fgfx_dry_run_encode_blocker_bit(
         FGFX_DRY_RUN_ENCODE_BLOCKER_BARRIER_REQUIRED)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_BARRIER_REQUIRED);
    }
  if ((dry_run->blocker_mask &
       fgfx_dry_run_encode_blocker_bit(
         FGFX_DRY_RUN_ENCODE_BLOCKER_READBACK_RISK)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_READBACK_RISK);
    }
  if ((dry_run->blocker_mask &
       fgfx_dry_run_encode_blocker_bit(
         FGFX_DRY_RUN_ENCODE_BLOCKER_FALLBACK_BRIDGE_REQUIRED)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_FALLBACK_BRIDGE_REQUIRED);
    }
  if ((dry_run->blocker_mask &
       fgfx_dry_run_encode_blocker_bit(
         FGFX_DRY_RUN_ENCODE_BLOCKER_CAPABILITY_BLOCKER)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_CAPABILITY_BLOCKER);
    }
  if ((dry_run->blocker_mask &
       fgfx_dry_run_encode_blocker_bit(
         FGFX_DRY_RUN_ENCODE_BLOCKER_RESOURCE_REQUIREMENT_BLOCKER)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_RESOURCE_CONTRACT_BLOCKER);
    }
  if ((dry_run->blocker_mask &
       fgfx_dry_run_encode_blocker_bit(
         FGFX_DRY_RUN_ENCODE_BLOCKER_COMMAND_LIST_UNAVAILABLE)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_COMMAND_LIST_UNAVAILABLE);
    }
  if ((dry_run->blocker_mask &
       fgfx_dry_run_encode_blocker_bit(
         FGFX_DRY_RUN_ENCODE_BLOCKER_COMMAND_CAPACITY)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_COMMAND_CAPACITY);
    }
  if ((dry_run->blocker_mask &
       fgfx_dry_run_encode_blocker_bit(
         FGFX_DRY_RUN_ENCODE_BLOCKER_SOURCE_OVERFLOW)) != 0u)
    {
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_SOURCE_OVERFLOW);
    }
}

static void fgfx_abstract_command_list_add_list_summary(
                              fgfx_abstract_command_list_manifest_t *manifest,
                              const fgfx_abstract_command_list_t *list)
{
  fgfx_abstract_command_list_blocker_t blocker;

  switch (list->status)
    {
      case FGFX_ABSTRACT_COMMAND_LIST_READY:
        manifest->ready_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_LIST_BLOCKED:
        manifest->blocked_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_LIST_SKIPPED:
        manifest->skipped_count++;
        break;
    }
  if (list->ready_for_future_submit)
    {
      manifest->ready_for_future_submit_count++;
    }

  for (blocker = FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_ROLE_EXCLUDED;
       blocker <= FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_PACKET_CAPACITY_OVERFLOW;
       blocker = (fgfx_abstract_command_list_blocker_t)((uint32_t)blocker + 1u))
    {
      if ((list->blocker_mask &
           fgfx_abstract_command_list_blocker_bit(blocker)) == 0u)
        {
          continue;
        }
      switch (blocker)
        {
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_ROLE_EXCLUDED:
            manifest->role_excluded_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_DRY_RUN_NOT_ENCODED:
            manifest->dry_run_not_encoded_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_MISSING_UPLOAD_HANDLE:
            manifest->missing_upload_handle_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_BARRIER_REQUIRED:
            manifest->barrier_required_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_READBACK_RISK:
            manifest->readback_risk_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_FALLBACK_BRIDGE_REQUIRED:
            manifest->fallback_bridge_required_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_CAPABILITY_BLOCKER:
            manifest->capability_blocker_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_RESOURCE_CONTRACT_BLOCKER:
            manifest->resource_contract_blocker_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_COMMAND_LIST_UNAVAILABLE:
            manifest->command_list_unavailable_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_COMMAND_CAPACITY:
            manifest->command_capacity_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_SOURCE_OVERFLOW:
            manifest->source_overflow_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_LIST_CAPACITY_OVERFLOW:
            manifest->list_capacity_overflow_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_PACKET_CAPACITY_OVERFLOW:
            manifest->packet_capacity_overflow_count++;
            break;
          case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_NONE:
            break;
        }
    }
}

fgfx_status_t fgfx_command_island_plan_build_abstract_command_lists_prepared(
                              fgfx_abstract_command_list_manifest_t *manifest,
                              const fgfx_display_list_t *display_list,
                              const fgfx_command_chain_plan_t *chains,
                              const fgfx_command_island_plan_t *islands,
                              const fgfx_command_island_resource_contract_plan_t
                                *contracts,
                              const fgfx_dry_run_encode_report_t *dry_run)
{
  const fgfx_command_t *commands;
  size_t i;

  if (manifest == NULL || display_list == NULL || chains == NULL ||
      islands == NULL || contracts == NULL || dry_run == NULL)
    {
      return FGFX_ERR_INVALID;
    }
  if (display_list->count > 0u && display_list->commands == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_abstract_command_list_manifest_clear(manifest);
  manifest->contract_overflow =
    contracts->contract_overflow || contracts->requirement_overflow ||
    contracts->source_requirement_overflow || contracts->island_overflow ||
    contracts->fallback_bridge_overflow;
  manifest->dry_run_overflow =
    dry_run->item_overflow || dry_run->readiness_overflow ||
    dry_run->requirement_overflow || dry_run->capability_rule_overflow ||
    dry_run->cost_policy_overflow;
  manifest->chain_overflow = chains->chain_overflow ||
                             islands->chain_overflow ||
                             contracts->chain_overflow ||
                             dry_run->chain_overflow;
  manifest->source_plan_overflow = chains->source_pass_overflow ||
                                   islands->source_plan_overflow ||
                                   contracts->source_plan_overflow ||
                                   dry_run->source_plan_overflow;

  for (i = 0; i < contracts->count; i++)
    {
      const fgfx_command_island_resource_contract_t *contract =
        &contracts->contracts[i];
      if (contract->island_index >= islands->count)
        {
          return FGFX_ERR_INVALID;
        }
      if ((size_t)contract->first_requirement + contract->requirement_count >
          contracts->requirement_count)
        {
          return FGFX_ERR_INVALID;
        }
      if ((size_t)contract->first_chain + contract->chain_count >
          chains->count)
        {
          return FGFX_ERR_INVALID;
        }
    }

  commands = (const fgfx_command_t *)display_list->commands;

  for (i = 0; i < contracts->count; i++)
    {
      const fgfx_command_island_resource_contract_t *contract =
        &contracts->contracts[i];
      fgfx_abstract_command_list_t *list;
      size_t j;
      bool role_excluded = false;
      bool all_native_encoded = true;
      bool any_native = false;

      if (manifest->lists == NULL || manifest->count >= manifest->capacity)
        {
          manifest->list_overflow = true;
          if (manifest->count > 0u)
            {
              fgfx_abstract_command_list_add_blocker(
                &manifest->lists[manifest->count - 1],
                FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_LIST_CAPACITY_OVERFLOW);
            }
          return FGFX_OK;
        }

      list = &manifest->lists[manifest->count];
      memset(list, 0, sizeof(*list));
      list->island_index = contract->island_index;
      list->graph_pass_index = contract->graph_pass_index;
      list->first_chain = contract->first_chain;
      list->chain_count = contract->chain_count;
      list->first_pass = contract->first_pass;
      list->pass_count = contract->pass_count;
      list->first_op = contract->first_op;
      list->op_count = contract->op_count;
      list->first_packet = (uint32_t)manifest->packet_count;
      list->status = FGFX_ABSTRACT_COMMAND_LIST_SKIPPED;
      list->primary_blocker = FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_NONE;

      fgfx_abstract_command_list_add_contract_blockers(
        list, contract->blocker_mask);
      if (manifest->contract_overflow || manifest->chain_overflow ||
          manifest->source_plan_overflow || manifest->dry_run_overflow)
        {
          fgfx_abstract_command_list_add_blocker(
            list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_SOURCE_OVERFLOW);
        }

      for (j = 0; j < contract->requirement_count; j++)
        {
          const fgfx_command_island_resource_requirement_t *requirement =
            &contracts->requirements[contract->first_requirement + j];
          fgfx_abstract_command_packet_kind_t kind;
          if (requirement->island_index != contract->island_index)
            {
              return FGFX_ERR_INVALID;
            }
          kind = fgfx_abstract_command_packet_kind_from_requirement(
            requirement->kind);
          if (!fgfx_abstract_command_list_add_packet(
                manifest, list, kind, contract->island_index,
                requirement->chain_index, requirement->graph_pass_index,
                requirement->pass_index, requirement->op_index,
                requirement->command_kind,
                requirement->source_requirement_index,
                requirement->resource_id, requirement->generation,
                requirement->anonymous, requirement->desired_access,
                requirement->completed_access))
            {
              break;
            }
        }

      for (j = 0; j < contract->chain_count; j++)
        {
          uint32_t chain_index = contract->first_chain + (uint32_t)j;
          const fgfx_command_chain_t *chain = &chains->chains[chain_index];
          const fgfx_dry_run_encode_item_t *dry =
            chain_index < dry_run->count ? &dry_run->items[chain_index] :
            NULL;
          uint32_t op;

          if (chain->kind != FGFX_COMMAND_CHAIN_NATIVE_HARDWARE)
            {
              continue;
            }
          any_native = true;
          if (dry == NULL || dry->chain_index != chain_index ||
              dry->status != FGFX_DRY_RUN_ENCODE_ENCODED)
            {
              all_native_encoded = false;
            }
          if (dry != NULL &&
              (dry->blocker_mask &
               fgfx_dry_run_encode_blocker_bit(
                 FGFX_DRY_RUN_ENCODE_BLOCKER_ROLE_EXCLUDED)) != 0u)
            {
              role_excluded = true;
            }
          fgfx_abstract_command_list_add_dry_run_blockers(list, dry);

          for (op = 0; op < chain->op_count; op++)
            {
              uint32_t op_index = chain->first_op + op;
              uint32_t command_kind;
              if (op_index >= display_list->count)
                {
                  return FGFX_ERR_INVALID;
                }
              command_kind = (uint32_t)commands[op_index].kind;
              if (!fgfx_abstract_command_list_add_packet(
                    manifest, list, FGFX_ABSTRACT_COMMAND_PACKET_COMMAND,
                    contract->island_index, chain_index,
                    chain->graph_pass_index, chain->first_pass, op_index,
                    command_kind, UINT32_MAX, 0u, 0u, true, 0u, 0u))
                {
                  break;
                }
            }
        }

      list->ready_for_future_submit =
        any_native && all_native_encoded &&
        contract->submit_precondition_satisfied &&
        list->blocker_mask == 0u;
      if (list->ready_for_future_submit)
        {
          list->status = FGFX_ABSTRACT_COMMAND_LIST_READY;
        }
      else if (role_excluded || !any_native)
        {
          list->status = FGFX_ABSTRACT_COMMAND_LIST_SKIPPED;
        }
      else
        {
          list->status = FGFX_ABSTRACT_COMMAND_LIST_BLOCKED;
        }

      fgfx_abstract_command_list_add_list_summary(manifest, list);
      manifest->count++;
    }

  return FGFX_OK;
}

static uint32_t fgfx_command_list_split_blocker_bit(
                              fgfx_command_list_split_blocker_t blocker)
{
  if (blocker == FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)blocker;
}

static void fgfx_command_list_split_add_blocker(
                              fgfx_command_list_split_segment_t *segment,
                              fgfx_command_list_split_blocker_t blocker)
{
  if (segment == NULL || blocker == FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE)
    {
      return;
    }
  if (segment->primary_blocker == FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE)
    {
      segment->primary_blocker = blocker;
    }
  segment->blocker_mask |= fgfx_command_list_split_blocker_bit(blocker);
}

static bool fgfx_command_list_capacity_policy_valid(
                              const fgfx_command_list_capacity_policy_t
                                *policy)
{
  return policy != NULL && policy->max_packets > 0u &&
         policy->max_command_packets > 0u &&
         policy->max_barrier_packets > 0u &&
         policy->max_bind_packets > 0u &&
         policy->max_fallback_bridge_packets > 0u &&
         policy->max_estimated_bytes > 0u;
}

static void fgfx_command_list_split_add_packet_summary(
                              fgfx_command_list_split_segment_t *segment,
                              fgfx_abstract_command_packet_kind_t kind)
{
  switch (kind)
    {
      case FGFX_ABSTRACT_COMMAND_PACKET_BIND_TARGET:
        segment->bind_target_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_BIND_RESOURCE:
        segment->bind_resource_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_BARRIER:
        segment->barrier_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_COMMAND:
        segment->command_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_SURFACE:
        segment->fallback_surface_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_COMPOSITE:
        segment->fallback_composite_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_READBACK_BLOCKER:
        segment->readback_blocker_count++;
        break;
    }
  segment->packet_count++;
  segment->estimated_packet_count++;
  segment->estimated_packet_bytes += 16u;
}

static fgfx_command_list_split_reason_t fgfx_command_list_split_would_exceed(
                              const fgfx_command_list_split_segment_t *segment,
                              fgfx_abstract_command_packet_kind_t kind,
                              const fgfx_command_list_capacity_policy_t
                                *policy)
{
  uint32_t bind_count;
  uint32_t fallback_bridge_count;
  uint32_t command_count;
  uint32_t barrier_count;

  bind_count = segment->bind_target_count + segment->bind_resource_count;
  if (kind == FGFX_ABSTRACT_COMMAND_PACKET_BIND_TARGET ||
      kind == FGFX_ABSTRACT_COMMAND_PACKET_BIND_RESOURCE)
    {
      bind_count++;
    }
  fallback_bridge_count = segment->fallback_surface_count +
                          segment->fallback_composite_count;
  if (kind == FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_SURFACE ||
      kind == FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_COMPOSITE)
    {
      fallback_bridge_count++;
    }
  command_count = segment->command_count;
  if (kind == FGFX_ABSTRACT_COMMAND_PACKET_COMMAND)
    {
      command_count++;
    }
  barrier_count = segment->barrier_count;
  if (kind == FGFX_ABSTRACT_COMMAND_PACKET_BARRIER)
    {
      barrier_count++;
    }

  if (segment->packet_count + 1u > policy->max_packets)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_PACKET_CAPACITY;
    }
  if (command_count > policy->max_command_packets)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_COMMAND_CAPACITY;
    }
  if (barrier_count > policy->max_barrier_packets)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_BARRIER_CAPACITY;
    }
  if (bind_count > policy->max_bind_packets)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_BIND_CAPACITY;
    }
  if (fallback_bridge_count > policy->max_fallback_bridge_packets)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_FALLBACK_BRIDGE_CAPACITY;
    }
  if (segment->estimated_packet_bytes + 16u > policy->max_estimated_bytes)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_BYTE_CAPACITY;
    }
  return FGFX_COMMAND_LIST_SPLIT_REASON_NONE;
}

static void fgfx_command_list_split_segment_init(
                              fgfx_command_list_split_segment_t *segment,
                              const fgfx_abstract_command_list_t *source,
                              uint32_t source_list_index,
                              uint32_t first_packet,
                              uint32_t continuation_index,
                              fgfx_command_list_split_reason_t reason)
{
  memset(segment, 0, sizeof(*segment));
  segment->source_list_index = source_list_index;
  segment->island_index = source->island_index;
  segment->graph_pass_index = source->graph_pass_index;
  segment->first_chain = source->first_chain;
  segment->chain_count = source->chain_count;
  segment->first_pass = source->first_pass;
  segment->pass_count = source->pass_count;
  segment->first_op = source->first_op;
  segment->op_count = source->op_count;
  segment->first_packet = first_packet;
  segment->status = FGFX_COMMAND_LIST_SPLIT_BLOCKED;
  segment->split_reason = reason;
  segment->primary_blocker = FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE;
  segment->continuation_index = continuation_index;
  segment->rebind_target_needed =
    continuation_index > 0u && source->bind_target_count > 0u;
  segment->rebind_resources_needed =
    continuation_index > 0u && source->bind_resource_count > 0u;
}

static void fgfx_command_list_split_add_summary(
                              fgfx_command_list_split_plan_t *plan,
                              const fgfx_command_list_split_segment_t
                                *segment)
{
  fgfx_command_list_split_blocker_t blocker;

  switch (segment->status)
    {
      case FGFX_COMMAND_LIST_SPLIT_READY:
        plan->ready_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_BLOCKED:
        plan->blocked_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_SKIPPED:
        plan->skipped_count++;
        break;
    }
  if (segment->ready_for_future_submit)
    {
      plan->ready_for_future_submit_count++;
    }
  if (segment->continuation_index > 0u)
    {
      plan->continuation_count++;
    }
  if (segment->rebind_target_needed)
    {
      plan->rebind_target_count++;
    }
  if (segment->rebind_resources_needed)
    {
      plan->rebind_resources_count++;
    }

  plan->bind_target_count += segment->bind_target_count;
  plan->bind_resource_count += segment->bind_resource_count;
  plan->barrier_count += segment->barrier_count;
  plan->command_count += segment->command_count;
  plan->fallback_surface_count += segment->fallback_surface_count;
  plan->fallback_composite_count += segment->fallback_composite_count;
  plan->readback_blocker_count += segment->readback_blocker_count;
  plan->estimated_packet_count += segment->estimated_packet_count;
  plan->estimated_packet_bytes += segment->estimated_packet_bytes;

  switch (segment->split_reason)
    {
      case FGFX_COMMAND_LIST_SPLIT_REASON_PACKET_CAPACITY:
        plan->split_count++;
        plan->packet_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_COMMAND_CAPACITY:
        plan->split_count++;
        plan->command_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_BARRIER_CAPACITY:
        plan->split_count++;
        plan->barrier_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_BIND_CAPACITY:
        plan->split_count++;
        plan->bind_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_FALLBACK_BRIDGE_CAPACITY:
        plan->split_count++;
        plan->fallback_bridge_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_BYTE_CAPACITY:
        plan->split_count++;
        plan->byte_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_NONE:
      case FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_BLOCKED:
      case FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_SKIPPED:
      case FGFX_COMMAND_LIST_SPLIT_REASON_INVALID_POLICY:
      case FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_OVERFLOW:
      case FGFX_COMMAND_LIST_SPLIT_REASON_SEGMENT_CAPACITY_OVERFLOW:
        break;
    }

  for (blocker = FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_BLOCKED;
       blocker <= FGFX_COMMAND_LIST_SPLIT_BLOCKER_SEGMENT_CAPACITY_OVERFLOW;
       blocker = (fgfx_command_list_split_blocker_t)((uint32_t)blocker + 1u))
    {
      if ((segment->blocker_mask &
           fgfx_command_list_split_blocker_bit(blocker)) == 0u)
        {
          continue;
        }
      switch (blocker)
        {
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_BLOCKED:
            plan->source_blocked_count++;
            break;
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_SKIPPED:
            plan->source_skipped_count++;
            break;
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_INVALID_POLICY:
            plan->invalid_policy_count++;
            break;
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_OVERFLOW:
            plan->source_overflow_count++;
            break;
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SEGMENT_CAPACITY_OVERFLOW:
            plan->segment_capacity_overflow_count++;
            break;
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE:
            break;
        }
    }
}

static bool fgfx_command_list_split_push(
                              fgfx_command_list_split_plan_t *plan,
                              const fgfx_command_list_split_segment_t
                                *segment)
{
  if (plan->segments == NULL || plan->count >= plan->capacity)
    {
      plan->segment_overflow = true;
      plan->segment_capacity_overflow_count++;
      return false;
    }
  plan->segments[plan->count] = *segment;
  fgfx_command_list_split_add_summary(plan, segment);
  plan->count++;
  return true;
}

static bool fgfx_command_list_split_source_overflow(
                              const fgfx_abstract_command_list_manifest_t
                                *manifest)
{
  return manifest->list_overflow || manifest->packet_overflow ||
         manifest->contract_overflow || manifest->dry_run_overflow ||
         manifest->chain_overflow || manifest->source_plan_overflow;
}

static void fgfx_command_list_split_blocked_segment(
                              fgfx_command_list_split_segment_t *segment,
                              const fgfx_abstract_command_list_t *source,
                              uint32_t source_list_index,
                              fgfx_command_list_split_reason_t reason,
                              fgfx_command_list_split_blocker_t blocker)
{
  fgfx_command_list_split_segment_init(segment, source, source_list_index,
                                       source->first_packet, 0u, reason);
  segment->packet_count = source->packet_count;
  segment->estimated_packet_count = source->estimated_packet_count;
  segment->estimated_packet_bytes = source->estimated_packet_bytes;
  segment->bind_target_count = source->bind_target_count;
  segment->bind_resource_count = source->bind_resource_count;
  segment->barrier_count = source->barrier_count;
  segment->command_count = source->command_count;
  segment->fallback_surface_count = source->fallback_surface_count;
  segment->fallback_composite_count = source->fallback_composite_count;
  segment->readback_blocker_count = source->readback_blocker_count;
  segment->status = blocker == FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_SKIPPED ?
                    FGFX_COMMAND_LIST_SPLIT_SKIPPED :
                    FGFX_COMMAND_LIST_SPLIT_BLOCKED;
  fgfx_command_list_split_add_blocker(segment, blocker);
}

fgfx_status_t
fgfx_abstract_command_list_manifest_build_capacity_splits_prepared(
                              fgfx_command_list_split_plan_t *splits,
                              const fgfx_abstract_command_list_manifest_t
                                *manifest,
                              const fgfx_command_list_capacity_policy_t
                                *policy)
{
  bool valid_policy;
  bool source_overflow;
  size_t i;

  if (splits == NULL || manifest == NULL || policy == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_command_list_split_plan_clear(splits);
  splits->source_list_overflow = manifest->list_overflow;
  splits->source_packet_overflow = manifest->packet_overflow;
  splits->source_contract_overflow = manifest->contract_overflow;
  splits->source_dry_run_overflow = manifest->dry_run_overflow;
  splits->source_chain_overflow = manifest->chain_overflow;
  splits->source_plan_overflow = manifest->source_plan_overflow;

  valid_policy = fgfx_command_list_capacity_policy_valid(policy);
  source_overflow = fgfx_command_list_split_source_overflow(manifest);

  /*
   * Capacity splitting is a preview of where a future command buffer would be
   * cut. Packets are only partitioned; they are never duplicated, rewritten, or
   * converted into real backend commands here.
   *
   * capacity split 只预览未来命令缓冲可能被切分的位置。这里仅划分 packet，
   * 不复制、不改写，也不转换成真实后端命令。
   */
  for (i = 0; i < manifest->count; i++)
    {
      const fgfx_abstract_command_list_t *source = &manifest->lists[i];
      size_t packet_start = source->first_packet;
      size_t packet_end = packet_start + source->packet_count;
      fgfx_command_list_split_segment_t segment;

      if (packet_end > manifest->packet_count)
        {
          return FGFX_ERR_INVALID;
        }

      if (!valid_policy)
        {
          fgfx_command_list_split_blocked_segment(
            &segment, source, (uint32_t)i,
            FGFX_COMMAND_LIST_SPLIT_REASON_INVALID_POLICY,
            FGFX_COMMAND_LIST_SPLIT_BLOCKER_INVALID_POLICY);
          if (!fgfx_command_list_split_push(splits, &segment))
            {
              return FGFX_OK;
            }
          continue;
        }

      if (source_overflow)
        {
          fgfx_command_list_split_blocked_segment(
            &segment, source, (uint32_t)i,
            FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_OVERFLOW,
            FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_OVERFLOW);
          if (!fgfx_command_list_split_push(splits, &segment))
            {
              return FGFX_OK;
            }
          continue;
        }

      if (source->status == FGFX_ABSTRACT_COMMAND_LIST_BLOCKED)
        {
          fgfx_command_list_split_blocked_segment(
            &segment, source, (uint32_t)i,
            FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_BLOCKED,
            FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_BLOCKED);
          if (!fgfx_command_list_split_push(splits, &segment))
            {
              return FGFX_OK;
            }
          continue;
        }

      if (source->status == FGFX_ABSTRACT_COMMAND_LIST_SKIPPED)
        {
          fgfx_command_list_split_blocked_segment(
            &segment, source, (uint32_t)i,
            FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_SKIPPED,
            FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_SKIPPED);
          if (!fgfx_command_list_split_push(splits, &segment))
            {
              return FGFX_OK;
            }
          continue;
        }

      {
        uint32_t continuation_index = 0u;
        fgfx_command_list_split_reason_t split_reason =
          FGFX_COMMAND_LIST_SPLIT_REASON_NONE;
        size_t packet_index;

        fgfx_command_list_split_segment_init(
          &segment, source, (uint32_t)i, source->first_packet,
          continuation_index, split_reason);

        for (packet_index = packet_start; packet_index < packet_end;
             packet_index++)
          {
            const fgfx_abstract_command_packet_t *packet =
              &manifest->packets[packet_index];

            if (packet->list_index != i)
              {
                return FGFX_ERR_INVALID;
              }

            if (segment.packet_count > 0u)
              {
                split_reason = fgfx_command_list_split_would_exceed(
                  &segment, packet->kind, policy);
                if (split_reason != FGFX_COMMAND_LIST_SPLIT_REASON_NONE)
                  {
                    segment.status = FGFX_COMMAND_LIST_SPLIT_READY;
                    segment.ready_for_future_submit =
                      source->ready_for_future_submit;
                    if (!fgfx_command_list_split_push(splits, &segment))
                      {
                        return FGFX_OK;
                      }
                    continuation_index++;
                    fgfx_command_list_split_segment_init(
                      &segment, source, (uint32_t)i, (uint32_t)packet_index,
                      continuation_index, split_reason);
                  }
              }

            fgfx_command_list_split_add_packet_summary(&segment,
                                                       packet->kind);
          }

        segment.status = FGFX_COMMAND_LIST_SPLIT_READY;
        segment.ready_for_future_submit = source->ready_for_future_submit;
        if (!fgfx_command_list_split_push(splits, &segment))
          {
            return FGFX_OK;
          }
      }
    }

  return FGFX_OK;
}

static uint32_t fgfx_encode_adapter_blocker_bit(
                              fgfx_encode_adapter_blocker_t blocker)
{
  if (blocker == FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)blocker;
}

static void fgfx_encode_adapter_item_add_blocker(
                              fgfx_encode_adapter_item_t *item,
                              fgfx_encode_adapter_blocker_t blocker)
{
  if (item == NULL || blocker == FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
    {
      return;
    }
  if (item->primary_blocker == FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
    {
      item->primary_blocker = blocker;
    }
  item->blocker_mask |= fgfx_encode_adapter_blocker_bit(blocker);
}

static void fgfx_encode_adapter_item_from_segment(
                              fgfx_encode_adapter_item_t *item,
                              const fgfx_command_list_split_segment_t
                                *segment,
                              uint32_t segment_index)
{
  memset(item, 0, sizeof(*item));
  item->source_list_index = segment->source_list_index;
  item->segment_index = segment_index;
  item->island_index = segment->island_index;
  item->graph_pass_index = segment->graph_pass_index;
  item->first_chain = segment->first_chain;
  item->chain_count = segment->chain_count;
  item->first_pass = segment->first_pass;
  item->pass_count = segment->pass_count;
  item->first_op = segment->first_op;
  item->op_count = segment->op_count;
  item->first_packet = segment->first_packet;
  item->packet_count = segment->packet_count;
  item->status = FGFX_ENCODE_ADAPTER_BLOCKED;
  item->primary_blocker = FGFX_ENCODE_ADAPTER_BLOCKER_NONE;
  item->ready_for_future_submit = segment->ready_for_future_submit;
  item->continuation_index = segment->continuation_index;
  item->rebind_target_needed = segment->rebind_target_needed;
  item->rebind_resources_needed = segment->rebind_resources_needed;
  item->bind_target_count = segment->bind_target_count;
  item->bind_resource_count = segment->bind_resource_count;
  item->barrier_count = segment->barrier_count;
  item->command_count = segment->command_count;
  item->fallback_surface_count = segment->fallback_surface_count;
  item->fallback_composite_count = segment->fallback_composite_count;
  item->readback_blocker_count = segment->readback_blocker_count;
  item->estimated_packet_count = segment->estimated_packet_count;
  item->estimated_packet_bytes = segment->estimated_packet_bytes;
}

static void fgfx_encode_adapter_add_summary(
                              fgfx_encode_adapter_report_t *report,
                              const fgfx_encode_adapter_item_t *item)
{
  fgfx_encode_adapter_blocker_t blocker;

  switch (item->status)
    {
      case FGFX_ENCODE_ADAPTER_ACCEPTED:
        report->accepted_count++;
        break;
      case FGFX_ENCODE_ADAPTER_BLOCKED:
        report->blocked_count++;
        break;
      case FGFX_ENCODE_ADAPTER_SKIPPED:
        report->skipped_count++;
        break;
    }
  if (item->status == FGFX_ENCODE_ADAPTER_ACCEPTED &&
      item->ready_for_future_submit)
    {
      report->ready_for_future_submit_count++;
    }
  if (item->continuation_index > 0u)
    {
      report->continuation_count++;
    }
  if (item->rebind_target_needed)
    {
      report->rebind_target_count++;
    }
  if (item->rebind_resources_needed)
    {
      report->rebind_resources_count++;
    }

  report->bind_target_count += item->bind_target_count;
  report->bind_resource_count += item->bind_resource_count;
  report->barrier_count += item->barrier_count;
  report->command_count += item->command_count;
  report->fallback_surface_count += item->fallback_surface_count;
  report->fallback_composite_count += item->fallback_composite_count;
  report->readback_blocker_count += item->readback_blocker_count;
  report->estimated_packet_count += item->estimated_packet_count;
  report->estimated_packet_bytes += item->estimated_packet_bytes;

  for (blocker = FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_BLOCKED;
       blocker <= FGFX_ENCODE_ADAPTER_BLOCKER_REPORT_CAPACITY_OVERFLOW;
       blocker = (fgfx_encode_adapter_blocker_t)((uint32_t)blocker + 1u))
    {
      if ((item->blocker_mask &
           fgfx_encode_adapter_blocker_bit(blocker)) == 0u)
        {
          continue;
        }
      switch (blocker)
        {
          case FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_BLOCKED:
            report->source_blocked_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_SKIPPED:
            report->source_skipped_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_MISSING_CALLBACK:
            report->missing_callback_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_ADAPTER_REJECTED:
            report->adapter_rejected_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_UNSUPPORTED_PACKET:
            report->unsupported_packet_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_COMMAND_LIST_UNAVAILABLE:
            report->command_list_unavailable_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_OVERFLOW:
            report->source_overflow_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_REPORT_CAPACITY_OVERFLOW:
            report->report_capacity_overflow_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_NONE:
            break;
        }
    }
}

static bool fgfx_encode_adapter_push(
                              fgfx_encode_adapter_report_t *report,
                              const fgfx_encode_adapter_item_t *item)
{
  if (report->items == NULL || report->count >= report->capacity)
    {
      report->report_overflow = true;
      report->report_capacity_overflow_count++;
      return false;
    }
  report->items[report->count] = *item;
  fgfx_encode_adapter_add_summary(report, item);
  report->count++;
  return true;
}

static bool fgfx_encode_adapter_source_overflow(
                              const fgfx_command_list_split_plan_t *splits)
{
  return splits->segment_overflow || splits->source_list_overflow ||
         splits->source_packet_overflow || splits->source_contract_overflow ||
         splits->source_dry_run_overflow || splits->source_chain_overflow ||
         splits->source_plan_overflow;
}

static fgfx_encode_adapter_blocker_t fgfx_encode_adapter_result_blocker(
                              fgfx_abstract_encode_result_t result)
{
  switch (result)
    {
      case FGFX_ABSTRACT_ENCODE_CONTINUE:
        return FGFX_ENCODE_ADAPTER_BLOCKER_NONE;
      case FGFX_ABSTRACT_ENCODE_REJECT:
        return FGFX_ENCODE_ADAPTER_BLOCKER_ADAPTER_REJECTED;
      case FGFX_ABSTRACT_ENCODE_UNSUPPORTED:
        return FGFX_ENCODE_ADAPTER_BLOCKER_UNSUPPORTED_PACKET;
    }
  return FGFX_ENCODE_ADAPTER_BLOCKER_ADAPTER_REJECTED;
}

fgfx_status_t fgfx_abstract_command_list_manifest_encode_adapter_prepared(
                              fgfx_encode_adapter_report_t *report,
                              fgfx_abstract_encode_adapter_t *adapter,
                              const fgfx_abstract_command_list_manifest_t
                                *manifest,
                              const fgfx_command_list_split_plan_t *splits)
{
  bool source_overflow;
  size_t i;

  if (report == NULL || manifest == NULL || splits == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_encode_adapter_report_clear(report);
  report->source_list_overflow = splits->source_list_overflow;
  report->source_packet_overflow = splits->source_packet_overflow;
  report->source_contract_overflow = splits->source_contract_overflow;
  report->source_dry_run_overflow = splits->source_dry_run_overflow;
  report->source_chain_overflow = splits->source_chain_overflow;
  report->source_plan_overflow = splits->source_plan_overflow;
  report->source_split_overflow = splits->segment_overflow;

  source_overflow = fgfx_encode_adapter_source_overflow(splits);
  /*
   * The abstract adapter walk is deliberately side-effect free: callbacks see
   * ready split segments in packet order, while blocked/skipped segments become
   * report rows without invoking backend packet handlers.
   *
   * abstract adapter walk 必须无副作用：ready split segment 按 packet 顺序回调，
   * blocked/skipped segment 只生成报告行，不调用后端 packet handler。
   */
  for (i = 0; i < splits->count; i++)
    {
      const fgfx_command_list_split_segment_t *segment =
        &splits->segments[i];
      fgfx_encode_adapter_item_t item;
      size_t packet_start = segment->first_packet;
      size_t packet_end = packet_start + segment->packet_count;
      fgfx_abstract_encode_result_t result;
      fgfx_encode_adapter_blocker_t blocker;
      bool blocked = false;
      size_t packet_index;

      if (segment->source_list_index >= manifest->count)
        {
          return FGFX_ERR_INVALID;
        }
      if (packet_end > manifest->packet_count)
        {
          return FGFX_ERR_INVALID;
        }

      fgfx_encode_adapter_item_from_segment(&item, segment, (uint32_t)i);
      if (source_overflow)
        {
          item.status = FGFX_ENCODE_ADAPTER_BLOCKED;
          fgfx_encode_adapter_item_add_blocker(
            &item, FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_OVERFLOW);
          if (!fgfx_encode_adapter_push(report, &item))
            {
              return FGFX_OK;
            }
          continue;
        }
      if (segment->status == FGFX_COMMAND_LIST_SPLIT_SKIPPED)
        {
          item.status = FGFX_ENCODE_ADAPTER_SKIPPED;
          fgfx_encode_adapter_item_add_blocker(
            &item, FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_SKIPPED);
          if (!fgfx_encode_adapter_push(report, &item))
            {
              return FGFX_OK;
            }
          continue;
        }
      if (segment->status == FGFX_COMMAND_LIST_SPLIT_BLOCKED)
        {
          item.status = FGFX_ENCODE_ADAPTER_BLOCKED;
          fgfx_encode_adapter_item_add_blocker(
            &item, FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_BLOCKED);
          if (!fgfx_encode_adapter_push(report, &item))
            {
              return FGFX_OK;
            }
          continue;
        }
      if (adapter == NULL || !adapter->command_list_available)
        {
          item.status = FGFX_ENCODE_ADAPTER_BLOCKED;
          fgfx_encode_adapter_item_add_blocker(
            &item, FGFX_ENCODE_ADAPTER_BLOCKER_COMMAND_LIST_UNAVAILABLE);
          if (!fgfx_encode_adapter_push(report, &item))
            {
              return FGFX_OK;
            }
          continue;
        }
      if (adapter->segment_begin == NULL || adapter->packet == NULL ||
          adapter->segment_end == NULL)
        {
          item.status = FGFX_ENCODE_ADAPTER_BLOCKED;
          fgfx_encode_adapter_item_add_blocker(
            &item, FGFX_ENCODE_ADAPTER_BLOCKER_MISSING_CALLBACK);
          if (!fgfx_encode_adapter_push(report, &item))
            {
              return FGFX_OK;
            }
          continue;
        }

      result = adapter->segment_begin(adapter, manifest, splits, (uint32_t)i,
                                      segment);
      blocker = fgfx_encode_adapter_result_blocker(result);
      if (blocker != FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
        {
          blocked = true;
          fgfx_encode_adapter_item_add_blocker(&item, blocker);
        }

      for (packet_index = packet_start; !blocked && packet_index < packet_end;
           packet_index++)
        {
          const fgfx_abstract_command_packet_t *packet =
            &manifest->packets[packet_index];
          if (packet->list_index != segment->source_list_index)
            {
              return FGFX_ERR_INVALID;
            }
          result = adapter->packet(adapter, manifest, splits, (uint32_t)i,
                                   segment, (uint32_t)packet_index, packet);
          blocker = fgfx_encode_adapter_result_blocker(result);
          if (blocker != FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
            {
              blocked = true;
              fgfx_encode_adapter_item_add_blocker(&item, blocker);
            }
        }

      if (!blocked)
        {
          result = adapter->segment_end(adapter, manifest, splits,
                                        (uint32_t)i, segment);
          blocker = fgfx_encode_adapter_result_blocker(result);
          if (blocker != FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
            {
              blocked = true;
              fgfx_encode_adapter_item_add_blocker(&item, blocker);
            }
        }

      item.status = blocked ? FGFX_ENCODE_ADAPTER_BLOCKED :
                    FGFX_ENCODE_ADAPTER_ACCEPTED;
      if (!fgfx_encode_adapter_push(report, &item))
        {
          return FGFX_OK;
        }
    }

  return FGFX_OK;
}

static uint32_t fgfx_fallback_placement_blocker_bit(
                              fgfx_fallback_placement_blocker_t blocker)
{
  if (blocker == FGFX_FALLBACK_PLACEMENT_BLOCKER_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)blocker;
}

static void fgfx_fallback_placement_add_blocker(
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

static const fgfx_command_island_resource_contract_t *
fgfx_fallback_placement_contract_for_island(
                              const fgfx_command_island_resource_contract_plan_t
                                *contracts,
                              uint32_t island_index)
{
  size_t i;

  if (contracts == NULL)
    {
      return NULL;
    }

  for (i = 0; i < contracts->count; i++)
    {
      if (contracts->contracts[i].island_index == island_index)
        {
          return &contracts->contracts[i];
        }
    }

  return NULL;
}

static const fgfx_abstract_command_list_t *
fgfx_fallback_placement_abstract_list_for_island(
                              const fgfx_abstract_command_list_manifest_t
                                *abstract_lists,
                              uint32_t island_index)
{
  size_t i;

  if (abstract_lists == NULL)
    {
      return NULL;
    }

  for (i = 0; i < abstract_lists->count; i++)
    {
      if (abstract_lists->lists[i].island_index == island_index)
        {
          return &abstract_lists->lists[i];
        }
    }

  return NULL;
}

static uint32_t fgfx_fallback_placement_island_index_for_chain(
                              const fgfx_command_island_plan_t *islands,
                              uint32_t chain_index)
{
  size_t i;

  if (islands == NULL)
    {
      return UINT32_MAX;
    }

  for (i = 0; i < islands->count; i++)
    {
      const fgfx_command_island_t *island = &islands->islands[i];
      if (chain_index >= island->first_chain &&
          chain_index - island->first_chain < island->chain_count)
        {
          return (uint32_t)i;
        }
    }

  return UINT32_MAX;
}

static bool fgfx_fallback_placement_find_bridge(
                              const fgfx_frame_plan_t *plan,
                              const fgfx_command_chain_t *chain,
                              const fgfx_command_island_t *island,
                              uint32_t *surface_index,
                              uint32_t *composite_index,
                              fgfx_fallback_cache_hint_t *cache_hint,
                              bool *cache_key_stable,
                              uint32_t *estimated_bytes)
{
  uint32_t pass_end;
  uint32_t pass;
  bool found = false;

  if (surface_index != NULL)
    {
      *surface_index = UINT32_MAX;
    }
  if (composite_index != NULL)
    {
      *composite_index = UINT32_MAX;
    }
  if (cache_hint != NULL)
    {
      *cache_hint = FGFX_FALLBACK_CACHE_NONE;
    }
  if (cache_key_stable != NULL)
    {
      *cache_key_stable = false;
    }
  if (estimated_bytes != NULL)
    {
      *estimated_bytes = 0u;
    }

  if (plan == NULL || chain == NULL || island == NULL ||
      plan->fallback_surfaces == NULL || plan->composites == NULL)
    {
      return false;
    }

  pass_end = chain->first_pass + chain->pass_count;
  for (pass = chain->first_pass; pass < pass_end; pass++)
    {
      size_t i;
      bool pass_found = false;

      for (i = 0; i < plan->fallback_surfaces->count; i++)
        {
          const fgfx_fallback_surface_t *surface =
            &plan->fallback_surfaces->surfaces[i];
          size_t j;

          if (surface->producer_pass_index != pass)
            {
              continue;
            }

          pass_found = true;
          found = true;
          if (surface_index != NULL && *surface_index == UINT32_MAX)
            {
              *surface_index = (uint32_t)i;
            }
          if (cache_hint != NULL && *cache_hint == FGFX_FALLBACK_CACHE_NONE)
            {
              *cache_hint = surface->cache_hint;
            }
          if (cache_key_stable != NULL)
            {
              *cache_key_stable =
                *cache_key_stable || surface->cache_key_stable;
            }
          if (estimated_bytes != NULL)
            {
              *estimated_bytes += surface->estimated_bytes;
            }

          for (j = 0; j < plan->composites->count; j++)
            {
              const fgfx_composite_t *composite =
                &plan->composites->composites[j];
              if (composite->source_surface_id == surface->id &&
                  composite->eligible_backend == FGFX_PLAN_BACKEND_NATIVE &&
                  surface->composite_pass_index >= island->first_pass &&
                  surface->composite_pass_index -
                    island->first_pass < island->pass_count)
                {
                  if (composite_index != NULL &&
                      *composite_index == UINT32_MAX)
                    {
                      *composite_index = (uint32_t)j;
                    }
                  break;
                }
            }
        }

      if (!pass_found)
        {
          return false;
        }
    }

  return found;
}

static void fgfx_fallback_placement_add_summary(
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

fgfx_status_t fgfx_command_chain_plan_build_fallback_placements_prepared(
                              fgfx_fallback_placement_plan_t *placements,
                              const fgfx_frame_plan_t *plan,
                              const fgfx_command_chain_plan_t *chains,
                              const fgfx_command_island_plan_t *islands,
                              const fgfx_resource_requirement_manifest_t
                                *requirements,
                              const fgfx_command_island_resource_contract_plan_t
                                *contracts,
                              const fgfx_abstract_command_list_manifest_t
                                *abstract_lists)
{
  size_t i;

  if (placements == NULL || plan == NULL || chains == NULL ||
      islands == NULL || requirements == NULL || contracts == NULL ||
      abstract_lists == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_fallback_placement_plan_clear(placements);
  placements->source_plan_overflow = chains->source_pass_overflow ||
                                     islands->source_plan_overflow ||
                                     requirements->source_plan_overflow ||
                                     contracts->source_plan_overflow ||
                                     abstract_lists->source_plan_overflow;
  placements->chain_overflow = chains->chain_overflow ||
                               islands->chain_overflow ||
                               requirements->chain_overflow ||
                               contracts->chain_overflow ||
                               abstract_lists->chain_overflow;
  placements->island_overflow = islands->island_overflow ||
                                contracts->island_overflow;
  placements->requirement_overflow =
    requirements->requirement_overflow || requirements->readiness_overflow ||
    requirements->fallback_surface_overflow ||
    requirements->synthetic_composite_overflow ||
    contracts->requirement_overflow ||
    contracts->source_requirement_overflow ||
    contracts->fallback_bridge_overflow;
  placements->contract_overflow =
    contracts->contract_overflow || contracts->requirement_overflow ||
    contracts->fallback_bridge_overflow;
  placements->abstract_list_overflow =
    abstract_lists->list_overflow || abstract_lists->packet_overflow ||
    abstract_lists->contract_overflow || abstract_lists->dry_run_overflow ||
    abstract_lists->chain_overflow || abstract_lists->source_plan_overflow;

  for (i = 0; i < chains->count; i++)
    {
      const fgfx_command_chain_t *chain = &chains->chains[i];
      fgfx_fallback_placement_t *placement;
      uint32_t island_index;
      const fgfx_command_island_t *island = NULL;
      const fgfx_command_island_resource_contract_t *contract = NULL;
      const fgfx_abstract_command_list_t *abstract_list = NULL;
      bool has_surface;
      bool has_composite;

      if (!fgfx_command_chain_fallback(chain))
        {
          placements->non_fallback_chain_count++;
          continue;
        }

      if (placements->placements == NULL ||
          placements->count >= placements->capacity)
        {
          placements->placement_overflow = true;
          if (placements->count > 0u)
            {
              fgfx_fallback_placement_add_blocker(
                &placements->placements[placements->count - 1u],
                FGFX_FALLBACK_PLACEMENT_BLOCKER_PLACEMENT_CAPACITY_OVERFLOW);
            }
          placements->placement_capacity_overflow_count++;
          return FGFX_OK;
        }

      island_index =
        fgfx_fallback_placement_island_index_for_chain(islands, (uint32_t)i);
      if (island_index != UINT32_MAX)
        {
          island = &islands->islands[island_index];
          contract =
            fgfx_fallback_placement_contract_for_island(contracts,
                                                        island_index);
          abstract_list =
            fgfx_fallback_placement_abstract_list_for_island(abstract_lists,
                                                             island_index);
        }

      placement = &placements->placements[placements->count];
      memset(placement, 0, sizeof(*placement));
      placement->chain_index = (uint32_t)i;
      placement->island_index = island_index;
      placement->graph_pass_index = chain->graph_pass_index;
      placement->first_pass = chain->first_pass;
      placement->pass_count = chain->pass_count;
      placement->first_op = chain->first_op;
      placement->op_count = chain->op_count;
      placement->fallback = chain->fallback;
      placement->fallback_surface_index = UINT32_MAX;
      placement->synthetic_composite_index = UINT32_MAX;
      placement->cache_hint = FGFX_FALLBACK_CACHE_NONE;
      placement->kind = FGFX_FALLBACK_PLACEMENT_NONE;
      placement->primary_blocker =
        FGFX_FALLBACK_PLACEMENT_BLOCKER_NONE;

      if (placements->source_plan_overflow || placements->chain_overflow ||
          placements->island_overflow)
        {
          fgfx_fallback_placement_add_blocker(
            placement,
            FGFX_FALLBACK_PLACEMENT_BLOCKER_SOURCE_PLAN_OVERFLOW);
        }
      if (placements->requirement_overflow || placements->contract_overflow ||
          plan->stats.fallback_surface_overflow ||
          plan->stats.synthetic_composite_overflow)
        {
          fgfx_fallback_placement_add_blocker(
            placement, FGFX_FALLBACK_PLACEMENT_BLOCKER_WORKSPACE_CAPACITY);
        }
      if (chain->barrier_count > 0u ||
          chain->break_reason == FGFX_COMMAND_CHAIN_BREAK_BARRIER_REQUIRED)
        {
          fgfx_fallback_placement_add_blocker(
            placement, FGFX_FALLBACK_PLACEMENT_BLOCKER_BARRIER_REQUIRED);
        }
      if (contract != NULL && contract->blocker_mask != 0u)
        {
          fgfx_fallback_placement_add_blocker(
            placement,
            FGFX_FALLBACK_PLACEMENT_BLOCKER_RESOURCE_CONTRACT_BLOCKER);
          if ((contract->blocker_mask &
               fgfx_command_island_contract_blocker_bit(
                 FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_BARRIER_REQUIRED)) != 0u)
            {
              fgfx_fallback_placement_add_blocker(
                placement, FGFX_FALLBACK_PLACEMENT_BLOCKER_BARRIER_REQUIRED);
            }
          if ((contract->blocker_mask &
               fgfx_command_island_contract_blocker_bit(
                 FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_READBACK_RISK)) != 0u)
            {
              fgfx_fallback_placement_add_blocker(
                placement, FGFX_FALLBACK_PLACEMENT_BLOCKER_READBACK_REQUIRED);
            }
        }
      if (abstract_list != NULL &&
          !abstract_list->ready_for_future_submit)
        {
          fgfx_fallback_placement_add_blocker(
            placement,
            FGFX_FALLBACK_PLACEMENT_BLOCKER_ABSTRACT_LIST_NOT_READY);
          if ((abstract_list->blocker_mask &
               (1u <<
                (uint32_t)FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_ROLE_EXCLUDED)) !=
              0u)
            {
              fgfx_fallback_placement_add_blocker(
                placement, FGFX_FALLBACK_PLACEMENT_BLOCKER_ROLE_EXCLUDED);
            }
        }

      has_surface = false;
      has_composite = false;
      if (island != NULL)
        {
          has_surface =
            fgfx_fallback_placement_find_bridge(
              plan, chain, island, &placement->fallback_surface_index,
              &placement->synthetic_composite_index, &placement->cache_hint,
              &placement->cache_key_stable,
              &placement->estimated_temporary_bytes);
          has_composite = placement->synthetic_composite_index != UINT32_MAX;
        }
      placement->synthetic_composite_count =
        has_composite ? chain->synthetic_composite_count : 0u;
      placement->cacheable =
        placement->cache_hint != FGFX_FALLBACK_CACHE_NONE &&
        placement->cache_key_stable;
      placement->bridgeable =
        island != NULL && island->bridged_fallback_count > 0u &&
        has_surface && has_composite;
      placement->preserves_island = placement->bridgeable;
      placement->pre_renderable =
        chain->fallback == FGFX_FALLBACK_INDEPENDENT_PRERENDER &&
        has_surface && has_composite;

      switch (chain->fallback)
        {
          case FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE:
            placement->kind = FGFX_FALLBACK_PLACEMENT_ORDERED_DIRECT;
            fgfx_fallback_placement_add_blocker(
              placement,
              FGFX_FALLBACK_PLACEMENT_BLOCKER_ORDERED_DEPENDENCY);
            break;
          case FGFX_FALLBACK_READBACK_REQUIRED:
            placement->kind = FGFX_FALLBACK_PLACEMENT_BLOCKED;
            fgfx_fallback_placement_add_blocker(
              placement,
              FGFX_FALLBACK_PLACEMENT_BLOCKER_READBACK_REQUIRED);
            break;
          case FGFX_FALLBACK_INDEPENDENT_PRERENDER:
            if (!has_surface)
              {
                fgfx_fallback_placement_add_blocker(
                  placement,
                  FGFX_FALLBACK_PLACEMENT_BLOCKER_MISSING_FALLBACK_SURFACE);
              }
            if (!has_composite)
              {
                fgfx_fallback_placement_add_blocker(
                  placement,
                  FGFX_FALLBACK_PLACEMENT_BLOCKER_MISSING_SYNTHETIC_COMPOSITE);
              }
            if (placement->blocker_mask != 0u)
              {
                placement->kind = FGFX_FALLBACK_PLACEMENT_BLOCKED;
              }
            else if (placement->preserves_island)
              {
                placement->kind =
                  FGFX_FALLBACK_PLACEMENT_BRIDGED_PRERENDER;
              }
            else if (placement->cacheable)
              {
                placement->kind =
                  FGFX_FALLBACK_PLACEMENT_CACHE_REUSE_CANDIDATE;
              }
            else
              {
                placement->kind =
                  FGFX_FALLBACK_PLACEMENT_INDEPENDENT_PRERENDER;
              }
            break;
          case FGFX_FALLBACK_NONE:
          default:
            placement->kind = FGFX_FALLBACK_PLACEMENT_BLOCKED;
            fgfx_fallback_placement_add_blocker(
              placement,
              FGFX_FALLBACK_PLACEMENT_BLOCKER_NOT_SOFTWARE_FALLBACK);
            break;
        }

      fgfx_fallback_placement_add_summary(placements, placement);
      placements->count++;
    }

  return FGFX_OK;
}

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

static const fgfx_render_pass_t *fgfx_frame_plan_pass_for_op(
                                      const fgfx_frame_plan_t *plan,
                                      uint32_t op_index,
                                      uint32_t *pass_index)
{
  size_t i;

  if (pass_index != NULL)
    {
      *pass_index = UINT32_MAX;
    }
  if (plan == NULL || plan->passes == NULL)
    {
      return NULL;
    }

  for (i = 0; i < plan->passes->count; i++)
    {
      const fgfx_render_pass_t *pass = &plan->passes->passes[i];
      if (op_index >= pass->first_op &&
          op_index - pass->first_op < pass->op_count)
        {
          if (pass_index != NULL)
            {
              *pass_index = (uint32_t)i;
            }
          return pass;
        }
    }

  return NULL;
}

static fgfx_plan_outcome_t fgfx_capability_rule_outcome(
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_render_pass_t *pass,
                                      const fgfx_capability_rule_t *rule)
{
  if (pass != NULL)
    {
      return pass->outcome;
    }
  if (rule->native_supported && plan != NULL &&
      plan->backend_kind != FGFX_PLAN_BACKEND_SOFT)
    {
      return FGFX_PLAN_OUTCOME_NATIVE_HARDWARE;
    }
  if (rule->native_supported && plan != NULL &&
      plan->backend_kind == FGFX_PLAN_BACKEND_SOFT)
    {
      return FGFX_PLAN_OUTCOME_SOFTWARE_OP;
    }
  if (!rule->native_supported && rule->soft_supported)
    {
      return FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK;
    }
  return FGFX_PLAN_OUTCOME_UNSUPPORTED;
}

static void fgfx_capability_rule_report_add_blocker_summary(
                                      fgfx_capability_rule_report_t *report,
                                      fgfx_capability_blocker_t blocker)
{
  switch (blocker)
    {
      case FGFX_CAPABILITY_BLOCKER_PROFILE_DISABLED:
        report->profile_disabled_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_OP_UNSUPPORTED:
        report->op_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_SOURCE_FORMAT_UNSUPPORTED:
        report->source_format_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_TARGET_FORMAT_UNSUPPORTED:
        report->target_format_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_BLEND_MODE_UNSUPPORTED:
        report->blend_mode_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE:
        report->state_not_encodable_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE:
        report->resource_not_encodable_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED:
        report->three_d_state_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_MATERIAL_UNSUPPORTED:
        report->material_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_VERTEX_LAYOUT_UNSUPPORTED:
        report->vertex_layout_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED:
        report->validation_failed_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_TEXTURE_FEEDBACK_UNSUPPORTED:
        report->texture_feedback_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_COMMAND_LIST_UNAVAILABLE:
        report->command_list_unavailable_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_NONE:
      default:
        break;
    }
}

static void fgfx_capability_rule_report_add_summary(
                                      fgfx_capability_rule_report_t *report,
                                      const fgfx_capability_rule_t *rule)
{
  uint32_t blocker;

  if (report == NULL || rule == NULL)
    {
      return;
    }

  if (rule->native_supported)
    {
      report->native_supported_count++;
    }
  if (rule->soft_supported)
    {
      report->soft_supported_count++;
    }
  if (rule->state_command)
    {
      report->state_command_count++;
    }

  switch (rule->planned_outcome)
    {
      case FGFX_PLAN_OUTCOME_NATIVE_HARDWARE:
      case FGFX_PLAN_OUTCOME_DECOMPOSED_HARDWARE:
      case FGFX_PLAN_OUTCOME_CONVERT_THEN_HARDWARE:
        report->planned_native_count++;
        break;
      case FGFX_PLAN_OUTCOME_SOFTWARE_OP:
      case FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK:
        report->planned_software_count++;
        break;
      case FGFX_PLAN_OUTCOME_UNSUPPORTED:
      default:
        report->planned_unsupported_count++;
        break;
    }

  if (rule->blocker_mask == 0u)
    {
      report->no_blocker_count++;
      return;
    }

  for (blocker = FGFX_CAPABILITY_BLOCKER_PROFILE_DISABLED;
       blocker <= FGFX_CAPABILITY_BLOCKER_COMMAND_LIST_UNAVAILABLE;
       blocker++)
    {
      if ((rule->blocker_mask & (1u << blocker)) != 0u)
        {
          fgfx_capability_rule_report_add_blocker_summary(
              report, (fgfx_capability_blocker_t)blocker);
        }
    }
}

fgfx_status_t fgfx_frame_plan_build_capability_rules_prepared(
                              fgfx_capability_rule_report_t *report,
                              const fgfx_frame_plan_t *plan,
                              const fgfx_display_list_t *list,
                              const fgfx_surface_t *target,
                              uint32_t graph_pass_index)
{
  const fgfx_command_t *commands;
  fgfx_caps_t soft_caps;
  fgfx_planner_state_t state;
  fgfx_planner_state_t state_stack[FGFX_STATE_STACK_MAX];
  size_t state_depth = 0u;
  size_t i;

  if (report == NULL || plan == NULL || list == NULL || target == NULL ||
      plan->passes == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_capability_rule_report_clear(report);
  report->source_pass_overflow = plan->passes->overflow;
  commands = (const fgfx_command_t *)list->commands;
  soft_caps = fgfx_soft_backend()->get_caps(fgfx_soft_backend());
  fgfx_planner_state_init(&state, target);

  for (i = 0; i < list->count; i++)
    {
      fgfx_capability_rule_t rule;
      const fgfx_render_pass_t *pass;
      uint32_t pass_index;

      memset(&rule, 0, sizeof(rule));
      rule.graph_pass_index = graph_pass_index;
      rule.op_index = (uint32_t)i;
      rule.command_kind = (uint32_t)commands[i].kind;
      fgfx_capability_rule_evaluate_command(
          &rule, &commands[i], &plan->caps, &soft_caps, &state, target);
      pass = fgfx_frame_plan_pass_for_op(plan, (uint32_t)i, &pass_index);
      rule.pass_index = pass_index;
      rule.planned_outcome =
        fgfx_capability_rule_outcome(plan, pass, &rule);

      if (report->rules == NULL || report->count >= report->capacity)
        {
          report->rule_overflow = true;
          return FGFX_OK;
        }
      report->rules[report->count++] = rule;
      fgfx_capability_rule_report_add_summary(report, &rule);

      if (rule.state_command)
        {
          fgfx_status_t status =
            fgfx_planner_state_apply(&commands[i], target, &state,
                                     state_stack, &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }
        }
    }

  return FGFX_OK;
}

static fgfx_command_chain_kind_t
fgfx_command_chain_kind_from_outcome(fgfx_plan_outcome_t outcome)
{
  switch (outcome)
    {
      case FGFX_PLAN_OUTCOME_NATIVE_HARDWARE:
      case FGFX_PLAN_OUTCOME_DECOMPOSED_HARDWARE:
      case FGFX_PLAN_OUTCOME_CONVERT_THEN_HARDWARE:
        return FGFX_COMMAND_CHAIN_NATIVE_HARDWARE;

      case FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK:
        return FGFX_COMMAND_CHAIN_SOFTWARE_FALLBACK;

      case FGFX_PLAN_OUTCOME_SOFTWARE_OP:
        return FGFX_COMMAND_CHAIN_SOFTWARE_OP;

      case FGFX_PLAN_OUTCOME_UNSUPPORTED:
      default:
        return FGFX_COMMAND_CHAIN_UNSUPPORTED;
    }
}

static void fgfx_cost_add(fgfx_cost_t *dst, const fgfx_cost_t *src)
{
  if (dst == NULL || src == NULL)
    {
      return;
    }

  dst->cpu_cycles += src->cpu_cycles;
  dst->gpu_cycles += src->gpu_cycles;
  dst->bus_bytes_read += src->bus_bytes_read;
  dst->bus_bytes_written += src->bus_bytes_written;
  dst->submit_count += src->submit_count;
  dst->barrier_count += src->barrier_count;
  dst->temporary_bytes += src->temporary_bytes;
  dst->command_bytes += src->command_bytes;
  dst->cache_flush_bytes += src->cache_flush_bytes;
  dst->cache_invalidate_bytes += src->cache_invalidate_bytes;
  dst->quality_loss += src->quality_loss;
}

static bool fgfx_transform2d_is_identity(fgfx_transform2d_t transform)
{
  fgfx_transform2d_t identity = fgfx_transform2d_identity();

  return memcmp(&transform, &identity, sizeof(transform)) == 0;
}

static bool fgfx_state_command_encodable(const fgfx_command_t *cmd,
                                         const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_PUSH_STATE:
      case FGFX_CMD_POP_STATE:
      case FGFX_CMD_RESET_TRANSFORM:
        return true;

      case FGFX_CMD_CLIP_RECT:
        return caps->clip;

      case FGFX_CMD_SET_TRANSFORM:
      case FGFX_CMD_CONCAT_TRANSFORM:
        return fgfx_transform2d_is_identity(cmd->u.transform.transform) ||
               caps->transform_2d;

      case FGFX_CMD_SET_OPACITY:
        return cmd->u.set_opacity.opacity == 255u || caps->opacity;

      case FGFX_CMD_BEGIN_LAYER:
      case FGFX_CMD_END_LAYER:
        return caps->layer;

      default:
        return false;
    }
}

static bool fgfx_command_gap_encodable(const fgfx_display_list_t *list,
                                       const fgfx_caps_t *caps,
                                       uint32_t begin,
                                       uint32_t end)
{
  const fgfx_command_t *commands;
  uint32_t i;

  if (begin >= end)
    {
      return true;
    }

  if (list == NULL || caps == NULL || end > list->count)
    {
      return false;
    }

  commands = (const fgfx_command_t *)list->commands;
  for (i = begin; i < end; i++)
    {
      if (!fgfx_cmd_is_state(&commands[i]) ||
          !fgfx_state_command_encodable(&commands[i], caps))
        {
          return false;
        }
    }

  return true;
}

static uint32_t fgfx_count_fallback_surfaces_for_pass(
                                      const fgfx_frame_plan_t *plan,
                                      uint32_t pass_index)
{
  uint32_t count = 0;
  size_t i;

  if (plan == NULL || plan->fallback_surfaces == NULL)
    {
      return 0;
    }

  for (i = 0; i < plan->fallback_surfaces->count; i++)
    {
      if (plan->fallback_surfaces->surfaces[i].producer_pass_index ==
          pass_index)
        {
          count++;
        }
    }

  return count;
}

static uint32_t fgfx_count_composites_for_pass(
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_render_pass_t *pass)
{
  uint32_t first_op;
  uint32_t end_op;
  uint32_t count = 0;
  size_t i;

  if (plan == NULL || pass == NULL || plan->composites == NULL)
    {
      return 0;
    }

  first_op = pass->first_op;
  end_op = pass->first_op + pass->op_count;
  for (i = 0; i < plan->composites->count; i++)
    {
      uint32_t op = plan->composites->composites[i].insert_after_op;
      if (op >= first_op && op < end_op)
        {
          count++;
        }
    }

  return count;
}

static fgfx_command_chain_break_reason_t
fgfx_chain_break_reason(const fgfx_command_chain_t *chain,
                        const fgfx_render_pass_t *pass,
                        bool gap_encodable)
{
  if (!gap_encodable)
    {
      return FGFX_COMMAND_CHAIN_BREAK_STATE_NOT_ENCODABLE;
    }

  if (pass->outcome == FGFX_PLAN_OUTCOME_UNSUPPORTED ||
      pass->kind == FGFX_RENDER_PASS_UNSUPPORTED)
    {
      return FGFX_COMMAND_CHAIN_BREAK_UNSUPPORTED;
    }

  if (pass->outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK)
    {
      return pass->fallback == FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE ?
             FGFX_COMMAND_CHAIN_BREAK_ORDERED_SOFTWARE :
             FGFX_COMMAND_CHAIN_BREAK_SOFTWARE_FALLBACK;
    }

  if (pass->barrier_count > 0)
    {
      return FGFX_COMMAND_CHAIN_BREAK_BARRIER_REQUIRED;
    }

  if (chain != NULL &&
      chain->kind != fgfx_command_chain_kind_from_outcome(pass->outcome))
    {
      return FGFX_COMMAND_CHAIN_BREAK_OUTCOME_CHANGE;
    }

  if (chain != NULL && chain->fallback != pass->fallback)
    {
      return FGFX_COMMAND_CHAIN_BREAK_FALLBACK_KIND_CHANGE;
    }

  return FGFX_COMMAND_CHAIN_BREAK_NONE;
}

static void fgfx_command_chain_plan_count_kind(
                                      fgfx_command_chain_plan_t *plan,
                                      fgfx_command_chain_kind_t kind)
{
  switch (kind)
    {
      case FGFX_COMMAND_CHAIN_NATIVE_HARDWARE:
        plan->native_hardware_count++;
        break;
      case FGFX_COMMAND_CHAIN_SOFTWARE_FALLBACK:
        plan->software_fallback_count++;
        break;
      case FGFX_COMMAND_CHAIN_SOFTWARE_OP:
        plan->software_op_count++;
        break;
      case FGFX_COMMAND_CHAIN_UNSUPPORTED:
        plan->unsupported_count++;
        break;
    }
}

static void fgfx_command_chain_add_pass(fgfx_command_chain_plan_t *chains,
                                        fgfx_command_chain_t *chain,
                                        const fgfx_frame_plan_t *plan,
                                        const fgfx_render_pass_t *pass,
                                        uint32_t pass_index)
{
  uint32_t end_op = pass->first_op + pass->op_count;
  uint32_t surface_count = fgfx_count_fallback_surfaces_for_pass(plan,
                                                                 pass_index);
  uint32_t composite_count = fgfx_count_composites_for_pass(plan, pass);

  chain->pass_count++;
  if (end_op > chain->first_op)
    {
      chain->op_count = end_op - chain->first_op;
    }
  chain->barrier_count += pass->barrier_count;
  chain->fallback_surface_count += surface_count;
  chain->synthetic_composite_count += composite_count;
  chain->estimated_submit_count += pass->cost.submit_count;
  fgfx_cost_add(&chain->cost, &pass->cost);

  chains->fallback_surface_count += surface_count;
  chains->synthetic_composite_count += composite_count;
  chains->estimated_submit_count += pass->cost.submit_count;
}

fgfx_status_t fgfx_frame_plan_build_command_chains_prepared(
                                    fgfx_command_chain_plan_t *chains,
                                    const fgfx_frame_plan_t *plan,
                                    const fgfx_display_list_t *list,
                                    uint32_t graph_pass_index)
{
  const fgfx_render_pass_plan_t *passes;
  size_t i;

  if (chains == NULL || plan == NULL || list == NULL || plan->passes == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_command_chain_plan_clear(chains);
  passes = plan->passes;
  chains->source_pass_overflow = passes->overflow;

  /*
   * Chain building consumes the prepared render-pass sequence exactly as-is.
   * It may merge adjacent compatible native spans, but it never reorders passes
   * or asks the planner to classify commands again.
   *
   * chain 构建严格消费已经准备好的 render-pass 顺序。它可以合并相邻且兼容的
   * native 片段，但不会重排 pass，也不会重新调用 planner 对 command 分类。
   */
  for (i = 0; i < passes->count; i++)
    {
      const fgfx_render_pass_t *pass = &passes->passes[i];
      fgfx_command_chain_kind_t kind =
        fgfx_command_chain_kind_from_outcome(pass->outcome);
      uint32_t pass_end_op;
      bool gap_encodable = true;
      bool merge = false;

      if (pass->op_count > 0 &&
          (pass->first_op >= list->count ||
           pass->op_count > list->count - pass->first_op))
        {
          return FGFX_ERR_INVALID;
        }

      pass_end_op = pass->first_op + pass->op_count;
      if (chains->count > 0)
        {
          fgfx_command_chain_t *last = &chains->chains[chains->count - 1];
          uint32_t last_end = last->first_op + last->op_count;
          fgfx_command_chain_break_reason_t reason;

          gap_encodable = fgfx_command_gap_encodable(list, &plan->caps,
                                                     last_end,
                                                     pass->first_op);
          reason = fgfx_chain_break_reason(last, pass, gap_encodable);
          merge = reason == FGFX_COMMAND_CHAIN_BREAK_NONE &&
                  last->kind == kind &&
                  last->fallback == pass->fallback &&
                  pass->barrier_count == 0 &&
                  pass->first_op >= last_end;

          if (merge)
            {
              fgfx_command_chain_add_pass(chains, last, plan, pass,
                                          (uint32_t)i);
              continue;
            }

          if (last->break_reason == FGFX_COMMAND_CHAIN_BREAK_NONE)
            {
              last->break_reason = reason;
            }
        }

      if (chains->chains == NULL || chains->count >= chains->capacity)
        {
          chains->chain_overflow = true;
          if (chains->count > 0)
            {
              chains->chains[chains->count - 1].break_reason =
                FGFX_COMMAND_CHAIN_BREAK_CHAIN_CAPACITY_OVERFLOW;
            }
          return FGFX_OK;
        }

      memset(&chains->chains[chains->count], 0,
             sizeof(chains->chains[chains->count]));
      chains->chains[chains->count].graph_pass_index = graph_pass_index;
      chains->chains[chains->count].first_pass = (uint32_t)i;
      chains->chains[chains->count].first_op = pass->first_op;
      chains->chains[chains->count].op_count = pass_end_op - pass->first_op;
      chains->chains[chains->count].kind = kind;
      chains->chains[chains->count].fallback = pass->fallback;
      chains->chains[chains->count].estimated_context_restart_count =
        chains->count == 0 ? 0u : 1u;
      chains->estimated_context_restart_count +=
        chains->chains[chains->count].estimated_context_restart_count;
      fgfx_command_chain_add_pass(chains, &chains->chains[chains->count],
                                  plan, pass, (uint32_t)i);
      fgfx_command_chain_plan_count_kind(chains, kind);
      chains->count++;
    }

  if (chains->source_pass_overflow && chains->count > 0 &&
      chains->chains[chains->count - 1].break_reason ==
        FGFX_COMMAND_CHAIN_BREAK_NONE)
    {
      chains->chains[chains->count - 1].break_reason =
        FGFX_COMMAND_CHAIN_BREAK_SOURCE_PLAN_OVERFLOW;
    }

  return FGFX_OK;
}
