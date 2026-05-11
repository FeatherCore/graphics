#include "fgfx_internal.h"

#include <limits.h>
#include <string.h>

static int32_t fgfx_min_i32(int32_t a, int32_t b)
{
  return a < b ? a : b;
}

static int32_t fgfx_max_i32(int32_t a, int32_t b)
{
  return a > b ? a : b;
}

static bool fgfx_rect_equal(fgfx_rect_t a, fgfx_rect_t b);

static fgfx_rect_t fgfx_target_bounds(const fgfx_surface_t *target)
{
  fgfx_rect_t bounds = {0, 0, 0, 0};

  if (target != NULL)
    {
      bounds.w = (int32_t)target->width;
      bounds.h = (int32_t)target->height;
    }

  return bounds;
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

static bool fgfx_mvp_is_identity(const float mvp[16])
{
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };
  size_t i;

  for (i = 0; i < 16; i++)
    {
      if (mvp[i] != identity[i])
        {
          return false;
        }
    }

  return true;
}

static bool fgfx_sampler_is_default(const fgfx_sampler_state_t *sampler)
{
  return sampler->filter == FGFX_FILTER_BILINEAR &&
         sampler->wrap_u == FGFX_TEXTURE_WRAP_CLAMP &&
         sampler->wrap_v == FGFX_TEXTURE_WRAP_CLAMP;
}

static bool fgfx_viewport_state_is_default(const fgfx_3d_state_t *state)
{
  return state->viewport.w <= 0 && state->viewport.h <= 0 &&
         state->depth_min == 0.0f && state->depth_max == 1.0f &&
         !state->depth_clip;
}

static bool fgfx_light_state_supported_by_caps(const fgfx_3d_state_t *state,
                                               const fgfx_caps_t *caps)
{
  size_t i;

  if (state->light_count > FGFX_LIGHT_MAX ||
      state->light_count > caps->max_lights)
    {
      return false;
    }

  for (i = 0; i < state->light_count; i++)
    {
      const fgfx_light_t *light = &state->lights[i];
      if (light->type == FGFX_LIGHT_DIRECTIONAL &&
          !caps->directional_light)
        {
          return false;
        }

      if (light->type == FGFX_LIGHT_POINT &&
          (!caps->point_light || light->range <= 0.0f))
        {
          return false;
        }
    }

  return true;
}

static bool fgfx_material_lighting_supported_by_caps(
                                      const fgfx_material_t *material,
                                      const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps)
{
  if (material->shading == FGFX_MATERIAL_SHADING_UNLIT)
    {
      return true;
    }

  return material->shading == FGFX_MATERIAL_SHADING_LAMBERT &&
         caps->material_lighting && caps->vertex_normals &&
         fgfx_light_state_supported_by_caps(state, caps);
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

typedef struct
{
  fgfx_2d_state_t state;
  fgfx_transform2d_t inverse;
  bool invertible;
  size_t layer_depth;
} fgfx_planner_state_t;

static bool fgfx_cmd_is_state(const fgfx_command_t *cmd)
{
  return cmd != NULL && cmd->kind >= FGFX_CMD_PUSH_STATE;
}

static void fgfx_planner_state_init(fgfx_planner_state_t *state,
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

static fgfx_status_t fgfx_planner_state_apply(const fgfx_command_t *cmd,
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

static bool fgfx_transform2d_is_identity(fgfx_transform2d_t transform)
{
  fgfx_transform2d_t id = fgfx_transform2d_identity();

  return memcmp(&transform, &id, sizeof(transform)) == 0;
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

static bool fgfx_stroke_style_has_dash(
                                      const fgfx_stroke_style_t *style)
{
  return style != NULL && style->dash_count > 0;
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

static bool fgfx_command_is_2d_draw(const fgfx_command_t *cmd)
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

static fgfx_rect_t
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

fgfx_tile_policy_t fgfx_tile_policy_default(void)
{
  fgfx_tile_policy_t policy = {64, 64};
  return policy;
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

static bool fgfx_rect_equal(fgfx_rect_t a, fgfx_rect_t b)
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

static bool fgfx_index_buffer_supported_by_caps(
                                      const fgfx_index_buffer_t *indices,
                                      const fgfx_caps_t *caps)
{
  if (indices == NULL)
    {
      return true;
    }

  if (indices->index_type == FGFX_INDEX_U16)
    {
      return caps->index_u16;
    }

  if (indices->index_type == FGFX_INDEX_U32)
    {
      return caps->index_u32;
    }

  return false;
}

static bool fgfx_material_supported_by_caps(const fgfx_material_t *material,
                                            const fgfx_3d_state_t *state,
                                            const fgfx_caps_t *caps)
{
  if (!caps->material_resource || material == NULL)
    {
      return false;
    }

  if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
      !caps->material_solid_color)
    {
      return false;
    }

  if ((material->mode == FGFX_MATERIAL_TEXTURED ||
       material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
      (!caps->texture_resource || !caps->material_textured))
    {
      return false;
    }

  if (!fgfx_sampler_is_default(&material->sampler) &&
      !caps->sampler_state_3d)
    {
      return false;
    }

  return fgfx_material_lighting_supported_by_caps(material, state, caps);
}

static bool fgfx_3d_state_supported_by_caps(const fgfx_3d_state_t *state,
                                            const fgfx_caps_t *caps)
{
  if (!fgfx_viewport_state_is_default(state) && !caps->viewport_3d)
    {
      return false;
    }

  if (state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_CANONICAL &&
      !caps->depth_clip_mode_3d)
    {
      return false;
    }

  if (!fgfx_sampler_is_default(&state->sampler) && !caps->sampler_state_3d)
    {
      return false;
    }

  if (state->stencil.enabled || state->depth_write ||
      state->depth_func != FGFX_DEPTH_ALWAYS)
    {
      return caps->depth_stencil;
    }

  return true;
}

static bool fgfx_command_supported_by_caps(const fgfx_command_t *cmd,
                                           const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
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
        return true;

      case FGFX_CMD_CLEAR:
        return caps->profile_2d && caps->clear;

      case FGFX_CMD_FILL_RECT:
        return caps->profile_2d && caps->fill_rect;

      case FGFX_CMD_STROKE_RECT:
        return caps->profile_2d && caps->stroke_rect;

      case FGFX_CMD_STROKE_RECT_STYLED:
        return caps->profile_2d && caps->stroke_rect &&
               caps->stroke_style &&
               (!fgfx_stroke_style_has_dash(&cmd->u.stroke_rect_styled.style) ||
                caps->dash_stroke);

      case FGFX_CMD_FILL_ROUNDED_RECT:
      case FGFX_CMD_STROKE_ROUNDED_RECT:
        return caps->profile_2d && caps->rounded_rect;

      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        return caps->profile_2d && caps->rounded_rect &&
               caps->corner_radii;

      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        return caps->profile_2d && caps->rounded_rect &&
               caps->corner_radii && caps->stroke_style &&
               (!fgfx_stroke_style_has_dash(
                   &cmd->u.stroke_rounded_rect_radii.style) ||
                caps->dash_stroke);

      case FGFX_CMD_FILL_ELLIPSE:
      case FGFX_CMD_STROKE_ELLIPSE:
        return caps->profile_2d && caps->ellipse;

      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        return caps->profile_2d && caps->ellipse && caps->stroke_style &&
               (!fgfx_stroke_style_has_dash(
                   &cmd->u.stroke_ellipse_styled.style) ||
                caps->dash_stroke);

      case FGFX_CMD_LINE:
        return caps->profile_2d && caps->line;

      case FGFX_CMD_LINE_STYLED:
        return caps->profile_2d && caps->line && caps->stroke_style &&
               (!fgfx_stroke_style_has_dash(&cmd->u.line_styled.style) ||
                caps->dash_stroke);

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

      case FGFX_CMD_DRAW_VERTICES:
        if (!caps->profile_3d)
          {
            return false;
          }

        if (!fgfx_mvp_is_identity(cmd->u.draw_vertices.mvp) &&
            !caps->mvp_matrix)
          {
            return false;
          }

        if (!fgfx_viewport_state_is_default(&cmd->u.draw_vertices.state) &&
            !caps->viewport_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices.state.depth_clip_mode !=
                FGFX_DEPTH_CLIP_MODE_CANONICAL &&
            !caps->depth_clip_mode_3d)
          {
            return false;
          }

        if (!fgfx_sampler_is_default(&cmd->u.draw_vertices.state.sampler) &&
            !caps->sampler_state_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices.state.stencil.enabled ||
            cmd->u.draw_vertices.state.depth_write ||
            cmd->u.draw_vertices.state.depth_func != FGFX_DEPTH_ALWAYS)
          {
            return caps->depth_stencil;
          }

        return true;

      case FGFX_CMD_DRAW_MESH:
        {
          const fgfx_mesh_t *mesh = cmd->u.draw_mesh.mesh;
          if (!caps->profile_3d || !caps->mesh_resource || mesh == NULL)
            {
              return false;
            }

          if (mesh->index_buffer != NULL)
            {
              if (mesh->index_buffer->index_type == FGFX_INDEX_U16 &&
                  !caps->index_u16)
                {
                  return false;
                }

              if (mesh->index_buffer->index_type == FGFX_INDEX_U32 &&
                  !caps->index_u32)
                {
                  return false;
                }
            }

          if (!fgfx_mvp_is_identity(cmd->u.draw_mesh.mvp) &&
              !caps->mvp_matrix)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(&cmd->u.draw_mesh.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&cmd->u.draw_mesh.state.sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh.state.stencil.enabled ||
              cmd->u.draw_mesh.state.depth_write ||
              cmd->u.draw_mesh.state.depth_func != FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        {
          const fgfx_material_t *material =
            cmd->u.draw_vertices_material.material;
          if (!caps->profile_3d || !caps->material_resource ||
              material == NULL)
            {
              return false;
            }

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if (!fgfx_mvp_is_identity(cmd->u.draw_vertices_material.mvp) &&
              !caps->mvp_matrix)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_vertices_material.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_vertices_material.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material, &cmd->u.draw_vertices_material.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_vertices_material.state.stencil.enabled ||
              cmd->u.draw_vertices_material.state.depth_write ||
              cmd->u.draw_vertices_material.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_MESH_MATERIAL:
        {
          const fgfx_mesh_t *mesh = cmd->u.draw_mesh_material.mesh;
          const fgfx_material_t *material =
            cmd->u.draw_mesh_material.material;
          if (!caps->profile_3d || !caps->mesh_resource ||
              !caps->material_resource || mesh == NULL ||
              material == NULL)
            {
              return false;
            }

          if (mesh->index_buffer != NULL)
            {
              if (mesh->index_buffer->index_type == FGFX_INDEX_U16 &&
                  !caps->index_u16)
                {
                  return false;
                }

              if (mesh->index_buffer->index_type == FGFX_INDEX_U32 &&
                  !caps->index_u32)
                {
                  return false;
                }
            }

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if (!fgfx_mvp_is_identity(cmd->u.draw_mesh_material.mvp) &&
              !caps->mvp_matrix)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_mesh_material.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_material.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material, &cmd->u.draw_mesh_material.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_mesh_material.state.stencil.enabled ||
              cmd->u.draw_mesh_material.state.depth_write ||
              cmd->u.draw_mesh_material.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        if (!caps->profile_3d || !caps->transform_3d || !caps->camera_3d ||
            !caps->mvp_matrix)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.transform.has_normal_matrix &&
            !caps->normal_matrix_3d)
          {
            return false;
          }

        if (!fgfx_viewport_state_is_default(
                &cmd->u.draw_vertices_transform.state) &&
            !caps->viewport_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.state.depth_clip_mode !=
                FGFX_DEPTH_CLIP_MODE_CANONICAL &&
            !caps->depth_clip_mode_3d)
          {
            return false;
          }

        if (!fgfx_sampler_is_default(
                &cmd->u.draw_vertices_transform.state.sampler) &&
            !caps->sampler_state_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.state.stencil.enabled ||
            cmd->u.draw_vertices_transform.state.depth_write ||
            cmd->u.draw_vertices_transform.state.depth_func !=
              FGFX_DEPTH_ALWAYS)
          {
            return caps->depth_stencil;
          }

        return true;

      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        {
          const fgfx_mesh_t *mesh = cmd->u.draw_mesh_transform.mesh;
          if (!caps->profile_3d || !caps->mesh_resource ||
              !caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix ||
              mesh == NULL)
            {
              return false;
            }

          if (mesh->index_buffer != NULL)
            {
              if (mesh->index_buffer->index_type == FGFX_INDEX_U16 &&
                  !caps->index_u16)
                {
                  return false;
                }

              if (mesh->index_buffer->index_type == FGFX_INDEX_U32 &&
                  !caps->index_u32)
                {
                  return false;
                }
            }

          if (cmd->u.draw_mesh_transform.transform.has_normal_matrix &&
              !caps->normal_matrix_3d)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_mesh_transform.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_transform.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(
                  &cmd->u.draw_mesh_transform.state.sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_transform.state.stencil.enabled ||
              cmd->u.draw_mesh_transform.state.depth_write ||
              cmd->u.draw_mesh_transform.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        {
          const fgfx_material_t *material =
            cmd->u.draw_vertices_material_transform.material;
          if (!caps->profile_3d || !caps->material_resource ||
              !caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix ||
              material == NULL)
            {
              return false;
            }

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if ((material->shading == FGFX_MATERIAL_SHADING_LAMBERT ||
               cmd->u.draw_vertices_material_transform.transform
                 .has_normal_matrix) &&
              !caps->normal_matrix_3d)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_vertices_material_transform.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_vertices_material_transform.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material,
                  &cmd->u.draw_vertices_material_transform.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_vertices_material_transform.state.stencil.enabled ||
              cmd->u.draw_vertices_material_transform.state.depth_write ||
              cmd->u.draw_vertices_material_transform.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        {
          const fgfx_mesh_t *mesh =
            cmd->u.draw_mesh_material_transform.mesh;
          const fgfx_material_t *material =
            cmd->u.draw_mesh_material_transform.material;
          if (!caps->profile_3d || !caps->mesh_resource ||
              !caps->material_resource || !caps->transform_3d ||
              !caps->camera_3d || !caps->mvp_matrix || mesh == NULL ||
              material == NULL)
            {
              return false;
            }

          if (mesh->index_buffer != NULL)
            {
              if (mesh->index_buffer->index_type == FGFX_INDEX_U16 &&
                  !caps->index_u16)
                {
                  return false;
                }

              if (mesh->index_buffer->index_type == FGFX_INDEX_U32 &&
                  !caps->index_u32)
                {
                  return false;
                }
            }

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if ((material->shading == FGFX_MATERIAL_SHADING_LAMBERT ||
               cmd->u.draw_mesh_material_transform.transform
                 .has_normal_matrix) &&
              !caps->normal_matrix_3d)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_mesh_material_transform.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_material_transform.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material,
                  &cmd->u.draw_mesh_material_transform.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_mesh_material_transform.state.stencil.enabled ||
              cmd->u.draw_mesh_material_transform.state.depth_write ||
              cmd->u.draw_mesh_material_transform.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams ||
            cmd->u.draw_vertex_array.array == NULL)
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array.array->index_buffer, caps))
          {
            return false;
          }

        if (!fgfx_mvp_is_identity(cmd->u.draw_vertex_array.mvp) &&
            !caps->mvp_matrix)
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array.state, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams ||
            cmd->u.draw_vertex_array_material.array == NULL ||
            !fgfx_material_supported_by_caps(
                cmd->u.draw_vertex_array_material.material,
                &cmd->u.draw_vertex_array_material.state, caps))
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array_material.array->index_buffer,
                caps))
          {
            return false;
          }

        if (!fgfx_mvp_is_identity(cmd->u.draw_vertex_array_material.mvp) &&
            !caps->mvp_matrix)
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array_material.state, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams || !caps->transform_3d ||
            !caps->camera_3d || !caps->mvp_matrix ||
            cmd->u.draw_vertex_array_transform.array == NULL)
          {
            return false;
          }

        if (cmd->u.draw_vertex_array_transform.transform.has_normal_matrix &&
            !caps->normal_matrix_3d)
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array_transform.array->index_buffer,
                caps))
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array_transform.state, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams || !caps->transform_3d ||
            !caps->camera_3d || !caps->mvp_matrix ||
            cmd->u.draw_vertex_array_material_transform.array == NULL ||
            !fgfx_material_supported_by_caps(
                cmd->u.draw_vertex_array_material_transform.material,
                &cmd->u.draw_vertex_array_material_transform.state, caps))
          {
            return false;
          }

        if ((cmd->u.draw_vertex_array_material_transform.material->shading ==
               FGFX_MATERIAL_SHADING_LAMBERT ||
             cmd->u.draw_vertex_array_material_transform.transform
               .has_normal_matrix) &&
            !caps->normal_matrix_3d)
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array_material_transform.array
                  ->index_buffer,
                caps))
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array_material_transform.state, caps);
    }

  return false;
}

static bool fgfx_command_supported_by_caps_state(
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps,
                                      const fgfx_planner_state_t *state,
                                      const fgfx_surface_t *target)
{
  bool needs_clip;

  if (fgfx_cmd_is_state(cmd))
    {
      return true;
    }

  if (!fgfx_command_supported_by_caps(cmd, caps))
    {
      return false;
    }

  if (state != NULL && state->layer_depth > 0 && !caps->layer)
    {
      return false;
    }

  if (cmd == NULL || state == NULL || cmd->kind == FGFX_CMD_CLEAR)
    {
      return true;
    }

  needs_clip = !fgfx_rect_equal(state->state.clip, fgfx_target_bounds(target));
  if (needs_clip && !caps->clip)
    {
      return false;
    }

  if (fgfx_command_is_2d_draw(cmd))
    {
      if (!fgfx_transform2d_is_identity(state->state.transform) &&
          !caps->transform_2d)
        {
          return false;
        }

      if (state->state.opacity != 255 && !caps->opacity)
        {
          return false;
        }
    }

  return true;
}

static uint64_t fgfx_region_area(const fgfx_region_t *region)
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

static bool fgfx_barrier_has_op(const fgfx_barrier_plan_t *plan,
                                fgfx_barrier_op_t op)
{
  size_t i;

  if (plan == NULL)
    {
      return false;
    }

  for (i = 0; i < plan->count; i++)
    {
      if (plan->ops[i] == op)
        {
          return true;
        }
    }

  return false;
}

static fgfx_status_t fgfx_default_estimate(const fgfx_display_list_t *list,
                                           const fgfx_surface_t *target,
                                           const fgfx_frame_plan_t *plan,
                                           fgfx_cost_t *cost)
{
  uint64_t dirty_area;
  uint64_t bytes_per_pixel;

  if (list == NULL || target == NULL || plan == NULL || cost == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(cost, 0, sizeof(*cost));
  dirty_area = fgfx_region_area(plan->dirty);
  bytes_per_pixel = target->format == FGFX_FORMAT_RGB565 ? 2u :
                    target->format == FGFX_FORMAT_A8 ? 1u : 4u;

  cost->cpu_cycles = (uint64_t)list->count * 120u + dirty_area * 12u +
                     (uint64_t)plan->barriers->count * 80u;
  cost->bus_bytes_read = dirty_area * bytes_per_pixel;
  cost->bus_bytes_written = dirty_area * bytes_per_pixel;
  cost->submit_count = plan->stats.submit_count;
  cost->barrier_count = (uint32_t)plan->barriers->count;
  cost->command_bytes = (uint32_t)list->count * 32u;

  if (fgfx_barrier_has_op(plan->barriers, FGFX_BARRIER_FLUSH_CPU))
    {
      cost->cache_flush_bytes = (uint32_t)(dirty_area * bytes_per_pixel);
    }

  if (fgfx_barrier_has_op(plan->barriers, FGFX_BARRIER_INVALIDATE_CPU))
    {
      cost->cache_invalidate_bytes = (uint32_t)(dirty_area * bytes_per_pixel);
    }

  return FGFX_OK;
}

static uint64_t fgfx_rect_area(fgfx_rect_t rect)
{
  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return 0;
    }

  return (uint64_t)rect.w * (uint64_t)rect.h;
}

static uint32_t fgfx_surface_bytes_per_pixel(const fgfx_surface_t *target)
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

static fgfx_render_pass_kind_t
fgfx_pass_kind_from_outcome(fgfx_plan_outcome_t outcome)
{
  if (outcome == FGFX_PLAN_OUTCOME_NATIVE_HARDWARE)
    {
      return FGFX_RENDER_PASS_NATIVE;
    }

  if (outcome == FGFX_PLAN_OUTCOME_UNSUPPORTED)
    {
      return FGFX_RENDER_PASS_UNSUPPORTED;
    }

  return FGFX_RENDER_PASS_SOFTWARE;
}

static fgfx_fallback_kind_t
fgfx_fallback_kind_from_outcome(fgfx_plan_outcome_t outcome)
{
  return outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK ?
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE : FGFX_FALLBACK_NONE;
}

static bool fgfx_command_has_bounded_fallback(const fgfx_command_t *cmd,
                                              fgfx_rect_t bounds)
{
  if (cmd == NULL || fgfx_rect_is_empty(bounds))
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_MASK_BLEND:
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        return true;

      case FGFX_CMD_BLIT_AFFINE:
        return cmd->u.blit_affine.blend == FGFX_BLEND_SRC_OVER ||
               cmd->u.blit_affine.blend == FGFX_BLEND_ADD;

      case FGFX_CMD_DRAW_VERTICES:
      case FGFX_CMD_DRAW_MESH:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return false;

      default:
        return false;
    }
}

static bool fgfx_path_uses_non_default_state(const fgfx_command_t *cmd,
                                             const fgfx_planner_state_t *state,
                                             const fgfx_surface_t *target)
{
  if (cmd == NULL || state == NULL ||
      (cmd->kind != FGFX_CMD_FILL_PATH &&
       cmd->kind != FGFX_CMD_STROKE_PATH))
    {
      return false;
    }

  return !fgfx_rect_equal(state->state.clip, fgfx_target_bounds(target)) ||
         !fgfx_transform2d_is_identity(state->state.transform) ||
         state->state.opacity != 255;
}

static fgfx_fallback_kind_t
fgfx_classify_fallback(const fgfx_command_t *cmd,
                       const fgfx_caps_t *caps,
                       fgfx_plan_outcome_t outcome,
                       fgfx_rect_t bounds,
                       const fgfx_planner_state_t *state,
                       const fgfx_surface_t *target)
{
  if (outcome != FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK)
    {
      return FGFX_FALLBACK_NONE;
    }

  if (fgfx_path_uses_non_default_state(cmd, state, target))
    {
      return FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
    }

  if (caps != NULL && caps->profile_2d && caps->blit &&
      caps->filter_nearest &&
      fgfx_command_has_bounded_fallback(cmd, bounds))
    {
      return FGFX_FALLBACK_INDEPENDENT_PRERENDER;
    }

  return FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
}

static uint32_t fgfx_pass_access(fgfx_render_pass_kind_t kind)
{
  if (kind == FGFX_RENDER_PASS_NATIVE)
    {
      return FGFX_SURFACE_GPU_WRITE;
    }

  if (kind == FGFX_RENDER_PASS_SOFTWARE)
    {
      return FGFX_SURFACE_CPU_WRITE;
    }

  return 0;
}

static fgfx_plan_outcome_t
fgfx_classify_command(const fgfx_command_t *cmd,
                      const fgfx_caps_t *caps,
                      const fgfx_caps_t *soft_caps,
                      fgfx_plan_backend_t backend_kind,
                      const fgfx_planner_state_t *state,
                      const fgfx_surface_t *target)
{
  bool backend_supported =
    fgfx_command_supported_by_caps_state(cmd, caps, state, target);
  bool soft_supported =
    fgfx_command_supported_by_caps_state(cmd, soft_caps, state, target);

  if (backend_supported && backend_kind == FGFX_PLAN_BACKEND_NATIVE)
    {
      return FGFX_PLAN_OUTCOME_NATIVE_HARDWARE;
    }

  if (backend_supported && backend_kind == FGFX_PLAN_BACKEND_SOFT)
    {
      return FGFX_PLAN_OUTCOME_SOFTWARE_OP;
    }

  if (!backend_supported && soft_supported)
    {
      return FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK;
    }

  return FGFX_PLAN_OUTCOME_UNSUPPORTED;
}

static fgfx_cost_t fgfx_estimate_pass_cost(fgfx_plan_outcome_t outcome,
                                           uint32_t op_count,
                                           fgfx_rect_t bounds,
                                           const fgfx_surface_t *target,
                                           uint32_t barrier_count,
                                           fgfx_fallback_kind_t fallback)
{
  fgfx_cost_t cost;
  uint64_t area;
  uint64_t bytes;

  memset(&cost, 0, sizeof(cost));
  area = fgfx_rect_area(bounds);
  bytes = area * (uint64_t)fgfx_surface_bytes_per_pixel(target);

  cost.bus_bytes_read = bytes;
  cost.bus_bytes_written = bytes;
  cost.barrier_count = barrier_count;
  cost.command_bytes = op_count * 32u;
  if (fallback == FGFX_FALLBACK_INDEPENDENT_PRERENDER)
    {
      cost.temporary_bytes = (uint32_t)bytes;
    }

  if (outcome == FGFX_PLAN_OUTCOME_NATIVE_HARDWARE)
    {
      cost.cpu_cycles = (uint64_t)op_count * 24u;
      cost.gpu_cycles = (uint64_t)op_count * 96u + area * 4u;
      cost.submit_count = op_count == 0 ? 0u : 1u;
    }
  else if (outcome == FGFX_PLAN_OUTCOME_UNSUPPORTED)
    {
      cost.quality_loss = 1;
    }
  else
    {
      cost.cpu_cycles = (uint64_t)op_count * 96u + area * 10u +
                         (uint64_t)barrier_count * 64u;
    }

  return cost;
}

void fgfx_render_pass_plan_init(fgfx_render_pass_plan_t *plan,
                                fgfx_render_pass_t *storage,
                                size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  plan->passes = storage;
  plan->count = 0;
  plan->capacity = capacity;
  plan->overflow = false;
}

void fgfx_render_pass_plan_clear(fgfx_render_pass_plan_t *plan)
{
  if (plan != NULL)
    {
      plan->count = 0;
      plan->overflow = false;
    }
}

void fgfx_fallback_surface_plan_init(fgfx_fallback_surface_plan_t *plan,
                                     fgfx_fallback_surface_t *storage,
                                     size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  plan->surfaces = storage;
  plan->count = 0;
  plan->capacity = capacity;
  plan->overflow = false;
}

void fgfx_fallback_surface_plan_clear(fgfx_fallback_surface_plan_t *plan)
{
  if (plan != NULL)
    {
      plan->count = 0;
      plan->overflow = false;
    }
}

void fgfx_composite_plan_init(fgfx_composite_plan_t *plan,
                              fgfx_composite_t *storage,
                              size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  plan->composites = storage;
  plan->count = 0;
  plan->capacity = capacity;
  plan->overflow = false;
}

void fgfx_composite_plan_clear(fgfx_composite_plan_t *plan)
{
  if (plan != NULL)
    {
      plan->count = 0;
      plan->overflow = false;
    }
}

void fgfx_frame_plan_set_pass_plan(fgfx_frame_plan_t *plan,
                                   fgfx_render_pass_plan_t *passes)
{
  if (plan != NULL)
    {
      plan->passes = passes;
    }
}

void fgfx_frame_plan_set_fallback_plans(
                              fgfx_frame_plan_t *plan,
                              fgfx_fallback_surface_plan_t *fallback_surfaces,
                              fgfx_composite_plan_t *composites)
{
  if (plan != NULL)
    {
      plan->fallback_surfaces = fallback_surfaces;
      plan->composites = composites;
    }
}

static void fgfx_render_pass_plan_conservative(fgfx_render_pass_plan_t *plan,
                                               const fgfx_display_list_t *list,
                                               const fgfx_surface_t *target,
                                               const fgfx_region_t *dirty,
                                               uint32_t barrier_count,
                                               fgfx_plan_outcome_t outcome)
{
  fgfx_rect_t bounds;

  if (plan == NULL)
    {
      return;
    }

  plan->overflow = true;
  if (plan->passes == NULL || plan->capacity == 0)
    {
      plan->count = 0;
      return;
    }

  bounds = fgfx_region_bounds(dirty);
  if (fgfx_rect_is_empty(bounds))
    {
      bounds = fgfx_target_bounds(target);
    }

  memset(&plan->passes[0], 0, sizeof(plan->passes[0]));
  plan->passes[0].kind = fgfx_pass_kind_from_outcome(outcome);
  plan->passes[0].outcome = outcome;
  plan->passes[0].first_op = 0;
  plan->passes[0].op_count = list == NULL ? 0u : (uint32_t)list->count;
  plan->passes[0].bounds = bounds;
  plan->passes[0].barrier_first = 0;
  plan->passes[0].barrier_count = barrier_count;
  plan->passes[0].fallback = outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK ?
                              FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE :
                              fgfx_fallback_kind_from_outcome(outcome);
  plan->passes[0].cost = fgfx_estimate_pass_cost(outcome,
                                                 plan->passes[0].op_count,
                                                 bounds,
                                                 target,
                                                 barrier_count,
                                                 plan->passes[0].fallback);
  plan->count = 1;
}

static fgfx_status_t fgfx_render_pass_plan_append(
                                  fgfx_render_pass_plan_t *plan,
                                  const fgfx_render_pass_t *pass,
                                  const fgfx_surface_t *target)
{
  fgfx_render_pass_t *last;

  if (plan == NULL || pass == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (plan->overflow)
    {
      return FGFX_OK;
    }

  if (plan->count > 0)
    {
      last = &plan->passes[plan->count - 1];
      if (last->outcome == pass->outcome &&
          last->fallback == pass->fallback &&
          last->first_op + last->op_count == pass->first_op)
        {
          last->op_count += pass->op_count;
          last->bounds = fgfx_rect_union(last->bounds, pass->bounds);
          last->barrier_count += pass->barrier_count;
          last->cost = fgfx_estimate_pass_cost(last->outcome,
                                               last->op_count,
                                               last->bounds,
                                               target,
                                               last->barrier_count,
                                               last->fallback);
          return FGFX_OK;
        }
    }

  if (plan->passes == NULL || plan->count >= plan->capacity)
    {
      plan->overflow = true;
      return FGFX_OK;
    }

  plan->passes[plan->count++] = *pass;
  return FGFX_OK;
}

static fgfx_status_t fgfx_build_render_passes(fgfx_frame_plan_t *plan,
                                              const fgfx_display_list_t *list,
                                              const fgfx_surface_t *target,
                                              fgfx_plan_backend_t backend_kind)
{
  const fgfx_command_t *commands;
  fgfx_caps_t soft_caps;
  fgfx_surface_t planned_surface;
  fgfx_planner_state_t state;
  fgfx_planner_state_t state_stack[FGFX_STATE_STACK_MAX];
  size_t state_depth = 0;
  uint32_t current_access = 0;
  fgfx_status_t status;
  size_t i;

  if (plan == NULL || list == NULL || target == NULL ||
      plan->passes == NULL || plan->barriers == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_render_pass_plan_clear(plan->passes);
  fgfx_barrier_plan_clear(plan->barriers);

  planned_surface = *target;
  commands = (const fgfx_command_t *)list->commands;
  soft_caps = fgfx_soft_backend()->get_caps(fgfx_soft_backend());
  fgfx_planner_state_init(&state, target);

  for (i = 0; i < list->count; i++)
    {
      fgfx_plan_outcome_t outcome;
      fgfx_render_pass_kind_t kind;
      fgfx_render_pass_t pass;
      fgfx_rect_t bounds;
      uint32_t desired_access;
      uint32_t barrier_first;

      if (fgfx_cmd_is_state(&commands[i]))
        {
          if (current_access != 0)
            {
              status = fgfx_surface_commit(&planned_surface, current_access);
              if (status != FGFX_OK)
                {
                  return status;
                }

              current_access = 0;
            }

          status = fgfx_planner_state_apply(&commands[i], target, &state,
                                            state_stack, &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      outcome = fgfx_classify_command(&commands[i], &plan->caps, &soft_caps,
                                      backend_kind, &state, target);
      kind = fgfx_pass_kind_from_outcome(outcome);
      desired_access = fgfx_pass_access(kind);
      if (current_access != desired_access)
        {
          if (current_access != 0)
            {
              status = fgfx_surface_commit(&planned_surface, current_access);
              if (status != FGFX_OK)
                {
                  return status;
                }
            }

          barrier_first = (uint32_t)plan->barriers->count;
          status = fgfx_surface_prepare(&planned_surface, desired_access,
                                        plan->barriers);
          if (status != FGFX_OK)
            {
              return status;
            }

          current_access = desired_access;
        }
      else
        {
          barrier_first = (uint32_t)plan->barriers->count;
        }

      bounds = fgfx_command_dirty_bounds_state(&commands[i], target,
                                               &state);

      memset(&pass, 0, sizeof(pass));
      pass.kind = kind;
      pass.outcome = outcome;
      pass.first_op = (uint32_t)i;
      pass.op_count = 1;
      pass.bounds = bounds;
      pass.barrier_first = barrier_first;
      pass.barrier_count = (uint32_t)plan->barriers->count - barrier_first;
      pass.fallback = fgfx_classify_fallback(&commands[i], &plan->caps,
                                             outcome, bounds, &state,
                                             target);
      pass.cost = fgfx_estimate_pass_cost(outcome, pass.op_count, bounds,
                                          target, pass.barrier_count,
                                          pass.fallback);

      status = fgfx_render_pass_plan_append(plan->passes, &pass, target);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  if (current_access != 0)
    {
      status = fgfx_surface_commit(&planned_surface, current_access);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  plan->planned_surface_state = planned_surface.state;
  if (plan->passes->overflow)
    {
      fgfx_plan_outcome_t outcome = backend_kind == FGFX_PLAN_BACKEND_NATIVE ?
                                    FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK :
                                    FGFX_PLAN_OUTCOME_SOFTWARE_OP;
      fgfx_render_pass_plan_conservative(plan->passes, list, target,
                                         plan->dirty,
                                         (uint32_t)plan->barriers->count,
                                         outcome);
    }

  return FGFX_OK;
}

static fgfx_blend_t fgfx_command_blend(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return FGFX_BLEND_REPLACE;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_FILL_RECT:
        return cmd->u.fill_rect.blend;

      case FGFX_CMD_STROKE_RECT:
        return cmd->u.stroke_rect.blend;

      case FGFX_CMD_STROKE_RECT_STYLED:
        return cmd->u.stroke_rect_styled.blend;

      case FGFX_CMD_FILL_ROUNDED_RECT:
        return cmd->u.fill_rounded_rect.blend;

      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        return cmd->u.fill_rounded_rect_radii.blend;

      case FGFX_CMD_STROKE_ROUNDED_RECT:
        return cmd->u.stroke_rounded_rect.blend;

      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        return cmd->u.stroke_rounded_rect_radii.blend;

      case FGFX_CMD_FILL_ELLIPSE:
        return cmd->u.fill_ellipse.blend;

      case FGFX_CMD_STROKE_ELLIPSE:
        return cmd->u.stroke_ellipse.blend;

      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        return cmd->u.stroke_ellipse_styled.blend;

      case FGFX_CMD_LINE:
        return cmd->u.line.blend;

      case FGFX_CMD_LINE_STYLED:
        return cmd->u.line_styled.blend;

      case FGFX_CMD_GRADIENT_RECT:
        return cmd->u.gradient_rect.blend;

      case FGFX_CMD_BLIT:
        return cmd->u.blit.blend;

      case FGFX_CMD_BLIT_AFFINE:
        return cmd->u.blit_affine.blend;

      case FGFX_CMD_MASK_BLEND:
        return cmd->u.mask_blend.blend;

      case FGFX_CMD_FILL_PATH:
        return cmd->u.fill_path.blend;

      case FGFX_CMD_STROKE_PATH:
        return cmd->u.stroke_path.blend;

      case FGFX_CMD_STROKE_PATH_STYLED:
        return cmd->u.stroke_path_styled.blend;

      case FGFX_CMD_DRAW_VERTICES:
        return cmd->u.draw_vertices.state.blend;

      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.state.blend;

      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.state.blend;

      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.state.blend;

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.state.blend;

      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.state.blend;

      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.state.blend;

      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.state.blend;

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.state.blend;

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.state.blend;

      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.state.blend;

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.state.blend;

      case FGFX_CMD_CLEAR:
      default:
        return FGFX_BLEND_REPLACE;
    }
}

#define FGFX_HASH_OFFSET UINT64_C(14695981039346656037)
#define FGFX_HASH_PRIME  UINT64_C(1099511628211)

static uint64_t fgfx_hash_byte(uint64_t hash, uint8_t value)
{
  return (hash ^ value) * FGFX_HASH_PRIME;
}

static uint64_t fgfx_hash_u32(uint64_t hash, uint32_t value)
{
  hash = fgfx_hash_byte(hash, (uint8_t)(value & 0xffu));
  hash = fgfx_hash_byte(hash, (uint8_t)((value >> 8) & 0xffu));
  hash = fgfx_hash_byte(hash, (uint8_t)((value >> 16) & 0xffu));
  return fgfx_hash_byte(hash, (uint8_t)((value >> 24) & 0xffu));
}

static uint64_t fgfx_hash_u64(uint64_t hash, uint64_t value)
{
  hash = fgfx_hash_u32(hash, (uint32_t)value);
  return fgfx_hash_u32(hash, (uint32_t)(value >> 32));
}

static uint64_t fgfx_hash_i32(uint64_t hash, int32_t value)
{
  return fgfx_hash_u32(hash, (uint32_t)value);
}

static uint64_t fgfx_hash_bool(uint64_t hash, bool value)
{
  return fgfx_hash_byte(hash, value ? 1u : 0u);
}

static uint64_t fgfx_hash_ptr(uint64_t hash, const void *ptr)
{
  uintptr_t value = (uintptr_t)ptr;

  hash = fgfx_hash_u32(hash, (uint32_t)value);
  if (sizeof(uintptr_t) > sizeof(uint32_t))
    {
      hash = fgfx_hash_u32(hash, (uint32_t)(value >> 32));
    }

  return hash;
}

static uint64_t fgfx_hash_color(uint64_t hash, fgfx_color_t color)
{
  hash = fgfx_hash_byte(hash, color.r);
  hash = fgfx_hash_byte(hash, color.g);
  hash = fgfx_hash_byte(hash, color.b);
  return fgfx_hash_byte(hash, color.a);
}

static uint64_t fgfx_hash_rect(uint64_t hash, fgfx_rect_t rect)
{
  hash = fgfx_hash_i32(hash, rect.x);
  hash = fgfx_hash_i32(hash, rect.y);
  hash = fgfx_hash_i32(hash, rect.w);
  return fgfx_hash_i32(hash, rect.h);
}

static uint64_t fgfx_hash_points(uint64_t hash,
                                 const fgfx_point_t *points,
                                 size_t point_count)
{
  size_t i;

  hash = fgfx_hash_u32(hash, (uint32_t)point_count);
  hash = fgfx_hash_ptr(hash, points);
  if (points == NULL)
    {
      return hash;
    }

  for (i = 0; i < point_count; i++)
    {
      hash = fgfx_hash_i32(hash, points[i].x);
      hash = fgfx_hash_i32(hash, points[i].y);
    }

  return hash;
}

static fgfx_fallback_cache_hint_t
fgfx_command_cache_hint(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return FGFX_FALLBACK_CACHE_NONE;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        return FGFX_FALLBACK_CACHE_STATIC_COMMAND;

      case FGFX_CMD_MASK_BLEND:
      case FGFX_CMD_BLIT_AFFINE:
        return FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT;

      default:
        return FGFX_FALLBACK_CACHE_NONE;
    }
}

static uint64_t fgfx_command_cache_key(const fgfx_command_t *cmd,
                                       fgfx_rect_t bounds)
{
  uint64_t hash = FGFX_HASH_OFFSET;

  if (cmd == NULL)
    {
      return 0;
    }

  hash = fgfx_hash_u32(hash, (uint32_t)cmd->kind);
  hash = fgfx_hash_rect(hash, bounds);
  hash = fgfx_hash_u32(hash, (uint32_t)fgfx_command_blend(cmd));

  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
        hash = fgfx_hash_rect(hash, cmd->u.gradient_rect.rect);
        hash = fgfx_hash_color(hash, cmd->u.gradient_rect.c0);
        hash = fgfx_hash_color(hash, cmd->u.gradient_rect.c1);
        hash = fgfx_hash_bool(hash, cmd->u.gradient_rect.vertical);
        break;

      case FGFX_CMD_MASK_BLEND:
        if (cmd->u.mask_blend.mask != NULL)
          {
            const fgfx_surface_t *mask = cmd->u.mask_blend.mask;

            if (fgfx_surface_has_resource_identity(mask))
              {
                hash = fgfx_hash_u64(hash, mask->resource_id);
                hash = fgfx_hash_u64(hash, mask->generation);
              }
            else
              {
                hash = fgfx_hash_ptr(hash, mask);
              }

            hash = fgfx_hash_u32(hash, mask->width);
            hash = fgfx_hash_u32(hash, mask->height);
            hash = fgfx_hash_u32(hash, mask->stride);
            hash = fgfx_hash_u32(hash, (uint32_t)mask->format);
          }
        hash = fgfx_hash_rect(hash, cmd->u.mask_blend.mask_rect);
        hash = fgfx_hash_rect(hash, cmd->u.mask_blend.dst_rect);
        hash = fgfx_hash_color(hash, cmd->u.mask_blend.color);
        break;

      case FGFX_CMD_BLIT_AFFINE:
        if (cmd->u.blit_affine.src != NULL)
          {
            const fgfx_surface_t *src = cmd->u.blit_affine.src;

            if (fgfx_surface_has_resource_identity(src))
              {
                hash = fgfx_hash_u64(hash, src->resource_id);
                hash = fgfx_hash_u64(hash, src->generation);
              }
            else
              {
                hash = fgfx_hash_ptr(hash, src);
              }

            hash = fgfx_hash_u32(hash, src->width);
            hash = fgfx_hash_u32(hash, src->height);
            hash = fgfx_hash_u32(hash, src->stride);
            hash = fgfx_hash_u32(hash, (uint32_t)src->format);
          }

        hash = fgfx_hash_rect(hash, cmd->u.blit_affine.src_rect);
        hash = fgfx_hash_rect(hash, cmd->u.blit_affine.dst_bounds);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m00);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m01);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m02);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m10);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m11);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m12);
        hash = fgfx_hash_u32(hash, (uint32_t)cmd->u.blit_affine.filter);
        hash = fgfx_hash_u32(hash, (uint32_t)cmd->u.blit_affine.alpha_mode);
        break;

      case FGFX_CMD_FILL_PATH:
        hash = fgfx_hash_points(hash, cmd->u.fill_path.points,
                                cmd->u.fill_path.point_count);
        hash = fgfx_hash_color(hash, cmd->u.fill_path.color);
        break;

      case FGFX_CMD_STROKE_PATH:
        hash = fgfx_hash_points(hash, cmd->u.stroke_path.points,
                                cmd->u.stroke_path.point_count);
        hash = fgfx_hash_bool(hash, cmd->u.stroke_path.closed);
        hash = fgfx_hash_color(hash, cmd->u.stroke_path.color);
        break;

      default:
        break;
    }

  return hash == 0 ? 1 : hash;
}

static bool fgfx_command_cache_key_stable(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        return true;

      case FGFX_CMD_MASK_BLEND:
        return fgfx_surface_has_resource_identity(cmd->u.mask_blend.mask);

      case FGFX_CMD_BLIT_AFFINE:
        return fgfx_surface_has_resource_identity(cmd->u.blit_affine.src);

      default:
        return false;
    }
}

static uint64_t fgfx_command_dependent_resource_id(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return 0;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_MASK_BLEND:
        if (fgfx_surface_has_resource_identity(cmd->u.mask_blend.mask))
          {
            return cmd->u.mask_blend.mask->resource_id;
          }
        break;

      case FGFX_CMD_BLIT_AFFINE:
        if (fgfx_surface_has_resource_identity(cmd->u.blit_affine.src))
          {
            return cmd->u.blit_affine.src->resource_id;
          }
        break;

      default:
        break;
    }

  return 0;
}

static uint32_t fgfx_pass_next_native(const fgfx_render_pass_plan_t *passes,
                                      uint32_t pass_index)
{
  size_t i;

  if (passes == NULL)
    {
      return pass_index;
    }

  for (i = (size_t)pass_index + 1; i < passes->count; i++)
    {
      if (passes->passes[i].kind == FGFX_RENDER_PASS_NATIVE)
        {
          return (uint32_t)i;
        }
    }

  return pass_index;
}

static void fgfx_downgrade_fallback_pass(fgfx_render_pass_t *pass,
                                         const fgfx_surface_t *target)
{
  if (pass == NULL)
    {
      return;
    }

  pass->fallback = FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
  pass->cost = fgfx_estimate_pass_cost(pass->outcome, pass->op_count,
                                       pass->bounds, target,
                                       pass->barrier_count,
                                       pass->fallback);
}

static void fgfx_build_virtual_fallbacks(fgfx_frame_plan_t *plan,
                                         const fgfx_display_list_t *list,
                                         const fgfx_surface_t *target)
{
  const fgfx_command_t *commands;
  size_t i;

  if (plan == NULL || list == NULL || target == NULL ||
      plan->passes == NULL ||
      plan->fallback_surfaces == NULL || plan->composites == NULL)
    {
      return;
    }

  fgfx_fallback_surface_plan_clear(plan->fallback_surfaces);
  fgfx_composite_plan_clear(plan->composites);
  commands = (const fgfx_command_t *)list->commands;

  for (i = 0; i < plan->passes->count; i++)
    {
      fgfx_render_pass_t *pass = &plan->passes->passes[i];
      const fgfx_command_t *cmd = pass->first_op < list->count ?
                                  &commands[pass->first_op] : NULL;
      fgfx_fallback_surface_t surface;
      fgfx_composite_t composite;
      fgfx_rect_t bounds;
      uint32_t stride;
      uint32_t surface_id;

      if (pass->fallback != FGFX_FALLBACK_INDEPENDENT_PRERENDER)
        {
          continue;
        }

      if (plan->fallback_surfaces->surfaces == NULL ||
          plan->composites->composites == NULL ||
          plan->fallback_surfaces->count >=
          plan->fallback_surfaces->capacity ||
          plan->composites->count >= plan->composites->capacity)
        {
          plan->fallback_surfaces->overflow = true;
          plan->composites->overflow = true;
          fgfx_downgrade_fallback_pass(pass, target);
          continue;
        }

      bounds = fgfx_rect_normalize(pass->bounds);
      stride = (uint32_t)bounds.w * fgfx_surface_bytes_per_pixel(target);
      surface_id = (uint32_t)plan->fallback_surfaces->count;

      memset(&surface, 0, sizeof(surface));
      surface.id = surface_id;
      surface.bounds = bounds;
      surface.format = target->format;
      surface.stride = stride;
      surface.estimated_bytes = stride * (uint32_t)bounds.h;
      surface.producer_pass_index = (uint32_t)i;
      surface.composite_pass_index = fgfx_pass_next_native(plan->passes,
                                                           (uint32_t)i);
      surface.cache_hint = fgfx_command_cache_hint(cmd);
      surface.cache_key = fgfx_command_cache_key(cmd, bounds);
      surface.cache_key_stable = fgfx_command_cache_key_stable(cmd);
      surface.dependent_resource_id =
        fgfx_command_dependent_resource_id(cmd);

      memset(&composite, 0, sizeof(composite));
      composite.source_surface_id = surface_id;
      composite.target_bounds = bounds;
      composite.blend = fgfx_command_blend(cmd);
      composite.insert_after_op = pass->first_op + pass->op_count - 1u;
      composite.eligible_backend = FGFX_PLAN_BACKEND_NATIVE;

      plan->fallback_surfaces->surfaces[
        plan->fallback_surfaces->count++] = surface;
      plan->composites->composites[plan->composites->count++] = composite;
    }
}

static void fgfx_frame_plan_count_fallbacks(fgfx_frame_plan_t *plan)
{
  size_t i;

  if (plan == NULL || plan->passes == NULL)
    {
      return;
    }

  for (i = 0; i < plan->passes->count; i++)
    {
      switch (plan->passes->passes[i].fallback)
        {
          case FGFX_FALLBACK_INDEPENDENT_PRERENDER:
            plan->stats.fallback_independent++;
            break;

          case FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE:
            plan->stats.fallback_ordered_direct++;
            break;

          case FGFX_FALLBACK_READBACK_REQUIRED:
            plan->stats.fallback_readback++;
            break;

          case FGFX_FALLBACK_NONE:
          default:
            break;
        }
    }
}

static void fgfx_frame_plan_count_fallback_cache(fgfx_frame_plan_t *plan)
{
  size_t i;

  if (plan == NULL || plan->fallback_surfaces == NULL)
    {
      return;
    }

  for (i = 0; i < plan->fallback_surfaces->count; i++)
    {
      switch (plan->fallback_surfaces->surfaces[i].cache_hint)
        {
          case FGFX_FALLBACK_CACHE_STATIC_COMMAND:
            if (plan->fallback_surfaces->surfaces[i].cache_key_stable)
              {
                plan->stats.cacheable_fallback_count++;
              }
            break;

          case FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT:
            plan->stats.resource_dependent_fallback_count++;
            if (plan->fallback_surfaces->surfaces[i].cache_key_stable)
              {
                plan->stats.cacheable_fallback_count++;
              }
            break;

          case FGFX_FALLBACK_CACHE_NONE:
          default:
            break;
        }
    }
}

void fgfx_frame_plan_init(fgfx_frame_plan_t *plan,
                          fgfx_region_t *dirty,
                          fgfx_region_t *tiles,
                          fgfx_barrier_plan_t *barriers)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->dirty = dirty;
  plan->tiles = tiles;
  plan->barriers = barriers;
  plan->backend_kind = FGFX_PLAN_BACKEND_SOFT;
}

fgfx_status_t fgfx_frame_plan_build(fgfx_frame_plan_t *plan,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_backend_t *backend,
                                    const fgfx_tile_policy_t *policy)
{
  const fgfx_command_t *commands;
  const fgfx_backend_t *actual_backend;
  fgfx_plan_backend_t base_backend_kind;
  fgfx_caps_t soft_caps;
  fgfx_surface_t planned_surface;
  fgfx_planner_state_t state;
  fgfx_planner_state_t state_stack[FGFX_STATE_STACK_MAX];
  size_t state_depth = 0;
  uint32_t draw_op_count = 0;
  fgfx_status_t status;
  size_t i;

  if (plan == NULL || list == NULL || target == NULL ||
      plan->dirty == NULL || plan->tiles == NULL || plan->barriers == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  actual_backend = backend == NULL ? fgfx_soft_backend() : backend;
  if (actual_backend == NULL || actual_backend->get_caps == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(&plan->stats, 0, sizeof(plan->stats));
  memset(&plan->cost, 0, sizeof(plan->cost));
  memset(&plan->outcomes, 0, sizeof(plan->outcomes));
  plan->caps = actual_backend->get_caps(actual_backend);
  base_backend_kind = actual_backend == fgfx_soft_backend() ?
                      FGFX_PLAN_BACKEND_SOFT : FGFX_PLAN_BACKEND_NATIVE;
  plan->backend_kind = base_backend_kind;

  status = fgfx_display_list_analyze(list, target, policy, plan->dirty,
                                     plan->tiles);
  if (status != FGFX_OK)
    {
      return status;
    }

  if (plan->passes != NULL)
    {
      status = fgfx_build_render_passes(plan, list, target, base_backend_kind);
      if (status != FGFX_OK)
        {
          return status;
        }
    }
  else
    {
      fgfx_barrier_plan_clear(plan->barriers);
      planned_surface = *target;
      status = fgfx_surface_prepare(&planned_surface, FGFX_SURFACE_CPU_WRITE,
                                    plan->barriers);
      if (status != FGFX_OK)
        {
          return status;
        }

      plan->planned_surface_state = planned_surface.state;
    }

  commands = (const fgfx_command_t *)list->commands;
  for (i = 0; i < list->count; i++)
    {
      if (commands[i].kind == FGFX_CMD_BEGIN_LAYER)
        {
          plan->stats.layer_pass_count++;
          if (!plan->caps.layer)
            {
              plan->stats.layer_fallback_count++;
            }
        }

      if (!fgfx_cmd_is_state(&commands[i]))
        {
          draw_op_count++;
        }
    }

  plan->stats.op_count = draw_op_count;
  plan->stats.submit_count = draw_op_count == 0 ? 0u : 1u;
  plan->stats.barrier_count = (uint32_t)plan->barriers->count;
  plan->stats.pass_count = plan->passes == NULL ? 0u :
                           (uint32_t)plan->passes->count;
  plan->stats.dirty_overflow = plan->dirty->overflow;
  plan->stats.tile_overflow = plan->tiles->overflow;
  plan->stats.barrier_overflow = plan->barriers->overflow;
  plan->stats.pass_overflow = plan->passes != NULL &&
                              plan->passes->overflow;
  fgfx_build_virtual_fallbacks(plan, list, target);
  plan->stats.fallback_surface_count = plan->fallback_surfaces == NULL ? 0u :
      (uint32_t)plan->fallback_surfaces->count;
  plan->stats.synthetic_composite_count = plan->composites == NULL ? 0u :
      (uint32_t)plan->composites->count;
  plan->stats.fallback_surface_overflow = plan->fallback_surfaces != NULL &&
      plan->fallback_surfaces->overflow;
  plan->stats.synthetic_composite_overflow = plan->composites != NULL &&
      plan->composites->overflow;
  fgfx_frame_plan_count_fallbacks(plan);
  fgfx_frame_plan_count_fallback_cache(plan);

  soft_caps = fgfx_soft_backend()->get_caps(fgfx_soft_backend());
  fgfx_planner_state_init(&state, target);
  for (i = 0; i < list->count; i++)
    {
      bool backend_supported;
      bool soft_supported;

      if (fgfx_cmd_is_state(&commands[i]))
        {
          status = fgfx_planner_state_apply(&commands[i], target, &state,
                                            state_stack, &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      backend_supported =
        fgfx_command_supported_by_caps_state(&commands[i], &plan->caps,
                                             &state, target);
      soft_supported =
        fgfx_command_supported_by_caps_state(&commands[i], &soft_caps,
                                             &state, target);

      if (backend_supported && base_backend_kind == FGFX_PLAN_BACKEND_NATIVE)
        {
          plan->outcomes.native_hardware++;
          plan->stats.native_ops++;
        }
      else if (backend_supported &&
               base_backend_kind == FGFX_PLAN_BACKEND_SOFT)
        {
          plan->outcomes.software_op++;
          plan->stats.soft_ops++;
        }
      else if (!backend_supported && soft_supported)
        {
          plan->outcomes.software_fallback++;
          plan->stats.soft_ops++;
        }
      else
        {
          plan->outcomes.unsupported++;
          plan->stats.unsupported_ops++;
        }
    }

  if (plan->outcomes.software_fallback > 0 &&
      plan->stats.soft_ops > 0 && plan->stats.native_ops > 0)
    {
      plan->backend_kind = FGFX_PLAN_BACKEND_MIXED;
    }

  if (actual_backend->estimate != NULL)
    {
      status = actual_backend->estimate(actual_backend, list, target, plan,
                                        &plan->cost);
    }
  else
    {
      status = fgfx_default_estimate(list, target, plan, &plan->cost);
    }

  if (status != FGFX_OK)
    {
      return status;
    }

  plan->stats.submit_count = plan->cost.submit_count;
  plan->stats.barrier_count = plan->cost.barrier_count;
  plan->stats.estimated_submit_count = plan->cost.submit_count;
  plan->stats.estimated_barrier_count = plan->cost.barrier_count;

  return FGFX_OK;
}
