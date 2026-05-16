/*
 * FGFX source note / FGFX 源码说明:
 * Cost-policy evaluation.
 * cost-policy 评估。
 */

#include "fgfx_planner_policy_internal.h"

#include <limits.h>
#include <string.h>

uint32_t fgfx_cost_policy_reason_bit(fgfx_cost_policy_reason_t reason)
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
