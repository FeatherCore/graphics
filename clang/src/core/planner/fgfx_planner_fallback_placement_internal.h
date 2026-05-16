/*
 * FGFX source note / FGFX 源码说明:
 * Private fallback placement planner contracts.
 * fallback placement planner 私有契约。
 */

#ifndef FGFX_PLANNER_FALLBACK_PLACEMENT_INTERNAL_H
#define FGFX_PLANNER_FALLBACK_PLACEMENT_INTERNAL_H

#include "fgfx_planner_chain_internal.h"

uint32_t fgfx_fallback_placement_blocker_bit(
                              fgfx_fallback_placement_blocker_t blocker);
void fgfx_fallback_placement_add_blocker(
                              fgfx_fallback_placement_t *placement,
                              fgfx_fallback_placement_blocker_t blocker);
const fgfx_command_island_resource_contract_t *
fgfx_fallback_placement_contract_for_island(
                              const fgfx_command_island_resource_contract_plan_t
                                *contracts,
                              uint32_t island_index);
const fgfx_abstract_command_list_t *
fgfx_fallback_placement_abstract_list_for_island(
                              const fgfx_abstract_command_list_manifest_t
                                *abstract_lists,
                              uint32_t island_index);
uint32_t fgfx_fallback_placement_island_index_for_chain(
                              const fgfx_command_island_plan_t *islands,
                              uint32_t chain_index);
bool fgfx_fallback_placement_find_bridge(
                              const fgfx_frame_plan_t *plan,
                              const fgfx_command_chain_t *chain,
                              const fgfx_command_island_t *island,
                              uint32_t *surface_index,
                              uint32_t *composite_index,
                              fgfx_fallback_cache_hint_t *cache_hint,
                              bool *cache_key_stable,
                              uint32_t *estimated_bytes);
void fgfx_fallback_placement_add_summary(
                              fgfx_fallback_placement_plan_t *plan,
                              const fgfx_fallback_placement_t *placement);

#endif
