/*
 * FGFX source note / FGFX 源码说明:
 * Fallback placement island lookup and bridge detection.
 * fallback placement island 查找与 bridge 检测。
 */

#include "fgfx_planner_fallback_placement_internal.h"

#include <limits.h>

const fgfx_command_island_resource_contract_t *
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

const fgfx_abstract_command_list_t *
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

uint32_t fgfx_fallback_placement_island_index_for_chain(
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

bool fgfx_fallback_placement_find_bridge(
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
