/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_resource_internal.h"

#define FGFX_SURFACE_OWNER_MASK \
  (FGFX_SURFACE_CPU_READ | FGFX_SURFACE_CPU_WRITE | \
   FGFX_SURFACE_GPU_READ | FGFX_SURFACE_GPU_WRITE | \
   FGFX_SURFACE_DISPLAY_READ)

#define FGFX_SURFACE_DIRTY_MASK \
  (FGFX_SURFACE_DIRTY_CPU | FGFX_SURFACE_DIRTY_GPU)

static bool has_any(uint32_t state, uint32_t mask)
{
  return (state & mask) != 0u;
}

static uint32_t owner_bits(uint32_t state)
{
  return state & FGFX_SURFACE_OWNER_MASK;
}

void fgfx_barrier_plan_init(fgfx_barrier_plan_t *plan,
                            fgfx_barrier_op_t *ops, size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  plan->ops = ops;
  plan->count = 0;
  plan->capacity = capacity;
  plan->overflow = false;
}

void fgfx_barrier_plan_clear(fgfx_barrier_plan_t *plan)
{
  if (plan == NULL)
    {
      return;
    }

  plan->count = 0;
  plan->overflow = false;
}

fgfx_status_t fgfx_barrier_plan_add(fgfx_barrier_plan_t *plan,
                                    fgfx_barrier_op_t op)
{
  if (plan == NULL)
    {
      return FGFX_OK;
    }

  if (plan->ops == NULL || plan->count >= plan->capacity)
    {
      plan->overflow = true;
      return FGFX_OK;
    }

  plan->ops[plan->count++] = op;
  return FGFX_OK;
}

uint32_t fgfx_surface_get_state(const fgfx_surface_t *surface)
{
  return surface == NULL ? 0u : surface->state;
}

void fgfx_surface_set_state(fgfx_surface_t *surface, uint32_t state)
{
  if (surface != NULL)
    {
      surface->state = state;
    }
}

void fgfx_surface_set_resource(fgfx_surface_t *surface, uint64_t resource_id,
                               uint64_t generation)
{
  if (surface != NULL)
    {
      surface->resource_id = resource_id;
      surface->generation = generation;
      surface->resource_entry = NULL;
    }
}

void fgfx_surface_attach_resource(fgfx_surface_t *surface,
                                  fgfx_resource_entry_t *entry)
{
  if (surface == NULL)
    {
      return;
    }

  if (entry == NULL || !entry->valid)
    {
      surface->resource_id = 0;
      surface->generation = 0;
      surface->resource_entry = NULL;
      return;
    }

  surface->resource_id = entry->resource_id;
  surface->generation = entry->generation;
  surface->resource_entry = entry;
}

void fgfx_surface_bump_generation(fgfx_surface_t *surface)
{
  if (surface != NULL)
    {
      surface->generation++;
      if (surface->generation == 0u)
        {
          surface->generation = 1u;
        }

      if (surface->resource_entry != NULL &&
          surface->resource_entry->valid &&
          surface->resource_entry->resource_id == surface->resource_id)
        {
          surface->resource_entry->generation = surface->generation;
          surface->resource_entry->format = surface->format;
          surface->resource_entry->width = surface->width;
          surface->resource_entry->height = surface->height;
          surface->resource_entry->stride = surface->stride;
        }
    }
}

bool fgfx_surface_has_resource_identity(const fgfx_surface_t *surface)
{
  return surface != NULL && surface->resource_id != 0u;
}

void fgfx_vertex_buffer_set_resource(fgfx_vertex_buffer_t *buffer,
                                     uint64_t resource_id,
                                     uint64_t generation)
{
  if (buffer != NULL)
    {
      buffer->resource_id = resource_id;
      buffer->generation = generation;
      buffer->resource_entry = NULL;
    }
}

void fgfx_vertex_buffer_attach_resource(fgfx_vertex_buffer_t *buffer,
                                        fgfx_resource_entry_t *entry)
{
  if (buffer == NULL)
    {
      return;
    }

  if (entry == NULL || !entry->valid)
    {
      fgfx_vertex_buffer_set_resource(buffer, 0u, 0u);
      return;
    }

  buffer->resource_id = entry->resource_id;
  buffer->generation = entry->generation;
  buffer->resource_entry = entry;
}

void fgfx_vertex_buffer_bump_generation(fgfx_vertex_buffer_t *buffer)
{
  if (buffer != NULL)
    {
      buffer->generation++;
      if (buffer->generation == 0u)
        {
          buffer->generation = 1u;
        }

      if (buffer->resource_entry != NULL &&
          buffer->resource_entry->valid &&
          buffer->resource_entry->resource_id == buffer->resource_id)
        {
          buffer->resource_entry->generation = buffer->generation;
          buffer->resource_entry->width = (uint32_t)buffer->vertex_count;
          buffer->resource_entry->height = 1u;
          buffer->resource_entry->stride = (uint32_t)sizeof(fgfx_vertex_t);
        }
    }
}

bool fgfx_vertex_buffer_has_resource_identity(
                                     const fgfx_vertex_buffer_t *buffer)
{
  return buffer != NULL && buffer->resource_id != 0u;
}

void fgfx_index_buffer_set_resource(fgfx_index_buffer_t *buffer,
                                    uint64_t resource_id,
                                    uint64_t generation)
{
  if (buffer != NULL)
    {
      buffer->resource_id = resource_id;
      buffer->generation = generation;
      buffer->resource_entry = NULL;
    }
}

void fgfx_index_buffer_attach_resource(fgfx_index_buffer_t *buffer,
                                       fgfx_resource_entry_t *entry)
{
  if (buffer == NULL)
    {
      return;
    }

  if (entry == NULL || !entry->valid)
    {
      fgfx_index_buffer_set_resource(buffer, 0u, 0u);
      return;
    }

  buffer->resource_id = entry->resource_id;
  buffer->generation = entry->generation;
  buffer->resource_entry = entry;
}

void fgfx_index_buffer_bump_generation(fgfx_index_buffer_t *buffer)
{
  if (buffer != NULL)
    {
      buffer->generation++;
      if (buffer->generation == 0u)
        {
          buffer->generation = 1u;
        }

      if (buffer->resource_entry != NULL &&
          buffer->resource_entry->valid &&
          buffer->resource_entry->resource_id == buffer->resource_id)
        {
          buffer->resource_entry->generation = buffer->generation;
          buffer->resource_entry->width = (uint32_t)buffer->index_count;
          buffer->resource_entry->height = 1u;
          buffer->resource_entry->stride =
            buffer->index_type == FGFX_INDEX_U16 ? 2u : 4u;
        }
    }
}

bool fgfx_index_buffer_has_resource_identity(
                                    const fgfx_index_buffer_t *buffer)
{
  return buffer != NULL && buffer->resource_id != 0u;
}

void fgfx_mesh_set_resource(fgfx_mesh_t *mesh, uint64_t resource_id,
                            uint64_t generation)
{
  if (mesh != NULL)
    {
      mesh->resource_id = resource_id;
      mesh->generation = generation;
      mesh->resource_entry = NULL;
    }
}

void fgfx_mesh_attach_resource(fgfx_mesh_t *mesh,
                               fgfx_resource_entry_t *entry)
{
  if (mesh == NULL)
    {
      return;
    }

  if (entry == NULL || !entry->valid)
    {
      fgfx_mesh_set_resource(mesh, 0u, 0u);
      return;
    }

  mesh->resource_id = entry->resource_id;
  mesh->generation = entry->generation;
  mesh->resource_entry = entry;
}

void fgfx_mesh_bump_generation(fgfx_mesh_t *mesh)
{
  if (mesh != NULL)
    {
      mesh->generation++;
      if (mesh->generation == 0u)
        {
          mesh->generation = 1u;
        }

      if (mesh->resource_entry != NULL &&
          mesh->resource_entry->valid &&
          mesh->resource_entry->resource_id == mesh->resource_id)
        {
          mesh->resource_entry->generation = mesh->generation;
          mesh->resource_entry->width =
            (uint32_t)mesh->vertex_buffer.vertex_count;
          mesh->resource_entry->height = mesh->index_buffer == NULL ? 0u :
            (uint32_t)mesh->index_buffer->index_count;
        }
    }
}

bool fgfx_mesh_has_resource_identity(const fgfx_mesh_t *mesh)
{
  return mesh != NULL && mesh->resource_id != 0u;
}

void fgfx_texture_set_resource(fgfx_texture_t *texture,
                               uint64_t resource_id,
                               uint64_t generation)
{
  if (texture != NULL)
    {
      texture->resource_id = resource_id;
      texture->generation = generation;
      texture->resource_entry = NULL;
    }
}

void fgfx_texture_attach_resource(fgfx_texture_t *texture,
                                  fgfx_resource_entry_t *entry)
{
  if (texture == NULL)
    {
      return;
    }

  if (entry == NULL || !entry->valid)
    {
      fgfx_texture_set_resource(texture, 0u, 0u);
      return;
    }

  texture->resource_id = entry->resource_id;
  texture->generation = entry->generation;
  texture->resource_entry = entry;
}

void fgfx_texture_bump_generation(fgfx_texture_t *texture)
{
  if (texture != NULL)
    {
      texture->generation++;
      if (texture->generation == 0u)
        {
          texture->generation = 1u;
        }

      if (texture->resource_entry != NULL &&
          texture->resource_entry->valid &&
          texture->resource_entry->resource_id == texture->resource_id)
        {
          texture->resource_entry->generation = texture->generation;
          if (texture->surface != NULL)
            {
              texture->resource_entry->format = texture->surface->format;
              texture->resource_entry->width = texture->surface->width;
              texture->resource_entry->height = texture->surface->height;
              texture->resource_entry->stride = texture->surface->stride;
            }
        }
    }
}

bool fgfx_texture_has_resource_identity(const fgfx_texture_t *texture)
{
  return texture != NULL && texture->resource_id != 0u;
}

fgfx_status_t fgfx_texture_from_render_target(fgfx_texture_t *texture,
                                              const fgfx_surface_t *target)
{
  if (texture == NULL || !fgfx_surface_has_valid_pixels(target) ||
      !fgfx_surface_has_resource_identity(target))
    {
      return FGFX_ERR_INVALID;
    }

  texture->surface = target;
  texture->resource_id = target->resource_id;
  texture->generation = target->generation;
  texture->resource_entry = target->resource_entry;
  return FGFX_OK;
}

void fgfx_material_set_resource(fgfx_material_t *material,
                                uint64_t resource_id,
                                uint64_t generation)
{
  if (material != NULL)
    {
      material->resource_id = resource_id;
      material->generation = generation;
      material->resource_entry = NULL;
    }
}

void fgfx_material_attach_resource(fgfx_material_t *material,
                                   fgfx_resource_entry_t *entry)
{
  if (material == NULL)
    {
      return;
    }

  if (entry == NULL || !entry->valid)
    {
      fgfx_material_set_resource(material, 0u, 0u);
      return;
    }

  material->resource_id = entry->resource_id;
  material->generation = entry->generation;
  material->resource_entry = entry;
}

void fgfx_material_bump_generation(fgfx_material_t *material)
{
  if (material != NULL)
    {
      material->generation++;
      if (material->generation == 0u)
        {
          material->generation = 1u;
        }

      if (material->resource_entry != NULL &&
          material->resource_entry->valid &&
          material->resource_entry->resource_id == material->resource_id)
        {
          material->resource_entry->generation = material->generation;
        }
    }
}

bool fgfx_material_has_resource_identity(const fgfx_material_t *material)
{
  return material != NULL && material->resource_id != 0u;
}

fgfx_status_t fgfx_surface_prepare(fgfx_surface_t *surface,
                                   uint32_t desired_access,
                                   fgfx_barrier_plan_t *plan)
{
  uint32_t desired_owner;
  uint32_t current_owner;

  if (surface == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  desired_owner = owner_bits(desired_access);
  current_owner = owner_bits(surface->state);

  if (desired_owner == 0u)
    {
      return FGFX_OK;
    }

  if (has_any(desired_owner, FGFX_SURFACE_GPU_READ |
                             FGFX_SURFACE_DISPLAY_READ) &&
      has_any(surface->state, FGFX_SURFACE_DIRTY_CPU))
    {
      fgfx_barrier_plan_add(plan, FGFX_BARRIER_FLUSH_CPU);
      surface->state &= ~FGFX_SURFACE_DIRTY_CPU;
    }

  if (has_any(desired_owner, FGFX_SURFACE_CPU_READ |
                             FGFX_SURFACE_CPU_WRITE) &&
      has_any(surface->state, FGFX_SURFACE_DIRTY_GPU))
    {
      fgfx_barrier_plan_add(plan, FGFX_BARRIER_WAIT_GPU);
      fgfx_barrier_plan_add(plan, FGFX_BARRIER_INVALIDATE_CPU);
      surface->state &= ~FGFX_SURFACE_DIRTY_GPU;
    }

  if (has_any(desired_owner, FGFX_SURFACE_DISPLAY_READ))
    {
      if (has_any(surface->state, FGFX_SURFACE_DIRTY_GPU))
        {
          fgfx_barrier_plan_add(plan, FGFX_BARRIER_WAIT_GPU);
          surface->state &= ~FGFX_SURFACE_DIRTY_GPU;
        }

      fgfx_barrier_plan_add(plan, FGFX_BARRIER_DISPLAY_SYNC);
    }

  if (current_owner != 0u && (current_owner & desired_owner) == 0u)
    {
      fgfx_barrier_plan_add(plan, FGFX_BARRIER_OWNERSHIP_TRANSFER);
    }

  surface->state = (surface->state & ~FGFX_SURFACE_OWNER_MASK) |
                   desired_owner;
  return FGFX_OK;
}

fgfx_status_t fgfx_surface_commit(fgfx_surface_t *surface,
                                  uint32_t completed_access)
{
  uint32_t completed_owner;
  bool wrote;

  if (surface == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  wrote = has_any(completed_access, FGFX_SURFACE_CPU_WRITE |
                                    FGFX_SURFACE_GPU_WRITE);
  completed_owner = owner_bits(completed_access);
  if (completed_owner != 0u)
    {
      surface->state = (surface->state & ~FGFX_SURFACE_OWNER_MASK) |
                       completed_owner;
    }

  if (has_any(completed_access, FGFX_SURFACE_CPU_WRITE))
    {
      surface->state |= FGFX_SURFACE_DIRTY_CPU;
      surface->state &= ~FGFX_SURFACE_DIRTY_GPU;
      surface->state = (surface->state & ~FGFX_SURFACE_OWNER_MASK) |
                       FGFX_SURFACE_CPU_WRITE;
    }

  if (has_any(completed_access, FGFX_SURFACE_GPU_WRITE))
    {
      surface->state |= FGFX_SURFACE_DIRTY_GPU;
      surface->state &= ~FGFX_SURFACE_DIRTY_CPU;
      surface->state = (surface->state & ~FGFX_SURFACE_OWNER_MASK) |
                       FGFX_SURFACE_GPU_WRITE;
    }

  if (wrote)
    {
      fgfx_surface_bump_generation(surface);
    }

  return FGFX_OK;
}
