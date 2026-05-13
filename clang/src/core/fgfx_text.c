/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_resource_internal.h"

#include <string.h>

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

