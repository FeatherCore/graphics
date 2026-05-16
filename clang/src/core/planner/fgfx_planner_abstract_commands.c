/*
 * FGFX source note / FGFX 源码说明:
 * Abstract command-list manifest construction.
 * abstract command-list manifest 构建。
 */

#include "fgfx_planner_abstract_internal.h"

#include <limits.h>
#include <string.h>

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
