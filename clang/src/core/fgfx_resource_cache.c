/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_resource_internal.h"

#include <string.h>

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
  /*
   * Cache entries are stored tightly packed regardless of the source stride.
   * The source surface may be padded; the cache copy normalizes it so future
   * lookups can expose a predictable stride and byte size.
   *
   * cache entry 始终按紧凑布局保存，不沿用源 surface 的 padding。源 surface
   * 可以有额外 stride；拷贝进 cache 时会归一化，保证后续 lookup 的 stride
   * 和 byte size 可预测。
   */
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
