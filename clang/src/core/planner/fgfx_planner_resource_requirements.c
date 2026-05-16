/*
 * FGFX source note / FGFX 源码说明:
 * Resource requirement plan construction.
 * resource requirement plan 构建。
 */

#include "fgfx_planner_resource_internal.h"

#include <limits.h>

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
