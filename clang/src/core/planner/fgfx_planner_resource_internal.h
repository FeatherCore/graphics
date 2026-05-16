/*
 * FGFX source note / FGFX 源码说明:
 * Private resource requirement planner contracts.
 * resource requirement planner 私有契约。
 */

#ifndef FGFX_PLANNER_RESOURCE_INTERNAL_H
#define FGFX_PLANNER_RESOURCE_INTERNAL_H

#include "../fgfx_planner_internal.h"

bool fgfx_resource_requirement_manifest_add(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              fgfx_resource_requirement_kind_t kind,
                              uint64_t resource_id,
                              uint64_t generation,
                              bool anonymous,
                              uint32_t desired_access,
                              uint32_t completed_access,
                              uint32_t barrier_count,
                              uint32_t fallback_surface_count,
                              uint32_t synthetic_composite_count);
bool fgfx_resource_requirement_add_surface(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_surface_t *surface);
bool fgfx_resource_requirement_add_material(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_material_t *material);
bool fgfx_resource_requirement_add_mesh(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_mesh_t *mesh);
bool fgfx_resource_requirement_add_vertex_array(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_vertex_array_t *array);
bool fgfx_resource_requirement_add_command_inputs(
                              fgfx_resource_requirement_manifest_t *manifest,
                              const fgfx_frame_plan_t *plan,
                              const fgfx_command_chain_t *chain,
                              uint32_t chain_index,
                              uint32_t island_index,
                              uint32_t op_index,
                              const fgfx_command_t *cmd);

#endif
