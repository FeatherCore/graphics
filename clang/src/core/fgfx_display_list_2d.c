/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_internal.h"

static fgfx_status_t fgfx_validate_stroke_style(
                                       const fgfx_stroke_style_t *style)
{
  size_t i;

  if (style == NULL || style->thickness <= 0 ||
      style->dash_count > FGFX_STROKE_DASH_MAX ||
      (style->dash_count != 0 && (style->dash_count & 1u) != 0))
    {
      return FGFX_ERR_INVALID;
    }

  if (style->cap < FGFX_STROKE_CAP_BUTT ||
      style->cap > FGFX_STROKE_CAP_ROUND ||
      style->join < FGFX_STROKE_JOIN_MITER ||
      style->join > FGFX_STROKE_JOIN_ROUND)
    {
      return FGFX_ERR_INVALID;
    }

  for (i = 0; i < style->dash_count; i++)
    {
      if (style->dash[i] <= 0)
        {
          return FGFX_ERR_INVALID;
        }
    }

  return FGFX_OK;
}

static fgfx_corner_radii_t fgfx_normalize_corner_radii(fgfx_rect_t rect,
                                                       fgfx_corner_radii_t r)
{
  int32_t max_radius;

  rect = fgfx_rect_normalize(rect);
  max_radius = rect.w < rect.h ? rect.w / 2 : rect.h / 2;
  if (r.top_left < 0)
    {
      r.top_left = 0;
    }
  if (r.top_right < 0)
    {
      r.top_right = 0;
    }
  if (r.bottom_right < 0)
    {
      r.bottom_right = 0;
    }
  if (r.bottom_left < 0)
    {
      r.bottom_left = 0;
    }

  if (r.top_left > max_radius)
    {
      r.top_left = max_radius;
    }
  if (r.top_right > max_radius)
    {
      r.top_right = max_radius;
    }
  if (r.bottom_right > max_radius)
    {
      r.bottom_right = max_radius;
    }
  if (r.bottom_left > max_radius)
    {
      r.bottom_left = max_radius;
    }

  return r;
}

fgfx_status_t fgfx_dl_clear(fgfx_display_list_t *list, fgfx_color_t color)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_CLEAR);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.clear.color = color;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_fill_rect(fgfx_display_list_t *list, fgfx_rect_t rect,
                                fgfx_color_t color, fgfx_blend_t blend)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_FILL_RECT);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.fill_rect.rect = rect;
  cmd->u.fill_rect.color = color;
  cmd->u.fill_rect.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_stroke_rect(fgfx_display_list_t *list, fgfx_rect_t rect,
                                  int32_t thickness, fgfx_color_t color,
                                  fgfx_blend_t blend)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_STROKE_RECT);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.stroke_rect.rect = rect;
  cmd->u.stroke_rect.thickness = thickness;
  cmd->u.stroke_rect.color = color;
  cmd->u.stroke_rect.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_stroke_rect_styled(fgfx_display_list_t *list,
                                         fgfx_rect_t rect,
                                         const fgfx_stroke_style_t *style,
                                         fgfx_color_t color,
                                         fgfx_blend_t blend)
{
  fgfx_command_t *cmd;
  fgfx_status_t status = fgfx_validate_stroke_style(style);

  if (status != FGFX_OK)
    {
      return status;
    }

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return FGFX_OK;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_STROKE_RECT_STYLED);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.stroke_rect_styled.rect = rect;
  cmd->u.stroke_rect_styled.style = *style;
  cmd->u.stroke_rect_styled.color = color;
  cmd->u.stroke_rect_styled.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_fill_rounded_rect(fgfx_display_list_t *list,
                                        fgfx_rect_t rect, int32_t radius,
                                        fgfx_color_t color,
                                        fgfx_blend_t blend)
{
  fgfx_command_t *cmd;

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return FGFX_OK;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_FILL_ROUNDED_RECT);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.fill_rounded_rect.rect = rect;
  cmd->u.fill_rounded_rect.radius = radius < 0 ? 0 : radius;
  cmd->u.fill_rounded_rect.color = color;
  cmd->u.fill_rounded_rect.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_fill_rounded_rect_radii(
                                        fgfx_display_list_t *list,
                                        fgfx_rect_t rect,
                                        fgfx_corner_radii_t radii,
                                        fgfx_color_t color,
                                        fgfx_blend_t blend)
{
  fgfx_command_t *cmd;

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return FGFX_OK;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_FILL_ROUNDED_RECT_RADII);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.fill_rounded_rect_radii.rect = rect;
  cmd->u.fill_rounded_rect_radii.radii =
    fgfx_normalize_corner_radii(rect, radii);
  cmd->u.fill_rounded_rect_radii.color = color;
  cmd->u.fill_rounded_rect_radii.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_stroke_rounded_rect(fgfx_display_list_t *list,
                                          fgfx_rect_t rect, int32_t radius,
                                          int32_t thickness,
                                          fgfx_color_t color,
                                          fgfx_blend_t blend)
{
  fgfx_command_t *cmd;

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return FGFX_OK;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_STROKE_ROUNDED_RECT);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.stroke_rounded_rect.rect = rect;
  cmd->u.stroke_rounded_rect.radius = radius < 0 ? 0 : radius;
  cmd->u.stroke_rounded_rect.thickness = thickness;
  cmd->u.stroke_rounded_rect.color = color;
  cmd->u.stroke_rounded_rect.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_stroke_rounded_rect_radii(
                                          fgfx_display_list_t *list,
                                          fgfx_rect_t rect,
                                          fgfx_corner_radii_t radii,
                                          const fgfx_stroke_style_t *style,
                                          fgfx_color_t color,
                                          fgfx_blend_t blend)
{
  fgfx_command_t *cmd;
  fgfx_status_t status = fgfx_validate_stroke_style(style);

  if (status != FGFX_OK)
    {
      return status;
    }

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return FGFX_OK;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_STROKE_ROUNDED_RECT_RADII);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.stroke_rounded_rect_radii.rect = rect;
  cmd->u.stroke_rounded_rect_radii.radii =
    fgfx_normalize_corner_radii(rect, radii);
  cmd->u.stroke_rounded_rect_radii.style = *style;
  cmd->u.stroke_rounded_rect_radii.color = color;
  cmd->u.stroke_rounded_rect_radii.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_fill_ellipse(fgfx_display_list_t *list,
                                   fgfx_rect_t rect, fgfx_color_t color,
                                   fgfx_blend_t blend)
{
  fgfx_command_t *cmd;

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return FGFX_OK;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_FILL_ELLIPSE);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.fill_ellipse.rect = rect;
  cmd->u.fill_ellipse.color = color;
  cmd->u.fill_ellipse.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_stroke_ellipse(fgfx_display_list_t *list,
                                     fgfx_rect_t rect, int32_t thickness,
                                     fgfx_color_t color,
                                     fgfx_blend_t blend)
{
  fgfx_command_t *cmd;

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return FGFX_OK;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_STROKE_ELLIPSE);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.stroke_ellipse.rect = rect;
  cmd->u.stroke_ellipse.thickness = thickness;
  cmd->u.stroke_ellipse.color = color;
  cmd->u.stroke_ellipse.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_stroke_ellipse_styled(
                                     fgfx_display_list_t *list,
                                     fgfx_rect_t rect,
                                     const fgfx_stroke_style_t *style,
                                     fgfx_color_t color,
                                     fgfx_blend_t blend)
{
  fgfx_command_t *cmd;
  fgfx_status_t status = fgfx_validate_stroke_style(style);

  if (status != FGFX_OK)
    {
      return status;
    }

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return FGFX_OK;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_STROKE_ELLIPSE_STYLED);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.stroke_ellipse_styled.rect = rect;
  cmd->u.stroke_ellipse_styled.style = *style;
  cmd->u.stroke_ellipse_styled.color = color;
  cmd->u.stroke_ellipse_styled.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_line(fgfx_display_list_t *list, int32_t x0, int32_t y0,
                           int32_t x1, int32_t y1, fgfx_color_t color,
                           fgfx_blend_t blend)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_LINE);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.line.x0 = x0;
  cmd->u.line.y0 = y0;
  cmd->u.line.x1 = x1;
  cmd->u.line.y1 = y1;
  cmd->u.line.color = color;
  cmd->u.line.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_line_styled(fgfx_display_list_t *list,
                                  int32_t x0, int32_t y0,
                                  int32_t x1, int32_t y1,
                                  const fgfx_stroke_style_t *style,
                                  fgfx_color_t color,
                                  fgfx_blend_t blend)
{
  fgfx_command_t *cmd;
  fgfx_status_t status = fgfx_validate_stroke_style(style);

  if (status != FGFX_OK)
    {
      return status;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_LINE_STYLED);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.line_styled.x0 = x0;
  cmd->u.line_styled.y0 = y0;
  cmd->u.line_styled.x1 = x1;
  cmd->u.line_styled.y1 = y1;
  cmd->u.line_styled.style = *style;
  cmd->u.line_styled.color = color;
  cmd->u.line_styled.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_gradient_rect(fgfx_display_list_t *list,
                                    fgfx_rect_t rect, fgfx_color_t c0,
                                    fgfx_color_t c1, bool vertical,
                                    fgfx_blend_t blend)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_GRADIENT_RECT);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.gradient_rect.rect = rect;
  cmd->u.gradient_rect.c0 = c0;
  cmd->u.gradient_rect.c1 = c1;
  cmd->u.gradient_rect.vertical = vertical;
  cmd->u.gradient_rect.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_blit(fgfx_display_list_t *list,
                           const fgfx_surface_t *src, fgfx_rect_t src_rect,
                           fgfx_rect_t dst_rect, fgfx_filter_t filter,
                           fgfx_blend_t blend,
                           fgfx_alpha_mode_t alpha_mode)
{
  fgfx_command_t *cmd;

  if (src == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_BLIT);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.blit.src = src;
  cmd->u.blit.src_rect = src_rect;
  cmd->u.blit.dst_rect = dst_rect;
  cmd->u.blit.filter = filter;
  cmd->u.blit.blend = blend;
  cmd->u.blit.alpha_mode = alpha_mode;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_blit_affine(fgfx_display_list_t *list,
                                  const fgfx_surface_t *src,
                                  fgfx_rect_t src_rect,
                                  fgfx_rect_t dst_bounds,
                                  fgfx_transform2d_t dst_to_src,
                                  fgfx_filter_t filter,
                                  fgfx_blend_t blend,
                                  fgfx_alpha_mode_t alpha_mode)
{
  fgfx_command_t *cmd;

  if (src == NULL || src->pixels == NULL || src->stride == 0 ||
      src->width == 0 || src->height == 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (src_rect.w <= 0 || src_rect.h <= 0 ||
      dst_bounds.w <= 0 || dst_bounds.h <= 0)
    {
      return FGFX_OK;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_BLIT_AFFINE);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.blit_affine.src = src;
  cmd->u.blit_affine.src_rect = src_rect;
  cmd->u.blit_affine.dst_bounds = dst_bounds;
  cmd->u.blit_affine.dst_to_src = dst_to_src;
  cmd->u.blit_affine.filter = filter;
  cmd->u.blit_affine.blend = blend;
  cmd->u.blit_affine.alpha_mode = alpha_mode;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_mask_blend(fgfx_display_list_t *list,
                                 const fgfx_surface_t *mask,
                                 fgfx_rect_t mask_rect, fgfx_rect_t dst_rect,
                                 fgfx_color_t color, fgfx_blend_t blend)
{
  fgfx_command_t *cmd;

  if (mask == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_MASK_BLEND);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.mask_blend.mask = mask;
  cmd->u.mask_blend.mask_rect = mask_rect;
  cmd->u.mask_blend.dst_rect = dst_rect;
  cmd->u.mask_blend.color = color;
  cmd->u.mask_blend.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_fill_path(fgfx_display_list_t *list,
                                const fgfx_point_t *points,
                                size_t point_count, fgfx_color_t color,
                                fgfx_blend_t blend)
{
  fgfx_command_t *cmd;

  if (points == NULL || point_count < 3)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_FILL_PATH);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.fill_path.points = points;
  cmd->u.fill_path.point_count = point_count;
  cmd->u.fill_path.color = color;
  cmd->u.fill_path.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_stroke_path(fgfx_display_list_t *list,
                                  const fgfx_point_t *points,
                                  size_t point_count, bool closed,
                                  fgfx_color_t color, fgfx_blend_t blend)
{
  fgfx_command_t *cmd;

  if (points == NULL || point_count < 2)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_STROKE_PATH);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.stroke_path.points = points;
  cmd->u.stroke_path.point_count = point_count;
  cmd->u.stroke_path.closed = closed;
  cmd->u.stroke_path.color = color;
  cmd->u.stroke_path.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_stroke_path_styled(fgfx_display_list_t *list,
                                         const fgfx_point_t *points,
                                         size_t point_count, bool closed,
                                         const fgfx_stroke_style_t *style,
                                         fgfx_color_t color,
                                         fgfx_blend_t blend)
{
  fgfx_command_t *cmd;
  fgfx_status_t status = fgfx_validate_stroke_style(style);

  if (points == NULL || point_count < 2)
    {
      return FGFX_ERR_INVALID;
    }

  if (status != FGFX_OK)
    {
      return status;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_STROKE_PATH_STYLED);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.stroke_path_styled.points = points;
  cmd->u.stroke_path_styled.point_count = point_count;
  cmd->u.stroke_path_styled.closed = closed;
  cmd->u.stroke_path_styled.style = *style;
  cmd->u.stroke_path_styled.color = color;
  cmd->u.stroke_path_styled.blend = blend;
  return FGFX_OK;
}

