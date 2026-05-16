/*
 * FGFX source note / FGFX 源码说明:
 * Resource requirement record creation and summaries.
 * resource requirement 记录创建与汇总。
 */

#include "fgfx_planner_resource_internal.h"

#include <string.h>

static void fgfx_resource_requirement_manifest_add_summary(
                              fgfx_resource_requirement_manifest_t *manifest,
                              const fgfx_resource_requirement_t *item)
{
  if (manifest == NULL || item == NULL)
    {
      return;
    }

  switch (item->kind)
    {
      case FGFX_RESOURCE_REQUIREMENT_GPU_READ_RESOURCE:
        manifest->gpu_read_resource_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_GPU_WRITE_TARGET:
        manifest->gpu_write_target_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_UPLOAD_HANDLE:
        manifest->upload_handle_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_BARRIER:
        manifest->barrier_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_FALLBACK_SURFACE:
        manifest->fallback_surface_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_SYNTHETIC_COMPOSITE:
        manifest->synthetic_composite_count++;
        break;
      case FGFX_RESOURCE_REQUIREMENT_READBACK_RISK:
        manifest->readback_risk_count++;
        break;
    }

  if (item->anonymous)
    {
      manifest->anonymous_count++;
    }
}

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
                              uint32_t synthetic_composite_count)
{
  fgfx_resource_requirement_t *item;

  if (manifest == NULL)
    {
      return false;
    }

  if (manifest->items == NULL || manifest->count >= manifest->capacity)
    {
      manifest->requirement_overflow = true;
      return false;
    }

  item = &manifest->items[manifest->count];
  memset(item, 0, sizeof(*item));
  item->chain_index = chain_index;
  item->island_index = island_index;
  item->graph_pass_index = chain != NULL ? chain->graph_pass_index : 0u;
  item->pass_index = pass_index;
  item->op_index = op_index;
  item->command_kind = command_kind;
  item->kind = kind;
  item->resource_id = resource_id;
  item->generation = generation;
  item->anonymous = anonymous;
  item->desired_access = desired_access;
  item->completed_access = completed_access;
  item->barrier_count = barrier_count;
  item->fallback_surface_count = fallback_surface_count;
  item->synthetic_composite_count = synthetic_composite_count;
  fgfx_resource_requirement_manifest_add_summary(manifest, item);
  manifest->count++;
  return true;
}

static bool fgfx_resource_requirement_add_ref(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              uint64_t resource_id,
                              uint64_t generation)
{
  if (resource_id == 0 || generation == 0)
    {
      return true;
    }

  return fgfx_resource_requirement_manifest_add(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, FGFX_RESOURCE_REQUIREMENT_GPU_READ_RESOURCE,
           resource_id, generation, false, FGFX_SURFACE_GPU_READ, 0u,
           0u, 0u, 0u) &&
         fgfx_resource_requirement_manifest_add(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, FGFX_RESOURCE_REQUIREMENT_UPLOAD_HANDLE,
           resource_id, generation, false, FGFX_SURFACE_GPU_READ, 0u,
           0u, 0u, 0u);
}

bool fgfx_resource_requirement_add_surface(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_surface_t *surface)
{
  if (!fgfx_surface_has_resource_identity(surface))
    {
      return true;
    }

  return fgfx_resource_requirement_add_ref(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, surface->resource_id, surface->generation);
}

static bool fgfx_resource_requirement_add_texture(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_texture_t *texture)
{
  if (texture == NULL)
    {
      return true;
    }

  if (fgfx_texture_has_resource_identity(texture))
    {
      return fgfx_resource_requirement_add_ref(
               manifest, chain_index, island_index, chain, pass_index,
               op_index, command_kind, texture->resource_id,
               texture->generation);
    }

  return fgfx_resource_requirement_add_surface(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, texture->surface);
}

bool fgfx_resource_requirement_add_material(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_material_t *material)
{
  if (material == NULL)
    {
      return true;
    }

  if (fgfx_material_has_resource_identity(material))
    {
      return fgfx_resource_requirement_add_ref(
               manifest, chain_index, island_index, chain, pass_index,
               op_index, command_kind, material->resource_id,
               material->generation);
    }

  return fgfx_resource_requirement_add_texture(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, material->texture);
}

bool fgfx_resource_requirement_add_mesh(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_mesh_t *mesh)
{
  if (mesh == NULL)
    {
      return true;
    }

  if (fgfx_mesh_has_resource_identity(mesh) &&
      !fgfx_resource_requirement_add_ref(
        manifest, chain_index, island_index, chain, pass_index, op_index,
        command_kind, mesh->resource_id, mesh->generation))
    {
      return false;
    }
  if (fgfx_vertex_buffer_has_resource_identity(&mesh->vertex_buffer) &&
      !fgfx_resource_requirement_add_ref(
        manifest, chain_index, island_index, chain, pass_index, op_index,
        command_kind, mesh->vertex_buffer.resource_id,
        mesh->vertex_buffer.generation))
    {
      return false;
    }
  if (mesh->index_buffer != NULL &&
      fgfx_index_buffer_has_resource_identity(mesh->index_buffer) &&
      !fgfx_resource_requirement_add_ref(
        manifest, chain_index, island_index, chain, pass_index, op_index,
        command_kind, mesh->index_buffer->resource_id,
        mesh->index_buffer->generation))
    {
      return false;
    }

  return true;
}

bool fgfx_resource_requirement_add_vertex_array(
                              fgfx_resource_requirement_manifest_t *manifest,
                              uint32_t chain_index,
                              uint32_t island_index,
                              const fgfx_command_chain_t *chain,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              const fgfx_vertex_array_t *array)
{
  if (array == NULL || array->index_buffer == NULL ||
      !fgfx_index_buffer_has_resource_identity(array->index_buffer))
    {
      return true;
    }

  return fgfx_resource_requirement_add_ref(
           manifest, chain_index, island_index, chain, pass_index, op_index,
           command_kind, array->index_buffer->resource_id,
           array->index_buffer->generation);
}
