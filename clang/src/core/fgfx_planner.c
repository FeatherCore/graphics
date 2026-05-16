/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_planner_internal.h"
#include "fgfx_planner_pass_internal.h"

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

typedef struct
{
  const fgfx_backend_t *backend;
  fgfx_caps_t caps;
  fgfx_plan_backend_t kind;
} fgfx_planner_backend_view_t;

static fgfx_status_t fgfx_planner_backend_view_init(
                              fgfx_planner_backend_view_t *view,
                              const fgfx_backend_t *backend);
static fgfx_status_t fgfx_planner_backend_view_estimate(
                              const fgfx_planner_backend_view_t *view,
                              const fgfx_display_list_t *list,
                              const fgfx_surface_t *target,
                              const fgfx_frame_plan_t *plan,
                              fgfx_cost_t *cost);

static fgfx_status_t fgfx_planner_backend_view_init(
                              fgfx_planner_backend_view_t *view,
                              const fgfx_backend_t *backend)
{
  const fgfx_backend_t *soft_backend;
  const fgfx_backend_t *actual_backend;

  if (view == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(view, 0, sizeof(*view));
  soft_backend = fgfx_soft_backend();
  actual_backend = backend == NULL ? soft_backend : backend;
  if (actual_backend == NULL || actual_backend->get_caps == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  view->backend = actual_backend;
  view->caps = actual_backend->get_caps(actual_backend);
  view->kind = actual_backend == soft_backend ? FGFX_PLAN_BACKEND_SOFT :
                                                FGFX_PLAN_BACKEND_NATIVE;
  return FGFX_OK;
}

static fgfx_status_t fgfx_planner_backend_view_estimate(
                              const fgfx_planner_backend_view_t *view,
                              const fgfx_display_list_t *list,
                              const fgfx_surface_t *target,
                              const fgfx_frame_plan_t *plan,
                              fgfx_cost_t *cost)
{
  if (view == NULL || view->backend == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (view->backend->estimate != NULL)
    {
      return view->backend->estimate(view->backend, list, target, plan, cost);
    }

  return fgfx_default_estimate(list, target, plan, cost);
}

fgfx_status_t fgfx_frame_plan_build(fgfx_frame_plan_t *plan,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_backend_t *backend,
                                    const fgfx_tile_policy_t *policy)
{
  const fgfx_command_t *commands;
  fgfx_planner_backend_view_t backend_view;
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

  status = fgfx_planner_backend_view_init(&backend_view, backend);
  if (status != FGFX_OK)
    {
      return status;
    }

  memset(&plan->stats, 0, sizeof(plan->stats));
  memset(&plan->cost, 0, sizeof(plan->cost));
  memset(&plan->outcomes, 0, sizeof(plan->outcomes));
  plan->caps = backend_view.caps;
  plan->backend_kind = backend_view.kind;

  status = fgfx_display_list_analyze(list, target, policy, plan->dirty,
                                     plan->tiles);
  if (status != FGFX_OK)
    {
      return status;
    }

  if (plan->passes != NULL)
    {
      status = fgfx_build_render_passes(plan, list, target,
                                        backend_view.kind);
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

      if (backend_supported && backend_view.kind == FGFX_PLAN_BACKEND_NATIVE)
        {
          plan->outcomes.native_hardware++;
          plan->stats.native_ops++;
        }
      else if (backend_supported &&
               backend_view.kind == FGFX_PLAN_BACKEND_SOFT)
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

  status = fgfx_planner_backend_view_estimate(&backend_view, list, target,
                                              plan, &plan->cost);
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
