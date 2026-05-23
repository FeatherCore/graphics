/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral 2D command capability support predicates.
 * backend-neutral 2D 命令 capability 支持谓词。
 */

#include "fgfx_planner_capability_internal.h"

bool fgfx_command_2d_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_CLEAR:
        return caps->profile_2d && caps->clear;

      case FGFX_CMD_FILL_RECT:
        return caps->profile_2d && caps->fill_rect;

      case FGFX_CMD_STROKE_RECT:
        return caps->profile_2d && caps->stroke_rect;

      case FGFX_CMD_STROKE_RECT_STYLED:
        return caps->profile_2d && caps->stroke_rect &&
               fgfx_rect_stroke_style_supported_by_caps(
                   &cmd->u.stroke_rect_styled.style, caps);

      case FGFX_CMD_FILL_ROUNDED_RECT:
      case FGFX_CMD_STROKE_ROUNDED_RECT:
        return caps->profile_2d && caps->rounded_rect;

      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        return caps->profile_2d && caps->rounded_rect &&
               caps->corner_radii;

      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        return caps->profile_2d && caps->rounded_rect &&
               caps->corner_radii &&
               fgfx_rounded_rect_radii_stroke_supported_by_caps(
                   &cmd->u.stroke_rounded_rect_radii.style, caps);

      case FGFX_CMD_FILL_ELLIPSE:
      case FGFX_CMD_STROKE_ELLIPSE:
        return caps->profile_2d && caps->ellipse;

      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        return caps->profile_2d && caps->ellipse &&
               fgfx_ellipse_stroke_style_supported_by_caps(
                   &cmd->u.stroke_ellipse_styled.style, caps);

      case FGFX_CMD_LINE:
        return caps->profile_2d && caps->line;

      case FGFX_CMD_LINE_STYLED:
        return caps->profile_2d && caps->line &&
               fgfx_line_stroke_style_supported_by_caps(
                   &cmd->u.line_styled.style, caps);

      case FGFX_CMD_BLIT:
        if (!caps->profile_2d || !caps->blit)
          {
            return false;
          }

        if ((cmd->u.blit.src_rect.w != cmd->u.blit.dst_rect.w ||
             cmd->u.blit.src_rect.h != cmd->u.blit.dst_rect.h) &&
            !caps->blit_scale)
          {
            return false;
          }

        if (cmd->u.blit.filter == FGFX_FILTER_NEAREST)
          {
            return caps->filter_nearest;
          }

        return caps->filter_bilinear;

      case FGFX_CMD_BLIT_AFFINE:
        if (!caps->profile_2d || !caps->blit || !caps->blit_affine)
          {
            return false;
          }

        if (cmd->u.blit_affine.filter == FGFX_FILTER_NEAREST)
          {
            return caps->filter_nearest;
          }

        return caps->filter_bilinear;

      case FGFX_CMD_GRADIENT_RECT:
        return caps->profile_2d && caps->gradient;

      case FGFX_CMD_MASK_BLEND:
        return caps->profile_2d && caps->mask;

      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        return caps->profile_2d && caps->path;

      case FGFX_CMD_STROKE_PATH_STYLED:
        return caps->profile_2d && caps->path && caps->stroke_style &&
               (!fgfx_stroke_style_has_dash(
                   &cmd->u.stroke_path_styled.style) ||
                caps->dash_stroke);

      default:
        return false;
    }
}
