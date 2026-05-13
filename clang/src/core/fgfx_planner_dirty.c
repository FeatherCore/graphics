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

static fgfx_rect_t fgfx_effective_viewport(const fgfx_surface_t *target,
                                           const fgfx_3d_state_t *state)
{
  fgfx_rect_t viewport;

  if (state->viewport.w <= 0 || state->viewport.h <= 0)
    {
      viewport = fgfx_target_bounds(target);
    }
  else
    {
      viewport = (fgfx_rect_t){state->viewport.x, state->viewport.y,
                               state->viewport.w, state->viewport.h};
    }

  return fgfx_rect_intersection(viewport, fgfx_target_bounds(target));
}

static fgfx_rect_t fgfx_points_bounds(const fgfx_point_t *points,
                                      size_t count)
{
  fgfx_rect_t bounds = {0, 0, 0, 0};
  int32_t min_x;
  int32_t min_y;
  int32_t max_x;
  int32_t max_y;
  size_t i;

  if (points == NULL || count == 0)
    {
      return bounds;
    }

  min_x = points[0].x;
  min_y = points[0].y;
  max_x = points[0].x;
  max_y = points[0].y;
  for (i = 1; i < count; i++)
    {
      min_x = fgfx_min_i32(min_x, points[i].x);
      min_y = fgfx_min_i32(min_y, points[i].y);
      max_x = fgfx_max_i32(max_x, points[i].x);
      max_y = fgfx_max_i32(max_y, points[i].y);
    }

  bounds.x = min_x;
  bounds.y = min_y;
  bounds.w = max_x - min_x + 1;
  bounds.h = max_y - min_y + 1;
  return bounds;
}

static fgfx_rect_t fgfx_line_bounds(int32_t x0, int32_t y0,
                                    int32_t x1, int32_t y1)
{
  fgfx_rect_t bounds;

  bounds.x = fgfx_min_i32(x0, x1);
  bounds.y = fgfx_min_i32(y0, y1);
  bounds.w = fgfx_max_i32(x0, x1) - bounds.x + 1;
  bounds.h = fgfx_max_i32(y0, y1) - bounds.y + 1;
  return bounds;
}

bool fgfx_cmd_is_state(const fgfx_command_t *cmd)
{
  return cmd != NULL && cmd->kind >= FGFX_CMD_PUSH_STATE;
}

void fgfx_planner_state_init(fgfx_planner_state_t *state,
                                    const fgfx_surface_t *target)
{
  state->state = fgfx_2d_state_default();
  state->state.clip = fgfx_target_bounds(target);
  state->state.transform = fgfx_transform2d_identity();
  state->state.opacity = 255;
  state->inverse = fgfx_transform2d_identity();
  state->invertible = true;
  state->layer_depth = 0;
}

fgfx_status_t fgfx_planner_state_apply(const fgfx_command_t *cmd,
                                              const fgfx_surface_t *target,
                                              fgfx_planner_state_t *state,
                                              fgfx_planner_state_t *stack,
                                              size_t *depth)
{
  fgfx_rect_t clip;

  switch (cmd->kind)
    {
      case FGFX_CMD_PUSH_STATE:
        if (*depth >= FGFX_STATE_STACK_MAX)
          {
            return FGFX_ERR_OVERFLOW;
          }

        stack[(*depth)++] = *state;
        return FGFX_OK;

      case FGFX_CMD_POP_STATE:
        if (*depth == 0)
          {
            return FGFX_ERR_INVALID;
          }

        *state = stack[--(*depth)];
        return FGFX_OK;

      case FGFX_CMD_CLIP_RECT:
        clip = fgfx_transform2d_rect_bounds(state->state.transform,
                                            cmd->u.clip_rect.rect);
        state->state.clip = fgfx_rect_intersection(state->state.clip,
                                                   fgfx_rect_intersection(
                                                     clip,
                                                     fgfx_target_bounds(target)));
        return FGFX_OK;

      case FGFX_CMD_SET_TRANSFORM:
        state->state.transform = cmd->u.transform.transform;
        state->invertible = fgfx_transform2d_invert(state->state.transform,
                                                    &state->inverse);
        return FGFX_OK;

      case FGFX_CMD_CONCAT_TRANSFORM:
        state->state.transform =
          fgfx_transform2d_multiply(state->state.transform,
                                    cmd->u.transform.transform);
        state->invertible = fgfx_transform2d_invert(state->state.transform,
                                                    &state->inverse);
        return FGFX_OK;

      case FGFX_CMD_RESET_TRANSFORM:
        state->state.transform = fgfx_transform2d_identity();
        state->invertible = true;
        state->inverse = fgfx_transform2d_identity();
        return FGFX_OK;

      case FGFX_CMD_SET_OPACITY:
        state->state.opacity = cmd->u.set_opacity.opacity;
        return FGFX_OK;

      case FGFX_CMD_BEGIN_LAYER:
        if (state->layer_depth >= FGFX_LAYER_STACK_MAX)
          {
            return FGFX_ERR_OVERFLOW;
          }

        state->layer_depth++;
        return FGFX_OK;

      case FGFX_CMD_END_LAYER:
        if (state->layer_depth == 0)
          {
            return FGFX_ERR_INVALID;
          }

        state->layer_depth--;
        return FGFX_OK;

      default:
        return FGFX_ERR_INVALID;
    }
}

static fgfx_rect_t fgfx_rect_inflate(fgfx_rect_t rect, int32_t amount)
{
  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect) || amount <= 0)
    {
      return rect;
    }

  return (fgfx_rect_t){rect.x - amount, rect.y - amount,
                       rect.w + amount * 2, rect.h + amount * 2};
}

static int32_t fgfx_stroke_style_inflate(
                                      const fgfx_stroke_style_t *style)
{
  int32_t thickness;
  int32_t inflate;

  if (style == NULL)
    {
      return 1;
    }

  thickness = style->thickness <= 0 ? 1 : style->thickness;
  inflate = (thickness + 1) / 2;
  if (style->cap == FGFX_STROKE_CAP_SQUARE)
    {
      inflate += (thickness + 1) / 2;
    }

  return inflate;
}

static fgfx_rect_t fgfx_command_dirty_bounds(const fgfx_command_t *cmd,
                                             const fgfx_surface_t *target)
{
  if (cmd == NULL)
    {
      return (fgfx_rect_t){0, 0, 0, 0};
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_PUSH_STATE:
      case FGFX_CMD_POP_STATE:
      case FGFX_CMD_CLIP_RECT:
      case FGFX_CMD_SET_TRANSFORM:
      case FGFX_CMD_CONCAT_TRANSFORM:
      case FGFX_CMD_RESET_TRANSFORM:
      case FGFX_CMD_SET_OPACITY:
      case FGFX_CMD_BEGIN_LAYER:
      case FGFX_CMD_END_LAYER:
        return (fgfx_rect_t){0, 0, 0, 0};

      case FGFX_CMD_CLEAR:
      case FGFX_CMD_DRAW_VERTICES:
      case FGFX_CMD_DRAW_MESH:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
      case FGFX_CMD_DRAW_MESH_MATERIAL:
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return fgfx_target_bounds(target);

      case FGFX_CMD_FILL_RECT:
        return cmd->u.fill_rect.rect;

      case FGFX_CMD_STROKE_RECT:
        return fgfx_rect_inflate(cmd->u.stroke_rect.rect,
                                 (cmd->u.stroke_rect.thickness + 1) / 2);

      case FGFX_CMD_STROKE_RECT_STYLED:
        return fgfx_rect_inflate(cmd->u.stroke_rect_styled.rect,
                                 fgfx_stroke_style_inflate(
                                   &cmd->u.stroke_rect_styled.style));

      case FGFX_CMD_FILL_ROUNDED_RECT:
        return cmd->u.fill_rounded_rect.rect;

      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        return cmd->u.fill_rounded_rect_radii.rect;

      case FGFX_CMD_STROKE_ROUNDED_RECT:
        return fgfx_rect_inflate(cmd->u.stroke_rounded_rect.rect,
                                 (cmd->u.stroke_rounded_rect.thickness + 1) /
                                 2);

      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        return fgfx_rect_inflate(cmd->u.stroke_rounded_rect_radii.rect,
                                 fgfx_stroke_style_inflate(
                                   &cmd->u.stroke_rounded_rect_radii.style));

      case FGFX_CMD_FILL_ELLIPSE:
        return cmd->u.fill_ellipse.rect;

      case FGFX_CMD_STROKE_ELLIPSE:
        return fgfx_rect_inflate(cmd->u.stroke_ellipse.rect,
                                 (cmd->u.stroke_ellipse.thickness + 1) / 2);

      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        return fgfx_rect_inflate(cmd->u.stroke_ellipse_styled.rect,
                                 fgfx_stroke_style_inflate(
                                   &cmd->u.stroke_ellipse_styled.style));

      case FGFX_CMD_LINE:
        return fgfx_line_bounds(cmd->u.line.x0, cmd->u.line.y0,
                                cmd->u.line.x1, cmd->u.line.y1);

      case FGFX_CMD_LINE_STYLED:
        return fgfx_rect_inflate(
          fgfx_line_bounds(cmd->u.line_styled.x0, cmd->u.line_styled.y0,
                           cmd->u.line_styled.x1, cmd->u.line_styled.y1),
          fgfx_stroke_style_inflate(&cmd->u.line_styled.style));

      case FGFX_CMD_GRADIENT_RECT:
        return cmd->u.gradient_rect.rect;

      case FGFX_CMD_BLIT:
        return cmd->u.blit.dst_rect;

      case FGFX_CMD_BLIT_AFFINE:
        return cmd->u.blit_affine.dst_bounds;

      case FGFX_CMD_MASK_BLEND:
        return cmd->u.mask_blend.dst_rect;

      case FGFX_CMD_FILL_PATH:
        return fgfx_points_bounds(cmd->u.fill_path.points,
                                  cmd->u.fill_path.point_count);

      case FGFX_CMD_STROKE_PATH:
        return fgfx_points_bounds(cmd->u.stroke_path.points,
                                  cmd->u.stroke_path.point_count);

      case FGFX_CMD_STROKE_PATH_STYLED:
        return fgfx_rect_inflate(
          fgfx_points_bounds(cmd->u.stroke_path_styled.points,
                             cmd->u.stroke_path_styled.point_count),
          fgfx_stroke_style_inflate(&cmd->u.stroke_path_styled.style));
    }

  return (fgfx_rect_t){0, 0, 0, 0};
}

bool fgfx_command_is_2d_draw(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return false;
    }

  return cmd->kind >= FGFX_CMD_FILL_RECT &&
         cmd->kind <= FGFX_CMD_STROKE_PATH_STYLED;
}

static bool fgfx_command_is_3d_draw(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return false;
    }

  return cmd->kind == FGFX_CMD_DRAW_VERTICES ||
         cmd->kind == FGFX_CMD_DRAW_MESH ||
         cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL ||
         cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL ||
         cmd->kind == FGFX_CMD_DRAW_VERTICES_TRANSFORM ||
         cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM ||
         cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM ||
         cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM ||
         cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY ||
         cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL ||
         cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM ||
         cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM;
}

static const fgfx_3d_state_t *fgfx_command_3d_state(
                                      const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return &cmd->u.draw_mesh.state;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return &cmd->u.draw_vertices_material.state;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return &cmd->u.draw_mesh_material.state;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return &cmd->u.draw_vertices_transform.state;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return &cmd->u.draw_mesh_transform.state;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return &cmd->u.draw_vertices_material_transform.state;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return &cmd->u.draw_mesh_material_transform.state;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return &cmd->u.draw_vertex_array.state;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return &cmd->u.draw_vertex_array_material.state;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return &cmd->u.draw_vertex_array_transform.state;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return &cmd->u.draw_vertex_array_material_transform.state;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return &cmd->u.draw_vertices.state;
    }
}

fgfx_rect_t
fgfx_command_dirty_bounds_state(const fgfx_command_t *cmd,
                                const fgfx_surface_t *target,
                                const fgfx_planner_state_t *state)
{
  fgfx_rect_t bounds;

  if (cmd == NULL || fgfx_cmd_is_state(cmd))
    {
      if (cmd != NULL && cmd->kind == FGFX_CMD_BEGIN_LAYER)
        {
          bounds = fgfx_transform2d_rect_bounds(state->state.transform,
                                                cmd->u.begin_layer.bounds);
          bounds = fgfx_rect_intersection(bounds, state->state.clip);
          return fgfx_rect_intersection(bounds, fgfx_target_bounds(target));
        }

      return (fgfx_rect_t){0, 0, 0, 0};
    }

  bounds = fgfx_command_dirty_bounds(cmd, target);
  if (cmd->kind == FGFX_CMD_CLEAR)
    {
      return fgfx_rect_intersection(bounds, fgfx_target_bounds(target));
    }

  if (fgfx_command_is_3d_draw(cmd))
    {
      const fgfx_3d_state_t *render_state = fgfx_command_3d_state(cmd);
      bounds = fgfx_rect_intersection(
          bounds,
          fgfx_effective_viewport(target, render_state));
      return fgfx_rect_intersection(bounds, state->state.clip);
    }

  if (fgfx_command_is_2d_draw(cmd))
    {
      if (!state->invertible)
        {
          return (fgfx_rect_t){0, 0, 0, 0};
        }

      bounds = fgfx_transform2d_rect_bounds(state->state.transform, bounds);
    }

  bounds = fgfx_rect_intersection(bounds, state->state.clip);
  return fgfx_rect_intersection(bounds, fgfx_target_bounds(target));
}

fgfx_status_t fgfx_display_list_analyze_dirty(
                                  const fgfx_display_list_t *list,
                                  const fgfx_surface_t *target,
                                  fgfx_region_t *dirty)
{
  const fgfx_command_t *commands;
  fgfx_rect_t bounds;
  fgfx_planner_state_t state;
  fgfx_planner_state_t stack[FGFX_STATE_STACK_MAX];
  size_t depth = 0;
  size_t i;

  if (list == NULL || target == NULL || dirty == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_region_clear(dirty);
  bounds = fgfx_target_bounds(target);
  commands = (const fgfx_command_t *)list->commands;
  fgfx_planner_state_init(&state, target);
  for (i = 0; i < list->count; i++)
    {
      fgfx_rect_t rect;

      if (fgfx_cmd_is_state(&commands[i]))
        {
          if (commands[i].kind == FGFX_CMD_BEGIN_LAYER)
            {
              if (state.layer_depth == 0)
                {
                  rect = fgfx_command_dirty_bounds_state(&commands[i],
                                                         target, &state);
                  rect = fgfx_rect_intersection(rect, bounds);
                  if (fgfx_region_add_rect(dirty, rect) != FGFX_OK)
                    {
                      return FGFX_ERR_INVALID;
                    }
                }
            }

          fgfx_status_t status =
            fgfx_planner_state_apply(&commands[i], target, &state, stack,
                                     &depth);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      if (state.layer_depth > 0)
        {
          continue;
        }

      rect = fgfx_command_dirty_bounds_state(&commands[i], target, &state);
      rect = fgfx_rect_intersection(rect, bounds);
      if (fgfx_region_add_rect(dirty, rect) != FGFX_OK)
        {
          return FGFX_ERR_INVALID;
        }
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_display_list_analyze(const fgfx_display_list_t *list,
                                        const fgfx_surface_t *target,
                                        const fgfx_tile_policy_t *policy,
                                        fgfx_region_t *dirty,
                                        fgfx_region_t *tiles)
{
  fgfx_status_t status;

  if (dirty == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  status = fgfx_display_list_analyze_dirty(list, target, dirty);
  if (status != FGFX_OK || tiles == NULL)
    {
      return status;
    }

  return fgfx_region_build_tiles(dirty, target, policy, tiles);
}

