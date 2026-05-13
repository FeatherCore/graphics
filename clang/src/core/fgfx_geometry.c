/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_planner_internal.h"

#include <string.h>

static int32_t fgfx_min_i32(int32_t a, int32_t b)
{
  return a < b ? a : b;
}

static int32_t fgfx_max_i32(int32_t a, int32_t b)
{
  return a > b ? a : b;
}

fgfx_rect_t fgfx_target_bounds(const fgfx_surface_t *target)
{
  fgfx_rect_t bounds = {0, 0, 0, 0};

  if (target != NULL)
    {
      bounds.w = (int32_t)target->width;
      bounds.h = (int32_t)target->height;
    }

  return bounds;
}

fgfx_rect_t fgfx_rect_normalize(fgfx_rect_t rect)
{
  if (rect.w < 0)
    {
      rect.x += rect.w;
      rect.w = -rect.w;
    }

  if (rect.h < 0)
    {
      rect.y += rect.h;
      rect.h = -rect.h;
    }

  return rect;
}

bool fgfx_rect_is_empty(fgfx_rect_t rect)
{
  rect = fgfx_rect_normalize(rect);
  return rect.w <= 0 || rect.h <= 0;
}

bool fgfx_rect_touches_or_overlaps(fgfx_rect_t a, fgfx_rect_t b)
{
  a = fgfx_rect_normalize(a);
  b = fgfx_rect_normalize(b);

  if (fgfx_rect_is_empty(a) || fgfx_rect_is_empty(b))
    {
      return false;
    }

  return a.x <= b.x + b.w && b.x <= a.x + a.w &&
         a.y <= b.y + b.h && b.y <= a.y + a.h;
}

fgfx_rect_t fgfx_rect_intersection(fgfx_rect_t a, fgfx_rect_t b)
{
  int32_t x0;
  int32_t y0;
  int32_t x1;
  int32_t y1;
  fgfx_rect_t out;

  a = fgfx_rect_normalize(a);
  b = fgfx_rect_normalize(b);
  x0 = fgfx_max_i32(a.x, b.x);
  y0 = fgfx_max_i32(a.y, b.y);
  x1 = fgfx_min_i32(a.x + a.w, b.x + b.w);
  y1 = fgfx_min_i32(a.y + a.h, b.y + b.h);

  out.x = x0;
  out.y = y0;
  out.w = fgfx_max_i32(0, x1 - x0);
  out.h = fgfx_max_i32(0, y1 - y0);
  return out;
}

fgfx_rect_t fgfx_rect_union(fgfx_rect_t a, fgfx_rect_t b)
{
  int32_t x0;
  int32_t y0;
  int32_t x1;
  int32_t y1;
  fgfx_rect_t out;

  a = fgfx_rect_normalize(a);
  b = fgfx_rect_normalize(b);

  if (fgfx_rect_is_empty(a))
    {
      return b;
    }

  if (fgfx_rect_is_empty(b))
    {
      return a;
    }

  x0 = fgfx_min_i32(a.x, b.x);
  y0 = fgfx_min_i32(a.y, b.y);
  x1 = fgfx_max_i32(a.x + a.w, b.x + b.w);
  y1 = fgfx_max_i32(a.y + a.h, b.y + b.h);

  out.x = x0;
  out.y = y0;
  out.w = x1 - x0;
  out.h = y1 - y0;
  return out;
}

void fgfx_region_init(fgfx_region_t *region, fgfx_rect_t *storage,
                      size_t capacity)
{
  if (region == NULL)
    {
      return;
    }

  region->rects = storage;
  region->count = 0;
  region->capacity = capacity;
  region->overflow = false;
}

void fgfx_region_clear(fgfx_region_t *region)
{
  if (region != NULL)
    {
      region->count = 0;
      region->overflow = false;
    }
}

fgfx_rect_t fgfx_region_bounds(const fgfx_region_t *region)
{
  fgfx_rect_t bounds = {0, 0, 0, 0};
  size_t i;

  if (region == NULL || region->count == 0)
    {
      return bounds;
    }

  bounds = region->rects[0];
  for (i = 1; i < region->count; i++)
    {
      bounds = fgfx_rect_union(bounds, region->rects[i]);
    }

  return bounds;
}

static void fgfx_region_fallback_union(fgfx_region_t *region,
                                       fgfx_rect_t rect)
{
  fgfx_rect_t bounds;

  if (region == NULL)
    {
      return;
    }

  region->overflow = true;
  if (region->capacity == 0 || region->rects == NULL)
    {
      region->count = 0;
      return;
    }

  bounds = fgfx_region_bounds(region);
  region->rects[0] = fgfx_rect_union(bounds, rect);
  region->count = 1;
}

fgfx_status_t fgfx_region_add_rect(fgfx_region_t *region, fgfx_rect_t rect)
{
  size_t i;
  size_t j;

  if (region == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return FGFX_OK;
    }

  for (i = 0; i < region->count; i++)
    {
      if (fgfx_rect_touches_or_overlaps(region->rects[i], rect))
        {
          region->rects[i] = fgfx_rect_union(region->rects[i], rect);
          j = i + 1;
          while (j < region->count)
            {
              if (fgfx_rect_touches_or_overlaps(region->rects[i],
                                                region->rects[j]))
                {
                  region->rects[i] = fgfx_rect_union(region->rects[i],
                                                     region->rects[j]);
                  memmove(&region->rects[j], &region->rects[j + 1],
                          (region->count - j - 1) *
                          sizeof(region->rects[0]));
                  region->count--;
                }
              else
                {
                  j++;
                }
            }

          return FGFX_OK;
        }
    }

  if (region->count == region->capacity || region->rects == NULL)
    {
      fgfx_region_fallback_union(region, rect);
      return FGFX_OK;
    }

  region->rects[region->count++] = rect;
  return FGFX_OK;
}

fgfx_tile_policy_t fgfx_tile_policy_default(void)
{
  fgfx_tile_policy_t policy = {64, 64};
  return policy;
}

bool fgfx_rect_equal(fgfx_rect_t a, fgfx_rect_t b)
{
  a = fgfx_rect_normalize(a);
  b = fgfx_rect_normalize(b);
  return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static void fgfx_tile_region_append(fgfx_region_t *tiles,
                                    fgfx_rect_t tile,
                                    fgfx_rect_t fallback)
{
  size_t i;

  if (fgfx_rect_is_empty(tile))
    {
      return;
    }

  if (tiles->overflow)
    {
      return;
    }

  for (i = 0; i < tiles->count; i++)
    {
      if (fgfx_rect_equal(tiles->rects[i], tile))
        {
          return;
        }
    }

  if (tiles->count == tiles->capacity || tiles->rects == NULL)
    {
      tiles->overflow = true;
      if (tiles->capacity > 0 && tiles->rects != NULL)
        {
          tiles->rects[0] = fallback;
          tiles->count = 1;
        }
      else
        {
          tiles->count = 0;
        }

      return;
    }

  tiles->rects[tiles->count++] = tile;
}

fgfx_status_t fgfx_region_build_tiles(const fgfx_region_t *dirty,
                                      const fgfx_surface_t *target,
                                      const fgfx_tile_policy_t *policy,
                                      fgfx_region_t *tiles)
{
  fgfx_tile_policy_t actual;
  fgfx_rect_t target_bounds;
  fgfx_rect_t fallback;
  size_t i;

  if (dirty == NULL || target == NULL || tiles == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_region_clear(tiles);
  actual = policy == NULL ? fgfx_tile_policy_default() : *policy;
  if (actual.tile_width == 0)
    {
      actual.tile_width = 64;
    }

  if (actual.tile_height == 0)
    {
      actual.tile_height = 64;
    }

  target_bounds = fgfx_target_bounds(target);
  fallback = fgfx_rect_intersection(fgfx_region_bounds(dirty), target_bounds);
  for (i = 0; i < dirty->count; i++)
    {
      fgfx_rect_t rect = fgfx_rect_intersection(dirty->rects[i],
                                               target_bounds);
      int32_t x_start;
      int32_t y_start;
      int32_t x_end;
      int32_t y_end;
      int32_t y;

      if (fgfx_rect_is_empty(rect))
        {
          continue;
        }

      x_start = (rect.x / (int32_t)actual.tile_width) *
                (int32_t)actual.tile_width;
      y_start = (rect.y / (int32_t)actual.tile_height) *
                (int32_t)actual.tile_height;
      x_end = rect.x + rect.w;
      y_end = rect.y + rect.h;

      for (y = y_start; y < y_end; y += (int32_t)actual.tile_height)
        {
          int32_t x;
          for (x = x_start; x < x_end; x += (int32_t)actual.tile_width)
            {
              fgfx_rect_t tile = {x, y, (int32_t)actual.tile_width,
                                  (int32_t)actual.tile_height};
              tile = fgfx_rect_intersection(tile, rect);
              tile = fgfx_rect_intersection(tile, target_bounds);
              fgfx_tile_region_append(tiles, tile, fallback);
              if (tiles->overflow)
                {
                  return FGFX_OK;
                }
            }
        }
    }

  return FGFX_OK;
}

uint64_t fgfx_region_area(const fgfx_region_t *region)
{
  uint64_t area = 0;
  size_t i;

  if (region == NULL)
    {
      return 0;
    }

  for (i = 0; i < region->count; i++)
    {
      fgfx_rect_t rect = fgfx_rect_normalize(region->rects[i]);
      if (!fgfx_rect_is_empty(rect))
        {
          area += (uint64_t)rect.w * (uint64_t)rect.h;
        }
    }

  return area;
}

uint64_t fgfx_rect_area(fgfx_rect_t rect)
{
  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return 0;
    }

  return (uint64_t)rect.w * (uint64_t)rect.h;
}

uint32_t fgfx_surface_bytes_per_pixel(const fgfx_surface_t *target)
{
  if (target == NULL)
    {
      return 4;
    }

  if (target->format == FGFX_FORMAT_RGB565)
    {
      return 2;
    }

  if (target->format == FGFX_FORMAT_A8)
    {
      return 1;
    }

  return 4;
}

