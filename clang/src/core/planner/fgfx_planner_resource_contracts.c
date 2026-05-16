/*
 * FGFX source note / FGFX 源码说明:
 * Island resource contract construction.
 * island resource contract 构建。
 */

#include "../fgfx_planner_internal.h"

#include <string.h>

uint32_t fgfx_command_island_contract_blocker_bit(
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
