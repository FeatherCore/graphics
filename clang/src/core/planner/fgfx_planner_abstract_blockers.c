/*
 * FGFX source note / FGFX 源码说明:
 * Abstract command-list blocker mapping.
 * abstract command-list blocker 映射。
 */

#include "fgfx_planner_abstract_internal.h"

void fgfx_abstract_command_list_add_contract_blockers(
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

void fgfx_abstract_command_list_add_dry_run_blockers(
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
