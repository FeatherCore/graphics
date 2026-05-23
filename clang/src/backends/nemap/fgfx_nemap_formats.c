/*
 * FGFX source note / FGFX 源码说明:
 * FGFX-to-NEMAP format/filter/blend value mapping from reference headers.
 * 基于 reference 头文件的 FGFX 到 NEMAP 格式/过滤/blend 数值映射。
 */

#include "fgfx_nemap_internal.h"

uint32_t fgfx_nemap_pack_resxy(uint32_t width, uint32_t height)
{
  return ((height & 0xffffu) << 16) | (width & 0xffffu);
}

uint32_t fgfx_nemap_pack_fstride(uint32_t format, uint32_t mode,
                                 uint32_t stride)
{
  return ((format & FGFX_NEMAP_FORMAT_MASK) << 24) |
         ((mode & 0xffu) << 16) |
         (stride & 0xffffu);
}

fgfx_status_t fgfx_nemap_format_from_fgfx(fgfx_format_t format,
                                          uint32_t *nemap_format)
{
  if (nemap_format == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  switch (format)
    {
    case FGFX_FORMAT_RGBA8888:
      *nemap_format = FGFX_NEMAP_FORMAT_RGBA8888;
      return FGFX_OK;
    case FGFX_FORMAT_ARGB8888:
      *nemap_format = FGFX_NEMAP_FORMAT_ARGB8888;
      return FGFX_OK;
    case FGFX_FORMAT_RGB565:
      *nemap_format = FGFX_NEMAP_FORMAT_RGB565;
      return FGFX_OK;
    case FGFX_FORMAT_A8:
      *nemap_format = FGFX_NEMAP_FORMAT_A8;
      return FGFX_OK;
    default:
      return FGFX_ERR_UNSUPPORTED;
    }
}

uint32_t fgfx_nemap_filter_from_fgfx(fgfx_filter_t filter)
{
  return filter == FGFX_FILTER_BILINEAR ?
         FGFX_NEMAP_FILTER_BL : FGFX_NEMAP_FILTER_PS;
}

fgfx_status_t fgfx_nemap_blend_from_fgfx(fgfx_blend_t blend,
                                         uint32_t *nemap_blend)
{
  if (nemap_blend == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  switch (blend)
    {
    case FGFX_BLEND_REPLACE:
      *nemap_blend = FGFX_NEMAP_BL_SRC;
      return FGFX_OK;
    case FGFX_BLEND_SRC_OVER:
      *nemap_blend = FGFX_NEMAP_BL_SRC_OVER;
      return FGFX_OK;
    case FGFX_BLEND_ADD:
      *nemap_blend = FGFX_NEMAP_BL_ADD;
      return FGFX_OK;
    default:
      return FGFX_ERR_UNSUPPORTED;
    }
}

fgfx_status_t fgfx_nemap_mask_blend_from_fgfx(fgfx_blend_t blend,
                                             uint32_t *nemap_blend)
{
  if (nemap_blend == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  switch (blend)
    {
    case FGFX_BLEND_REPLACE:
      *nemap_blend = FGFX_NEMAP_BL_SRC;
      return FGFX_OK;
    case FGFX_BLEND_SRC_OVER:
      *nemap_blend = FGFX_NEMAP_BL_SIMPLE;
      return FGFX_OK;
    case FGFX_BLEND_ADD:
      *nemap_blend = FGFX_NEMAP_BL_ADD;
      return FGFX_OK;
    default:
      return FGFX_ERR_UNSUPPORTED;
    }
}
