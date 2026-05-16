/*
 * FGFX source note / FGFX 源码说明:
 * 2D capability blocker attribution rules.
 * 2D capability blocker 归因规则。
 */

#include "fgfx_planner_capability_internal.h"

void fgfx_capability_rule_add_2d_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  bool missing_op = false;

  if (!caps->profile_2d)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_PROFILE_DISABLED);
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_CLEAR:
        missing_op = !caps->clear;
        break;
      case FGFX_CMD_FILL_RECT:
        missing_op = !caps->fill_rect;
        break;
      case FGFX_CMD_STROKE_RECT:
        missing_op = !caps->stroke_rect;
        break;
      case FGFX_CMD_STROKE_RECT_STYLED:
        missing_op = !caps->stroke_rect || !caps->stroke_style ||
                     (fgfx_stroke_style_has_dash(
                        &cmd->u.stroke_rect_styled.style) &&
                      !caps->dash_stroke);
        break;
      case FGFX_CMD_FILL_ROUNDED_RECT:
      case FGFX_CMD_STROKE_ROUNDED_RECT:
        missing_op = !caps->rounded_rect;
        break;
      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        missing_op = !caps->rounded_rect || !caps->corner_radii;
        break;
      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        missing_op = !caps->rounded_rect || !caps->corner_radii ||
                     !caps->stroke_style ||
                     (fgfx_stroke_style_has_dash(
                        &cmd->u.stroke_rounded_rect_radii.style) &&
                      !caps->dash_stroke);
        break;
      case FGFX_CMD_FILL_ELLIPSE:
      case FGFX_CMD_STROKE_ELLIPSE:
        missing_op = !caps->ellipse;
        break;
      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        missing_op = !caps->ellipse || !caps->stroke_style ||
                     (fgfx_stroke_style_has_dash(
                        &cmd->u.stroke_ellipse_styled.style) &&
                      !caps->dash_stroke);
        break;
      case FGFX_CMD_LINE:
        missing_op = !caps->line;
        break;
      case FGFX_CMD_LINE_STYLED:
        missing_op = !caps->line || !caps->stroke_style ||
                     (fgfx_stroke_style_has_dash(&cmd->u.line_styled.style) &&
                      !caps->dash_stroke);
        break;
      case FGFX_CMD_BLIT:
        missing_op = !caps->blit ||
                     ((cmd->u.blit.src_rect.w != cmd->u.blit.dst_rect.w ||
                       cmd->u.blit.src_rect.h != cmd->u.blit.dst_rect.h) &&
                      !caps->blit_scale) ||
                     (cmd->u.blit.filter == FGFX_FILTER_NEAREST ?
                        !caps->filter_nearest : !caps->filter_bilinear);
        break;
      case FGFX_CMD_BLIT_AFFINE:
        missing_op = !caps->blit || !caps->blit_affine ||
                     (cmd->u.blit_affine.filter == FGFX_FILTER_NEAREST ?
                        !caps->filter_nearest : !caps->filter_bilinear);
        break;
      case FGFX_CMD_GRADIENT_RECT:
        missing_op = !caps->gradient;
        break;
      case FGFX_CMD_MASK_BLEND:
        missing_op = !caps->mask;
        break;
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        missing_op = !caps->path;
        break;
      case FGFX_CMD_STROKE_PATH_STYLED:
        missing_op = !caps->path || !caps->stroke_style ||
                     (fgfx_stroke_style_has_dash(
                        &cmd->u.stroke_path_styled.style) &&
                      !caps->dash_stroke);
        break;
      default:
        break;
    }

  if (missing_op)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_OP_UNSUPPORTED);
    }
}
