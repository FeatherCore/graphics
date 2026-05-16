/*
 * FGFX source note / FGFX 源码说明:
 * Dry-run encode readiness reporting.
 * dry-run encode 就绪报告。
 */

#include "fgfx_planner_policy_internal.h"

#include <string.h>

uint32_t fgfx_dry_run_encode_blocker_bit(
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
