/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_context_internal.h"

#include <string.h>

void fgfx_fallback_cache_init(fgfx_fallback_cache_t *cache,
                              fgfx_fallback_cache_entry_t *entries,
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

void fgfx_fallback_cache_clear(fgfx_fallback_cache_t *cache)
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

void fgfx_fallback_cache_invalidate_resource(fgfx_fallback_cache_t *cache,
                                             uint64_t resource_id)
{
  size_t i;

  if (cache == NULL || cache->entries == NULL || resource_id == 0u)
    {
      return;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      if (entry->valid && entry->dependent_resource_id == resource_id)
        {
          entry->valid = false;
        }
    }
}

void fgfx_fallback_cache_set_policy(fgfx_fallback_cache_t *cache,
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

bool fgfx_cacheable_surface(const fgfx_fallback_surface_t *surface)
{
  return surface != NULL &&
         surface->cache_key_stable &&
         (surface->cache_hint == FGFX_FALLBACK_CACHE_STATIC_COMMAND ||
          surface->cache_hint ==
          FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT) &&
         surface->cache_key != 0;
}

static bool fgfx_fallback_cache_policy_applies(
                                      const fgfx_fallback_cache_t *cache)
{
  return cache != NULL && cache->has_policy &&
         cache->policy.cache_class == FGFX_CACHE_CLASS_FALLBACK_SURFACE;
}

static size_t fgfx_fallback_cache_entry_budget(
                                      const fgfx_fallback_cache_t *cache)
{
  if (!fgfx_fallback_cache_policy_applies(cache) ||
      cache->policy.entry_budget == 0)
    {
      return cache == NULL ? 0 : cache->entry_capacity;
    }

  return cache->policy.entry_budget < cache->entry_capacity ?
         cache->policy.entry_budget : cache->entry_capacity;
}

static size_t fgfx_fallback_cache_byte_budget(
                                      const fgfx_fallback_cache_t *cache)
{
  if (!fgfx_fallback_cache_policy_applies(cache) ||
      cache->policy.byte_budget == 0)
    {
      return cache == NULL ? 0 : cache->pixel_capacity;
    }

  return cache->policy.byte_budget < cache->pixel_capacity ?
         cache->policy.byte_budget : cache->pixel_capacity;
}

static void fgfx_fallback_cache_class_usage(
                                      const fgfx_fallback_cache_t *cache,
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
      const fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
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

static bool fgfx_cache_entry_matches(
                           const fgfx_fallback_cache_entry_t *entry,
                           const fgfx_fallback_surface_t *surface)
{
  if (entry == NULL || surface == NULL || !entry->valid)
    {
      return false;
    }

  return entry->cache_key == surface->cache_key &&
         entry->cache_hint == surface->cache_hint &&
         entry->dependent_resource_id == surface->dependent_resource_id &&
         entry->bounds.x == surface->bounds.x &&
         entry->bounds.y == surface->bounds.y &&
         entry->bounds.w == surface->bounds.w &&
         entry->bounds.h == surface->bounds.h &&
         entry->format == surface->format &&
         entry->stride == surface->stride &&
         entry->byte_size == surface->estimated_bytes;
}

fgfx_fallback_cache_entry_t *
fgfx_fallback_cache_lookup(fgfx_fallback_cache_t *cache,
                           const fgfx_fallback_surface_t *surface)
{
  size_t i;

  if (cache == NULL || !fgfx_cacheable_surface(surface))
    {
      return NULL;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      if (fgfx_cache_entry_matches(entry, surface))
        {
          entry->last_used_frame = cache->frame_counter;
          return entry;
        }
    }

  return NULL;
}

static fgfx_fallback_cache_entry_t *
fgfx_fallback_cache_select_store_entry(fgfx_fallback_cache_t *cache,
                                       size_t byte_size,
                                       bool *evicted)
{
  fgfx_fallback_cache_entry_t *best = NULL;
  uint32_t best_frame = 0;
  size_t i;

  if (evicted != NULL)
    {
      *evicted = false;
    }

  if (cache == NULL || cache->entries == NULL || cache->pixels == NULL ||
      cache->entry_capacity == 0 || byte_size > cache->pixel_capacity)
    {
      return NULL;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      if (!entry->valid && entry->byte_size >= byte_size)
        {
          return entry;
        }
    }

  if (cache->entry_count < cache->entry_capacity &&
      cache->pixels_used + byte_size <= cache->pixel_capacity)
    {
      fgfx_fallback_cache_entry_t *entry =
        &cache->entries[cache->entry_count++];
      entry->pixel_offset = cache->pixels_used;
      entry->byte_size = byte_size;
      cache->pixels_used += byte_size;
      return entry;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      if (!entry->valid || entry->byte_size < byte_size)
        {
          continue;
        }

      if (best == NULL || entry->last_used_frame < best_frame)
        {
          best = entry;
          best_frame = entry->last_used_frame;
        }
    }

  if (best != NULL && evicted != NULL)
    {
      *evicted = best->valid;
    }

  return best;
}

static fgfx_fallback_cache_entry_t *
fgfx_fallback_cache_select_policy_store_entry(
                                      fgfx_fallback_cache_t *cache,
                                      size_t byte_size,
                                      bool *evicted,
                                      fgfx_cache_store_result_t *failure)
{
  fgfx_fallback_cache_entry_t *best = NULL;
  uint32_t best_frame = 0;
  size_t class_count;
  size_t class_bytes;
  size_t pinned_count;
  size_t entry_budget;
  size_t byte_budget;
  size_t i;

  if (evicted != NULL)
    {
      *evicted = false;
    }

  if (failure != NULL)
    {
      *failure = FGFX_CACHE_STORE_FAILED;
    }

  if (cache == NULL || cache->entries == NULL || cache->pixels == NULL ||
      cache->entry_capacity == 0 || byte_size > cache->pixel_capacity)
    {
      return NULL;
    }

  if (!cache->policy.allow_store)
    {
      if (failure != NULL)
        {
          *failure = FGFX_CACHE_STORE_POLICY_BYPASS;
        }

      return NULL;
    }

  entry_budget = fgfx_fallback_cache_entry_budget(cache);
  byte_budget = fgfx_fallback_cache_byte_budget(cache);
  if (entry_budget == 0 || byte_size > byte_budget)
    {
      if (failure != NULL)
        {
          *failure = FGFX_CACHE_STORE_POLICY_BUDGET_FAILURE;
        }

      return NULL;
    }

  fgfx_fallback_cache_class_usage(cache, FGFX_CACHE_CLASS_FALLBACK_SURFACE,
                                  &class_count, &class_bytes,
                                  &pinned_count);

  if (class_count < entry_budget && class_bytes + byte_size <= byte_budget)
    {
      for (i = 0; i < cache->entry_count; i++)
        {
          fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
          if (!entry->valid && entry->byte_size >= byte_size)
            {
              return entry;
            }
        }

      if (cache->entry_count < cache->entry_capacity &&
          cache->pixels_used + byte_size <= cache->pixel_capacity)
        {
          fgfx_fallback_cache_entry_t *entry =
            &cache->entries[cache->entry_count++];
          entry->pixel_offset = cache->pixels_used;
          entry->byte_size = byte_size;
          cache->pixels_used += byte_size;
          return entry;
        }
    }

  if (!cache->policy.allow_evict)
    {
      if (failure != NULL)
        {
          *failure = FGFX_CACHE_STORE_POLICY_REJECT;
        }

      return NULL;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      size_t next_count;
      size_t next_bytes;

      if (!entry->valid ||
          entry->cache_class != FGFX_CACHE_CLASS_FALLBACK_SURFACE ||
          entry->cache_priority == FGFX_CACHE_PRIORITY_PINNED ||
          entry->byte_size < byte_size)
        {
          continue;
        }

      next_count = class_count;
      next_bytes = class_bytes - entry->byte_size + byte_size;
      if (next_count > entry_budget || next_bytes > byte_budget)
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

      return best;
    }

  if (failure != NULL)
    {
      *failure = pinned_count > 0 ? FGFX_CACHE_STORE_POLICY_PINNED_SKIP :
                                   FGFX_CACHE_STORE_POLICY_BUDGET_FAILURE;
    }

  return NULL;
}

fgfx_cache_store_result_t fgfx_fallback_cache_store(
                                  fgfx_fallback_cache_t *cache,
                                  const fgfx_fallback_surface_t *surface,
                                  const fgfx_surface_t *temp)
{
  fgfx_fallback_cache_entry_t *entry;
  fgfx_cache_store_result_t failure = FGFX_CACHE_STORE_FAILED;
  fgfx_cache_priority_t priority = FGFX_CACHE_PRIORITY_NORMAL;
  bool evicted = false;

  if (cache == NULL || surface == NULL || temp == NULL ||
      !fgfx_cacheable_surface(surface))
    {
      return FGFX_CACHE_STORE_FAILED;
    }

  if (fgfx_fallback_cache_policy_applies(cache))
    {
      priority = cache->policy.default_priority;
      entry = fgfx_fallback_cache_select_policy_store_entry(
                                  cache, surface->estimated_bytes, &evicted,
                                  &failure);
    }
  else
    {
      entry = fgfx_fallback_cache_select_store_entry(cache,
                                                   surface->estimated_bytes,
                                                   &evicted);
    }

  if (entry == NULL)
    {
      return failure;
    }

  memcpy(cache->pixels + entry->pixel_offset, temp->pixels,
         surface->estimated_bytes);
  entry->valid = true;
  entry->cache_key = surface->cache_key;
  entry->cache_hint = surface->cache_hint;
  entry->bounds = surface->bounds;
  entry->format = surface->format;
  entry->stride = surface->stride;
  entry->byte_size = surface->estimated_bytes;
  entry->last_used_frame = cache->frame_counter;
  entry->dependent_resource_id = surface->dependent_resource_id;
  entry->cache_class = FGFX_CACHE_CLASS_FALLBACK_SURFACE;
  entry->cache_priority = priority;
  return evicted ? FGFX_CACHE_STORE_EVICTED : FGFX_CACHE_STORE_STORED;
}

