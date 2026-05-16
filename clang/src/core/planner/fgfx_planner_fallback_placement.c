/*
 * FGFX source note / FGFX 源码说明:
 * Fallback placement plan construction.
 * fallback placement plan 构建。
 */

#include "fgfx_planner_fallback_placement_internal.h"

#include <limits.h>
#include <string.h>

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
