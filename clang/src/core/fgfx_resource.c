#include <fgfx/fgfx.h>

#include <string.h>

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

static size_t fgfx_resource_bytes_per_pixel(fgfx_format_t format)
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

static bool fgfx_surface_has_valid_pixels(const fgfx_surface_t *surface)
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

static fgfx_color_t fgfx_resource_read_pixel(const fgfx_surface_t *surface,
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

static void fgfx_resource_write_pixel(fgfx_surface_t *surface,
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

void fgfx_resource_cache_init(fgfx_resource_cache_t *cache,
                              fgfx_resource_cache_entry_t *entries,
                              size_t entry_capacity,
                              void *pixels,
                              size_t pixel_capacity)
{
  if (cache == NULL)
    {
      return;
    }

  memset(cache, 0, sizeof(*cache));
  cache->entries = entries;
  cache->entry_capacity = entry_capacity;
  cache->pixels = (uint8_t *)pixels;
  cache->pixel_capacity = pixel_capacity;
  if (entries != NULL && entry_capacity > 0)
    {
      memset(entries, 0, entry_capacity * sizeof(entries[0]));
    }
}

void fgfx_resource_cache_clear(fgfx_resource_cache_t *cache)
{
  if (cache == NULL)
    {
      return;
    }

  if (cache->entries != NULL && cache->entry_capacity > 0)
    {
      memset(cache->entries, 0,
             cache->entry_capacity * sizeof(cache->entries[0]));
    }

  cache->entry_count = 0;
  cache->pixels_used = 0;
  cache->frame_counter = 0;
}

void fgfx_resource_cache_invalidate_resource(fgfx_resource_cache_t *cache,
                                             uint64_t resource_id)
{
  size_t i;

  if (cache == NULL || cache->entries == NULL || resource_id == 0u)
    {
      return;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_resource_cache_entry_t *entry = &cache->entries[i];
      if (entry->valid && entry->resource_id == resource_id)
        {
          entry->valid = false;
        }
    }
}

void fgfx_resource_cache_set_policy(fgfx_resource_cache_t *cache,
                                    const fgfx_cache_policy_t *policy)
{
  if (cache == NULL)
    {
      return;
    }

  if (policy == NULL)
    {
      cache->has_policy = false;
      memset(&cache->policy, 0, sizeof(cache->policy));
      return;
    }

  cache->has_policy = true;
  cache->policy = *policy;
}

static bool fgfx_resource_cache_policy_applies(
                                      const fgfx_resource_cache_t *cache,
                                      fgfx_cache_class_t cache_class)
{
  return cache != NULL && cache->has_policy &&
         cache->policy.cache_class == cache_class;
}

static size_t fgfx_resource_cache_entry_budget(
                                      const fgfx_resource_cache_t *cache,
                                      fgfx_cache_class_t cache_class)
{
  if (!fgfx_resource_cache_policy_applies(cache, cache_class) ||
      cache->policy.entry_budget == 0)
    {
      return cache == NULL ? 0 : cache->entry_capacity;
    }

  return cache->policy.entry_budget < cache->entry_capacity ?
         cache->policy.entry_budget : cache->entry_capacity;
}

static size_t fgfx_resource_cache_byte_budget(
                                      const fgfx_resource_cache_t *cache,
                                      fgfx_cache_class_t cache_class)
{
  if (!fgfx_resource_cache_policy_applies(cache, cache_class) ||
      cache->policy.byte_budget == 0)
    {
      return cache == NULL ? 0 : cache->pixel_capacity;
    }

  return cache->policy.byte_budget < cache->pixel_capacity ?
         cache->policy.byte_budget : cache->pixel_capacity;
}

static void fgfx_resource_cache_class_usage(
                                      const fgfx_resource_cache_t *cache,
                                      fgfx_cache_class_t cache_class,
                                      size_t *count,
                                      size_t *bytes,
                                      size_t *pinned)
{
  size_t i;

  if (count != NULL)
    {
      *count = 0;
    }

  if (bytes != NULL)
    {
      *bytes = 0;
    }

  if (pinned != NULL)
    {
      *pinned = 0;
    }

  if (cache == NULL || cache->entries == NULL)
    {
      return;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      const fgfx_resource_cache_entry_t *entry = &cache->entries[i];
      if (!entry->valid || entry->cache_class != cache_class)
        {
          continue;
        }

      if (count != NULL)
        {
          (*count)++;
        }

      if (bytes != NULL)
        {
          *bytes += entry->byte_size;
        }

      if (pinned != NULL &&
          entry->cache_priority == FGFX_CACHE_PRIORITY_PINNED)
        {
          (*pinned)++;
        }
    }
}

static fgfx_resource_cache_entry_t *
fgfx_resource_cache_select_entry(fgfx_resource_cache_t *cache,
                                 fgfx_cache_class_t cache_class,
                                 size_t byte_size,
                                 bool *evicted,
                                 fgfx_cache_decision_t *decision)
{
  fgfx_resource_cache_entry_t *best = NULL;
  uint32_t best_frame = 0;
  size_t entry_budget;
  size_t byte_budget;
  size_t class_count;
  size_t class_bytes;
  size_t pinned_count;
  size_t i;

  if (evicted != NULL)
    {
      *evicted = false;
    }

  if (decision != NULL)
    {
      *decision = FGFX_CACHE_DECISION_REJECT;
    }

  if (cache == NULL || cache->entries == NULL || cache->pixels == NULL ||
      cache->entry_capacity == 0 || byte_size == 0 ||
      byte_size > cache->pixel_capacity)
    {
      return NULL;
    }

  if (fgfx_resource_cache_policy_applies(cache, cache_class) &&
      !cache->policy.allow_store)
    {
      if (decision != NULL)
        {
          *decision = FGFX_CACHE_DECISION_BYPASS;
        }

      return NULL;
    }

  entry_budget = fgfx_resource_cache_entry_budget(cache, cache_class);
  byte_budget = fgfx_resource_cache_byte_budget(cache, cache_class);
  if (entry_budget == 0 || byte_size > byte_budget)
    {
      return NULL;
    }

  fgfx_resource_cache_class_usage(cache, cache_class, &class_count,
                                  &class_bytes, &pinned_count);
  if (class_count < entry_budget && class_bytes + byte_size <= byte_budget)
    {
      for (i = 0; i < cache->entry_count; i++)
        {
          fgfx_resource_cache_entry_t *entry = &cache->entries[i];
          if (!entry->valid && entry->byte_size >= byte_size)
            {
              if (decision != NULL)
                {
                  *decision = FGFX_CACHE_DECISION_STORE;
                }

              return entry;
            }
        }

      if (cache->entry_count < cache->entry_capacity &&
          cache->pixels_used + byte_size <= cache->pixel_capacity)
        {
          fgfx_resource_cache_entry_t *entry =
            &cache->entries[cache->entry_count++];
          entry->pixel_offset = cache->pixels_used;
          entry->byte_size = byte_size;
          cache->pixels_used += byte_size;
          if (decision != NULL)
            {
              *decision = FGFX_CACHE_DECISION_STORE;
            }

          return entry;
        }
    }

  if (fgfx_resource_cache_policy_applies(cache, cache_class) &&
      !cache->policy.allow_evict)
    {
      if (decision != NULL)
        {
          *decision = pinned_count > 0 ? FGFX_CACHE_DECISION_BYPASS :
                                        FGFX_CACHE_DECISION_REJECT;
        }

      return NULL;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_resource_cache_entry_t *entry = &cache->entries[i];
      size_t next_bytes;

      if (!entry->valid || entry->cache_class != cache_class ||
          entry->cache_priority == FGFX_CACHE_PRIORITY_PINNED ||
          entry->byte_size < byte_size)
        {
          continue;
        }

      next_bytes = class_bytes - entry->byte_size + byte_size;
      if (class_count > entry_budget || next_bytes > byte_budget)
        {
          continue;
        }

      if (best == NULL || entry->last_used_frame < best_frame)
        {
          best = entry;
          best_frame = entry->last_used_frame;
        }
    }

  if (best != NULL)
    {
      if (evicted != NULL)
        {
          *evicted = true;
        }

      if (decision != NULL)
        {
          *decision = FGFX_CACHE_DECISION_EVICT_AND_STORE;
        }
    }
  else if (decision != NULL)
    {
      *decision = pinned_count > 0 ? FGFX_CACHE_DECISION_BYPASS :
                                    FGFX_CACHE_DECISION_REJECT;
    }

  return best;
}

bool fgfx_resource_cache_lookup_surface(fgfx_resource_cache_t *cache,
                                        uint64_t resource_id,
                                        uint64_t generation,
                                        fgfx_cache_class_t cache_class,
                                        fgfx_surface_t *surface)
{
  size_t i;

  if (cache == NULL || cache->entries == NULL || surface == NULL ||
      resource_id == 0u)
    {
      return false;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_resource_cache_entry_t *entry = &cache->entries[i];
      if (!entry->valid || entry->resource_id != resource_id ||
          entry->generation != generation ||
          entry->cache_class != cache_class)
        {
          continue;
        }

      memset(surface, 0, sizeof(*surface));
      surface->width = entry->width;
      surface->height = entry->height;
      surface->stride = entry->stride;
      surface->format = entry->format;
      surface->pixels = cache->pixels + entry->pixel_offset;
      surface->resource_id = entry->resource_id;
      surface->generation = entry->generation;
      entry->last_used_frame = ++cache->frame_counter;
      return true;
    }

  return false;
}

bool fgfx_resource_cache_lookup_converted(fgfx_resource_cache_t *cache,
                                          uint64_t source_resource_id,
                                          uint64_t source_generation,
                                          fgfx_format_t dst_format,
                                          fgfx_surface_t *surface)
{
  size_t i;

  if (cache == NULL || cache->entries == NULL || surface == NULL ||
      source_resource_id == 0u ||
      fgfx_resource_bytes_per_pixel(dst_format) == 0)
    {
      return false;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_resource_cache_entry_t *entry = &cache->entries[i];
      if (!entry->valid ||
          entry->resource_id != source_resource_id ||
          entry->generation != source_generation ||
          entry->cache_class != FGFX_CACHE_CLASS_CONVERTED_IMAGE ||
          entry->format != dst_format)
        {
          continue;
        }

      memset(surface, 0, sizeof(*surface));
      surface->width = entry->width;
      surface->height = entry->height;
      surface->stride = entry->stride;
      surface->format = entry->format;
      surface->pixels = cache->pixels + entry->pixel_offset;
      surface->resource_id = entry->resource_id;
      surface->generation = entry->generation;
      entry->last_used_frame = ++cache->frame_counter;
      return true;
    }

  return false;
}

bool fgfx_resource_cache_lookup_decoded(fgfx_resource_cache_t *cache,
                                        uint64_t resource_id,
                                        uint64_t generation,
                                        fgfx_format_t dst_format,
                                        fgfx_surface_t *surface)
{
  if (fgfx_resource_bytes_per_pixel(dst_format) == 0)
    {
      return false;
    }

  if (!fgfx_resource_cache_lookup_surface(cache, resource_id, generation,
                                          FGFX_CACHE_CLASS_DECODED_IMAGE,
                                          surface))
    {
      return false;
    }

  return surface->format == dst_format;
}

fgfx_status_t fgfx_resource_cache_store_surface(
                                      fgfx_resource_cache_t *cache,
                                      const fgfx_surface_t *surface,
                                      fgfx_cache_class_t cache_class,
                                      fgfx_cache_priority_t priority,
                                      fgfx_cache_decision_t *decision)
{
  fgfx_resource_cache_entry_t *entry;
  fgfx_cache_decision_t local_decision;
  size_t bpp;
  size_t row_bytes;
  size_t byte_size;
  uint32_t tight_stride;
  bool evicted = false;
  uint32_t y;

  if (decision != NULL)
    {
      *decision = FGFX_CACHE_DECISION_REJECT;
    }

  if (!fgfx_surface_has_valid_pixels(surface) ||
      !fgfx_surface_has_resource_identity(surface))
    {
      return FGFX_ERR_INVALID;
    }

  bpp = fgfx_resource_bytes_per_pixel(surface->format);
  row_bytes = surface->width * bpp;
  tight_stride = (uint32_t)row_bytes;
  byte_size = row_bytes * surface->height;
  entry = fgfx_resource_cache_select_entry(cache, cache_class, byte_size,
                                           &evicted, &local_decision);
  if (entry == NULL)
    {
      if (decision != NULL)
        {
          *decision = local_decision;
        }

      return local_decision == FGFX_CACHE_DECISION_BYPASS ? FGFX_OK :
             FGFX_ERR_NOMEM;
    }

  for (y = 0; y < surface->height; y++)
    {
      memcpy(cache->pixels + entry->pixel_offset + y * row_bytes,
             surface->pixels + y * surface->stride, row_bytes);
    }

  entry->valid = true;
  entry->resource_id = surface->resource_id;
  entry->generation = surface->generation;
  entry->cache_class = cache_class;
  entry->cache_priority = priority;
  entry->format = surface->format;
  entry->width = surface->width;
  entry->height = surface->height;
  entry->stride = tight_stride;
  entry->byte_size = byte_size;
  entry->last_used_frame = ++cache->frame_counter;

  if (decision != NULL)
    {
      *decision = evicted ? FGFX_CACHE_DECISION_EVICT_AND_STORE :
                            local_decision;
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_resource_cache_store_converted(
                                      fgfx_resource_cache_t *cache,
                                      const fgfx_surface_t *source,
                                      const fgfx_surface_t *converted,
                                      fgfx_cache_priority_t priority,
                                      fgfx_cache_decision_t *decision)
{
  fgfx_surface_t tagged;

  if (!fgfx_surface_has_valid_pixels(source) ||
      !fgfx_surface_has_valid_pixels(converted) ||
      !fgfx_surface_has_resource_identity(source) ||
      source->width != converted->width ||
      source->height != converted->height)
    {
      if (decision != NULL)
        {
          *decision = FGFX_CACHE_DECISION_REJECT;
        }

      return FGFX_ERR_INVALID;
    }

  tagged = *converted;
  fgfx_surface_set_resource(&tagged, source->resource_id,
                            source->generation);
  return fgfx_resource_cache_store_surface(cache, &tagged,
                                           FGFX_CACHE_CLASS_CONVERTED_IMAGE,
                                           priority, decision);
}

fgfx_status_t fgfx_resource_cache_store_decoded(
                                      fgfx_resource_cache_t *cache,
                                      const fgfx_image_decode_desc_t *desc,
                                      const fgfx_surface_t *decoded,
                                      fgfx_cache_decision_t *decision)
{
  fgfx_surface_t tagged;

  if (decision != NULL)
    {
      *decision = FGFX_CACHE_DECISION_REJECT;
    }

  if (desc == NULL || desc->resource_id == 0 ||
      fgfx_resource_bytes_per_pixel(desc->format) == 0 ||
      !fgfx_surface_has_valid_pixels(decoded) ||
      decoded->width != desc->width ||
      decoded->height != desc->height ||
      decoded->format != desc->format)
    {
      return FGFX_ERR_INVALID;
    }

  tagged = *decoded;
  fgfx_surface_set_resource(&tagged, desc->resource_id, desc->generation);
  return fgfx_resource_cache_store_surface(cache, &tagged,
                                           FGFX_CACHE_CLASS_DECODED_IMAGE,
                                           desc->priority, decision);
}

fgfx_status_t fgfx_convert_surface(const fgfx_surface_t *source,
                                   fgfx_surface_t *converted)
{
  uint32_t x;
  uint32_t y;

  if (!fgfx_surface_has_valid_pixels(source) ||
      !fgfx_surface_has_valid_pixels(converted) ||
      source->width != converted->width ||
      source->height != converted->height)
    {
      return FGFX_ERR_INVALID;
    }

  for (y = 0; y < source->height; y++)
    {
      for (x = 0; x < source->width; x++)
        {
          fgfx_resource_write_pixel(converted, x, y,
                                    fgfx_resource_read_pixel(source, x, y));
        }
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_image_decode_cached(fgfx_resource_cache_t *cache,
                                       const fgfx_image_decode_desc_t *desc,
                                       fgfx_surface_t *surface,
                                       fgfx_cache_decision_t *decision)
{
  fgfx_surface_t cached;
  fgfx_cache_decision_t local_decision = FGFX_CACHE_DECISION_REJECT;
  fgfx_status_t ret;

  if (decision != NULL)
    {
      *decision = FGFX_CACHE_DECISION_REJECT;
    }

  if (desc == NULL || desc->decode == NULL || surface == NULL ||
      desc->width == 0 || desc->height == 0 ||
      fgfx_resource_bytes_per_pixel(desc->format) == 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (cache != NULL && desc->resource_id != 0 &&
      fgfx_resource_cache_lookup_decoded(cache, desc->resource_id,
                                         desc->generation, desc->format,
                                         &cached))
    {
      *surface = cached;
      if (decision != NULL)
        {
          *decision = FGFX_CACHE_DECISION_BYPASS;
        }

      return FGFX_OK;
    }

  if (!fgfx_surface_has_valid_pixels(surface) ||
      surface->width != desc->width ||
      surface->height != desc->height ||
      surface->format != desc->format)
    {
      return FGFX_ERR_INVALID;
    }

  ret = desc->decode(desc, surface, desc->userdata);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  if (!fgfx_surface_has_valid_pixels(surface) ||
      surface->width != desc->width ||
      surface->height != desc->height ||
      surface->format != desc->format)
    {
      return FGFX_ERR_INVALID;
    }

  if (cache != NULL && desc->resource_id != 0)
    {
      ret = fgfx_resource_cache_store_decoded(cache, desc, surface,
                                             &local_decision);
      if (decision != NULL)
        {
          *decision = local_decision;
        }

      if (ret == FGFX_OK || ret == FGFX_ERR_NOMEM)
        {
          return FGFX_OK;
        }

      return FGFX_OK;
    }

  if (decision != NULL)
    {
      *decision = FGFX_CACHE_DECISION_BYPASS;
    }

  return FGFX_OK;
}

void fgfx_glyph_atlas_init(fgfx_glyph_atlas_t *atlas,
                           void *pixels,
                           uint32_t width,
                           uint32_t height,
                           uint32_t stride,
                           fgfx_glyph_atlas_entry_t *entries,
                           size_t entry_capacity)
{
  if (atlas == NULL)
    {
      return;
    }

  memset(atlas, 0, sizeof(*atlas));
  atlas->surface.width = width;
  atlas->surface.height = height;
  atlas->surface.stride = stride;
  atlas->surface.format = FGFX_FORMAT_A8;
  atlas->surface.pixels = (uint8_t *)pixels;
  atlas->entries = entries;
  atlas->capacity = entry_capacity;
  if (entries != NULL && entry_capacity > 0)
    {
      memset(entries, 0, entry_capacity * sizeof(entries[0]));
    }
}

void fgfx_glyph_atlas_attach_resource(fgfx_glyph_atlas_t *atlas,
                                      fgfx_resource_entry_t *entry)
{
  if (atlas != NULL)
    {
      fgfx_surface_attach_resource(&atlas->surface, entry);
    }
}

bool fgfx_glyph_atlas_query(const fgfx_glyph_atlas_t *atlas,
                            uint32_t glyph_id,
                            fgfx_rect_t *rect)
{
  size_t i;

  if (atlas == NULL || atlas->entries == NULL)
    {
      return false;
    }

  for (i = 0; i < atlas->count; i++)
    {
      const fgfx_glyph_atlas_entry_t *entry = &atlas->entries[i];
      if (entry->valid && entry->glyph_id == glyph_id)
        {
          if (rect != NULL)
            {
              *rect = entry->rect;
            }

          return true;
        }
    }

  return false;
}

fgfx_status_t fgfx_glyph_atlas_allocate(fgfx_glyph_atlas_t *atlas,
                                        uint32_t glyph_id,
                                        uint32_t width,
                                        uint32_t height,
                                        fgfx_rect_t *rect)
{
  fgfx_glyph_atlas_entry_t *entry;

  if (atlas == NULL || atlas->entries == NULL || width == 0 ||
      height == 0 || atlas->surface.pixels == NULL ||
      atlas->surface.stride < atlas->surface.width ||
      width > atlas->surface.width || height > atlas->surface.height)
    {
      return FGFX_ERR_INVALID;
    }

  if (fgfx_glyph_atlas_query(atlas, glyph_id, rect))
    {
      return FGFX_OK;
    }

  if (atlas->count >= atlas->capacity)
    {
      return FGFX_ERR_NOMEM;
    }

  if (atlas->cursor_x + width > atlas->surface.width)
    {
      atlas->cursor_x = 0;
      atlas->cursor_y += atlas->row_height;
      atlas->row_height = 0;
    }

  if (atlas->cursor_y + height > atlas->surface.height)
    {
      return FGFX_ERR_NOMEM;
    }

  entry = &atlas->entries[atlas->count++];
  memset(entry, 0, sizeof(*entry));
  entry->valid = true;
  entry->glyph_id = glyph_id;
  entry->rect.x = (int32_t)atlas->cursor_x;
  entry->rect.y = (int32_t)atlas->cursor_y;
  entry->rect.w = (int32_t)width;
  entry->rect.h = (int32_t)height;
  entry->pixel_offset = atlas->cursor_y * atlas->surface.stride +
                        atlas->cursor_x;

  atlas->cursor_x += width;
  if (height > atlas->row_height)
    {
      atlas->row_height = height;
    }

  if (rect != NULL)
    {
      *rect = entry->rect;
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_glyph_atlas_upload(fgfx_glyph_atlas_t *atlas,
                                      uint32_t glyph_id,
                                      uint32_t width,
                                      uint32_t height,
                                      const void *pixels,
                                      uint32_t stride,
                                      fgfx_rect_t *rect)
{
  fgfx_rect_t glyph_rect;
  const uint8_t *src = (const uint8_t *)pixels;
  uint32_t y;
  fgfx_status_t ret;

  if (atlas == NULL || pixels == NULL || stride < width)
    {
      return FGFX_ERR_INVALID;
    }

  ret = fgfx_glyph_atlas_allocate(atlas, glyph_id, width, height,
                                  &glyph_rect);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  for (y = 0; y < height; y++)
    {
      memcpy(atlas->surface.pixels +
             (glyph_rect.y + (int32_t)y) * atlas->surface.stride +
             glyph_rect.x,
             src + y * stride, width);
    }

  fgfx_surface_bump_generation(&atlas->surface);
  if (rect != NULL)
    {
      *rect = glyph_rect;
    }

  return FGFX_OK;
}

bool fgfx_glyph_atlas_mask_view(const fgfx_glyph_atlas_t *atlas,
                                uint32_t glyph_id,
                                fgfx_surface_t *mask,
                                fgfx_rect_t *mask_rect)
{
  fgfx_rect_t rect;

  if (atlas == NULL || mask == NULL ||
      !fgfx_glyph_atlas_query(atlas, glyph_id, &rect))
    {
      return false;
    }

  memset(mask, 0, sizeof(*mask));
  mask->width = (uint32_t)rect.w;
  mask->height = (uint32_t)rect.h;
  mask->stride = atlas->surface.stride;
  mask->format = FGFX_FORMAT_A8;
  mask->pixels = atlas->surface.pixels +
                 rect.y * atlas->surface.stride + rect.x;
  mask->resource_id = atlas->surface.resource_id;
  mask->generation = atlas->surface.generation;
  mask->resource_entry = atlas->surface.resource_entry;
  if (mask_rect != NULL)
    {
      mask_rect->x = 0;
      mask_rect->y = 0;
      mask_rect->w = rect.w;
      mask_rect->h = rect.h;
    }

  return true;
}

fgfx_status_t fgfx_dl_glyph_run_mask_blend(
                                fgfx_display_list_t *list,
                                const fgfx_glyph_atlas_t *atlas,
                                const fgfx_glyph_instance_t *glyphs,
                                size_t glyph_count,
                                fgfx_color_t color,
                                fgfx_blend_t blend,
                                fgfx_glyph_run_expand_t *expand)
{
  size_t i;

  if (expand != NULL)
    {
      expand->count = 0;
    }

  if (list == NULL || atlas == NULL ||
      (glyph_count > 0 && glyphs == NULL) ||
      (glyph_count > 0 &&
       (expand == NULL || expand->mask_views == NULL ||
        expand->mask_rects == NULL || expand->capacity < glyph_count)))
    {
      return FGFX_ERR_INVALID;
    }

  for (i = 0; i < glyph_count; i++)
    {
      if (!fgfx_glyph_atlas_mask_view(atlas, glyphs[i].glyph_id,
                                      &expand->mask_views[i],
                                      &expand->mask_rects[i]))
        {
          return FGFX_ERR_INVALID;
        }
    }

  for (i = 0; i < glyph_count; i++)
    {
      fgfx_rect_t dst =
        {
          glyphs[i].x,
          glyphs[i].y,
          expand->mask_rects[i].w,
          expand->mask_rects[i].h
        };
      fgfx_status_t ret =
        fgfx_dl_mask_blend(list, &expand->mask_views[i],
                           expand->mask_rects[i], dst, color, blend);
      if (ret != FGFX_OK)
        {
          return ret;
        }

      expand->count = i + 1;
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_text_layout_glyphs(fgfx_text_layout_t *layout)
{
  size_t i;
  int32_t pen_x;

  if (layout == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  layout->count = 0;
  if (layout->glyph_count == 0)
    {
      return FGFX_OK;
    }

  if (layout->glyphs == NULL || layout->instances == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (layout->capacity < layout->glyph_count)
    {
      return FGFX_ERR_NOMEM;
    }

  pen_x = layout->baseline_x;
  for (i = 0; i < layout->glyph_count; i++)
    {
      layout->instances[i].glyph_id = layout->glyphs[i].glyph_id;
      layout->instances[i].x = pen_x + layout->glyphs[i].offset_x;
      layout->instances[i].y = layout->baseline_y + layout->glyphs[i].offset_y;
      pen_x += layout->glyphs[i].advance_x;
      layout->count = i + 1;
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_dl_text_mask_blend(fgfx_display_list_t *list,
                                      const fgfx_glyph_atlas_t *atlas,
                                      fgfx_text_layout_t *layout,
                                      fgfx_color_t color,
                                      fgfx_blend_t blend,
                                      fgfx_glyph_run_expand_t *expand)
{
  fgfx_status_t ret;

  if (layout == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  ret = fgfx_text_layout_glyphs(layout);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  return fgfx_dl_glyph_run_mask_blend(list, atlas, layout->instances,
                                      layout->count, color, blend, expand);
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
