#include "fgfx_resource_internal.h"

#include <string.h>

size_t fgfx_resource_bytes_per_pixel(fgfx_format_t format)
{
  switch (format)
    {
      case FGFX_FORMAT_RGBA8888:
      case FGFX_FORMAT_ARGB8888:
        return 4;
      case FGFX_FORMAT_RGB565:
        return 2;
      case FGFX_FORMAT_A8:
        return 1;
      default:
        return 0;
    }
}

bool fgfx_surface_has_valid_pixels(const fgfx_surface_t *surface)
{
  size_t bpp;

  if (surface == NULL || surface->pixels == NULL ||
      surface->width == 0 || surface->height == 0)
    {
      return false;
    }

  bpp = fgfx_resource_bytes_per_pixel(surface->format);
  return bpp != 0 && surface->stride >= surface->width * bpp;
}

fgfx_color_t fgfx_resource_read_pixel(const fgfx_surface_t *surface,
                                             uint32_t x, uint32_t y)
{
  const uint8_t *p;
  uint16_t rgb565;
  fgfx_color_t color = {0, 0, 0, 0};

  if (!fgfx_surface_has_valid_pixels(surface) ||
      x >= surface->width || y >= surface->height)
    {
      return color;
    }

  p = surface->pixels + y * surface->stride +
      x * (uint32_t)fgfx_resource_bytes_per_pixel(surface->format);
  switch (surface->format)
    {
      case FGFX_FORMAT_RGBA8888:
        color.r = p[0];
        color.g = p[1];
        color.b = p[2];
        color.a = p[3];
        break;

      case FGFX_FORMAT_ARGB8888:
        color.a = p[0];
        color.r = p[1];
        color.g = p[2];
        color.b = p[3];
        break;

      case FGFX_FORMAT_RGB565:
        rgb565 = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
        color.r = (uint8_t)((((rgb565 >> 11) & 0x1f) * 255) / 31);
        color.g = (uint8_t)((((rgb565 >> 5) & 0x3f) * 255) / 63);
        color.b = (uint8_t)(((rgb565 & 0x1f) * 255) / 31);
        color.a = 255;
        break;

      case FGFX_FORMAT_A8:
        color.r = 255;
        color.g = 255;
        color.b = 255;
        color.a = p[0];
        break;
    }

  return color;
}

void fgfx_resource_write_pixel(fgfx_surface_t *surface,
                                      uint32_t x, uint32_t y,
                                      fgfx_color_t color)
{
  uint8_t *p;
  uint16_t rgb565;

  if (!fgfx_surface_has_valid_pixels(surface) ||
      x >= surface->width || y >= surface->height)
    {
      return;
    }

  p = surface->pixels + y * surface->stride +
      x * (uint32_t)fgfx_resource_bytes_per_pixel(surface->format);
  switch (surface->format)
    {
      case FGFX_FORMAT_RGBA8888:
        p[0] = color.r;
        p[1] = color.g;
        p[2] = color.b;
        p[3] = color.a;
        break;

      case FGFX_FORMAT_ARGB8888:
        p[0] = color.a;
        p[1] = color.r;
        p[2] = color.g;
        p[3] = color.b;
        break;

      case FGFX_FORMAT_RGB565:
        rgb565 = (uint16_t)(((color.r * 31 + 127) / 255) << 11) |
                 (uint16_t)(((color.g * 63 + 127) / 255) << 5) |
                 (uint16_t)((color.b * 31 + 127) / 255);
        p[0] = (uint8_t)(rgb565 & 0xff);
        p[1] = (uint8_t)(rgb565 >> 8);
        break;

      case FGFX_FORMAT_A8:
        p[0] = color.a;
        break;
    }
}

void fgfx_resource_registry_init(fgfx_resource_registry_t *registry,
                                 fgfx_resource_entry_t *entries,
                                 size_t capacity)
{
  if (registry == NULL)
    {
      return;
    }

  registry->entries = entries;
  registry->count = 0;
  registry->capacity = capacity;
  registry->next_resource_id = 1;
  if (entries != NULL && capacity > 0)
    {
      memset(entries, 0, capacity * sizeof(entries[0]));
    }
}

fgfx_resource_entry_t *fgfx_resource_registry_find(
                                 const fgfx_resource_registry_t *registry,
                                 uint64_t resource_id)
{
  size_t i;

  if (registry == NULL || registry->entries == NULL || resource_id == 0u)
    {
      return NULL;
    }

  for (i = 0; i < registry->capacity; i++)
    {
      fgfx_resource_entry_t *entry =
        (fgfx_resource_entry_t *)&registry->entries[i];
      if (entry->valid && entry->resource_id == resource_id)
        {
          return entry;
        }
    }

  return NULL;
}

fgfx_status_t fgfx_resource_registry_register(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_resource_kind_t kind,
                                 fgfx_format_t format,
                                 uint32_t width,
                                 uint32_t height,
                                 uint32_t stride,
                                 uint32_t flags,
                                 fgfx_resource_entry_t **out_entry)
{
  size_t i;

  if (out_entry != NULL)
    {
      *out_entry = NULL;
    }

  if (registry == NULL || registry->entries == NULL ||
      registry->capacity == 0 || kind == 0)
    {
      return FGFX_ERR_INVALID;
    }

  for (i = 0; i < registry->capacity; i++)
    {
      fgfx_resource_entry_t *entry = &registry->entries[i];
      if (entry->valid)
        {
          continue;
        }

      memset(entry, 0, sizeof(*entry));
      entry->valid = true;
      entry->resource_id = registry->next_resource_id++;
      if (entry->resource_id == 0u)
        {
          entry->resource_id = registry->next_resource_id++;
        }

      entry->generation = 1;
      entry->kind = kind;
      entry->format = format;
      entry->width = width;
      entry->height = height;
      entry->stride = stride;
      entry->flags = flags;
      registry->count++;
      if (out_entry != NULL)
        {
          *out_entry = entry;
        }

      return FGFX_OK;
    }

  return FGFX_ERR_NOMEM;
}

fgfx_status_t fgfx_resource_registry_register_surface(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_surface_t *surface,
                                 fgfx_resource_kind_t kind,
                                 uint32_t flags)
{
  fgfx_resource_entry_t *entry;
  fgfx_status_t ret;

  if (surface == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  ret = fgfx_resource_registry_register(registry, kind, surface->format,
                                        surface->width, surface->height,
                                        surface->stride, flags, &entry);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  fgfx_surface_attach_resource(surface, entry);
  return FGFX_OK;
}

fgfx_status_t fgfx_resource_registry_register_vertex_buffer(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_vertex_buffer_t *buffer,
                                 uint32_t flags)
{
  fgfx_resource_entry_t *entry;
  fgfx_status_t ret;

  if (buffer == NULL || buffer->vertices == NULL ||
      buffer->vertex_count == 0)
    {
      return FGFX_ERR_INVALID;
    }

  ret = fgfx_resource_registry_register(
      registry, FGFX_RESOURCE_VERTEX_BUFFER, FGFX_FORMAT_RGBA8888,
      (uint32_t)buffer->vertex_count, 1u, (uint32_t)sizeof(fgfx_vertex_t),
      flags, &entry);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  fgfx_vertex_buffer_attach_resource(buffer, entry);
  return FGFX_OK;
}

fgfx_status_t fgfx_resource_registry_register_index_buffer(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_index_buffer_t *buffer,
                                 uint32_t flags)
{
  fgfx_resource_entry_t *entry;
  fgfx_status_t ret;
  uint32_t stride;

  if (buffer == NULL || buffer->indices == NULL ||
      buffer->index_count == 0 ||
      (buffer->index_type != FGFX_INDEX_U16 &&
       buffer->index_type != FGFX_INDEX_U32))
    {
      return FGFX_ERR_INVALID;
    }

  stride = buffer->index_type == FGFX_INDEX_U16 ? 2u : 4u;
  ret = fgfx_resource_registry_register(
      registry, FGFX_RESOURCE_INDEX_BUFFER, FGFX_FORMAT_RGBA8888,
      (uint32_t)buffer->index_count, 1u, stride, flags, &entry);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  fgfx_index_buffer_attach_resource(buffer, entry);
  return FGFX_OK;
}

fgfx_status_t fgfx_resource_registry_register_mesh(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_mesh_t *mesh,
                                 uint32_t flags)
{
  fgfx_resource_entry_t *entry;
  fgfx_status_t ret;
  uint32_t index_count = 0;

  if (mesh == NULL || mesh->vertex_buffer.vertices == NULL ||
      mesh->vertex_buffer.vertex_count == 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (mesh->index_buffer != NULL)
    {
      index_count = (uint32_t)mesh->index_buffer->index_count;
    }

  ret = fgfx_resource_registry_register(
      registry, FGFX_RESOURCE_MESH, FGFX_FORMAT_RGBA8888,
      (uint32_t)mesh->vertex_buffer.vertex_count, index_count, 0u, flags,
      &entry);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  fgfx_mesh_attach_resource(mesh, entry);
  return FGFX_OK;
}

fgfx_status_t fgfx_resource_registry_register_texture(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_texture_t *texture,
                                 uint32_t flags)
{
  fgfx_resource_entry_t *entry;
  fgfx_status_t ret;

  if (texture == NULL ||
      !fgfx_surface_has_valid_pixels(texture->surface))
    {
      return FGFX_ERR_INVALID;
    }

  ret = fgfx_resource_registry_register(
      registry, FGFX_RESOURCE_TEXTURE, texture->surface->format,
      texture->surface->width, texture->surface->height,
      texture->surface->stride, flags, &entry);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  fgfx_texture_attach_resource(texture, entry);
  return FGFX_OK;
}

fgfx_status_t fgfx_resource_registry_register_render_target(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_surface_t *surface,
                                 uint32_t flags)
{
  return fgfx_resource_registry_register_surface(
      registry, surface, FGFX_RESOURCE_RENDER_TARGET, flags);
}

fgfx_status_t fgfx_resource_registry_register_material(
                                 fgfx_resource_registry_t *registry,
                                 fgfx_material_t *material,
                                 uint32_t flags)
{
  fgfx_resource_entry_t *entry;
  fgfx_status_t ret;

  if (material == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  ret = fgfx_resource_registry_register(
      registry, FGFX_RESOURCE_MATERIAL, FGFX_FORMAT_RGBA8888,
      1u, 1u, 0u, flags, &entry);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  fgfx_material_attach_resource(material, entry);
  return FGFX_OK;
}

fgfx_status_t fgfx_resource_registry_bump(
                                 fgfx_resource_registry_t *registry,
                                 uint64_t resource_id,
                                 uint64_t *generation)
{
  fgfx_resource_entry_t *entry =
    fgfx_resource_registry_find(registry, resource_id);

  if (entry == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  entry->generation++;
  if (entry->generation == 0u)
    {
      entry->generation = 1u;
    }

  if (generation != NULL)
    {
      *generation = entry->generation;
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_resource_registry_release(
                                 fgfx_resource_registry_t *registry,
                                 uint64_t resource_id)
{
  fgfx_resource_entry_t *entry =
    fgfx_resource_registry_find(registry, resource_id);

  if (registry == NULL || entry == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(entry, 0, sizeof(*entry));
  if (registry->count > 0)
    {
      registry->count--;
    }

  return FGFX_OK;
}

void fgfx_resource_entry_set_cache_policy(fgfx_resource_entry_t *entry,
                                          fgfx_cache_class_t cache_class,
                                          fgfx_cache_priority_t priority,
                                          size_t estimated_bytes,
                                          uint32_t cache_flags)
{
  if (entry == NULL || !entry->valid)
    {
      return;
    }

  entry->cache_class = cache_class;
  entry->cache_priority = priority;
  entry->cache_bytes = estimated_bytes;
  entry->cache_flags = cache_flags;
}

fgfx_status_t fgfx_resource_registry_set_cache_policy(
                                 fgfx_resource_registry_t *registry,
                                 uint64_t resource_id,
                                 fgfx_cache_class_t cache_class,
                                 fgfx_cache_priority_t priority,
                                 size_t estimated_bytes,
                                 uint32_t cache_flags)
{
  fgfx_resource_entry_t *entry =
    fgfx_resource_registry_find(registry, resource_id);

  if (entry == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_resource_entry_set_cache_policy(entry, cache_class, priority,
                                       estimated_bytes, cache_flags);
  return FGFX_OK;
}

