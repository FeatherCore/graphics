#include "fgfx_internal.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

fgfx_transform2d_t fgfx_transform2d_identity(void)
{
  fgfx_transform2d_t t;

  t.m00 = 1 << 16;
  t.m01 = 0;
  t.m02 = 0;
  t.m10 = 0;
  t.m11 = 1 << 16;
  t.m12 = 0;
  return t;
}

static void fgfx_matrix4_identity(float out[16])
{
  size_t i;

  for (i = 0; i < 16; i++)
    {
      out[i] = 0.0f;
    }

  out[0] = 1.0f;
  out[5] = 1.0f;
  out[10] = 1.0f;
  out[15] = 1.0f;
}

static void fgfx_matrix3_identity(float out[9])
{
  size_t i;

  for (i = 0; i < 9; i++)
    {
      out[i] = 0.0f;
    }

  out[0] = 1.0f;
  out[4] = 1.0f;
  out[8] = 1.0f;
}

static bool fgfx_float_array_finite(const float *values, size_t count)
{
  size_t i;

  if (values == NULL)
    {
      return false;
    }

  for (i = 0; i < count; i++)
    {
      if (!isfinite(values[i]))
        {
          return false;
        }
    }

  return true;
}

static void fgfx_matrix4_multiply(const float a[16], const float b[16],
                                  float out[16])
{
  float tmp[16];
  size_t row;
  size_t col;
  size_t k;

  for (col = 0; col < 4; col++)
    {
      for (row = 0; row < 4; row++)
        {
          float v = 0.0f;
          for (k = 0; k < 4; k++)
            {
              v += a[k * 4 + row] * b[col * 4 + k];
            }

          tmp[col * 4 + row] = v;
        }
    }

  memcpy(out, tmp, sizeof(tmp));
}

static bool fgfx_matrix3_inverse_transpose_from_model(const float model[16],
                                                      float out[9])
{
  float a00 = model[0];
  float a01 = model[4];
  float a02 = model[8];
  float a10 = model[1];
  float a11 = model[5];
  float a12 = model[9];
  float a20 = model[2];
  float a21 = model[6];
  float a22 = model[10];
  float c00 = a11 * a22 - a12 * a21;
  float c01 = -(a10 * a22 - a12 * a20);
  float c02 = a10 * a21 - a11 * a20;
  float c10 = -(a01 * a22 - a02 * a21);
  float c11 = a00 * a22 - a02 * a20;
  float c12 = -(a00 * a21 - a01 * a20);
  float c20 = a01 * a12 - a02 * a11;
  float c21 = -(a00 * a12 - a02 * a10);
  float c22 = a00 * a11 - a01 * a10;
  float det = a00 * c00 + a01 * c01 + a02 * c02;
  float inv_det;

  if (fabsf(det) <= 0.000001f)
    {
      return false;
    }

  inv_det = 1.0f / det;
  out[0] = c00 * inv_det;
  out[1] = c10 * inv_det;
  out[2] = c20 * inv_det;
  out[3] = c01 * inv_det;
  out[4] = c11 * inv_det;
  out[5] = c21 * inv_det;
  out[6] = c02 * inv_det;
  out[7] = c12 * inv_det;
  out[8] = c22 * inv_det;
  return true;
}

static void fgfx_transform3d_compose_mvp(const fgfx_transform3d_t *transform,
                                         float out[16])
{
  float view_model[16];

  fgfx_matrix4_multiply(transform->view, transform->model, view_model);
  fgfx_matrix4_multiply(transform->projection, view_model, out);
}

fgfx_transform3d_t fgfx_transform3d_identity(void)
{
  fgfx_transform3d_t transform;

  fgfx_matrix4_identity(transform.model);
  fgfx_matrix4_identity(transform.view);
  fgfx_matrix4_identity(transform.projection);
  fgfx_matrix3_identity(transform.normal_matrix);
  transform.has_normal_matrix = false;
  return transform;
}

bool fgfx_transform3d_validate(const fgfx_transform3d_t *transform)
{
  if (transform == NULL)
    {
      return false;
    }

  return fgfx_float_array_finite(transform->model, 16) &&
         fgfx_float_array_finite(transform->view, 16) &&
         fgfx_float_array_finite(transform->projection, 16) &&
         (!transform->has_normal_matrix ||
          fgfx_float_array_finite(transform->normal_matrix, 9));
}

fgfx_transform2d_t fgfx_transform2d_multiply(fgfx_transform2d_t a,
                                             fgfx_transform2d_t b)
{
  fgfx_transform2d_t out;

  out.m00 = (int32_t)((((int64_t)a.m00 * b.m00) +
                       ((int64_t)a.m01 * b.m10)) >> 16);
  out.m01 = (int32_t)((((int64_t)a.m00 * b.m01) +
                       ((int64_t)a.m01 * b.m11)) >> 16);
  out.m02 = (int32_t)((((int64_t)a.m00 * b.m02) +
                       ((int64_t)a.m01 * b.m12)) >> 16) + a.m02;
  out.m10 = (int32_t)((((int64_t)a.m10 * b.m00) +
                       ((int64_t)a.m11 * b.m10)) >> 16);
  out.m11 = (int32_t)((((int64_t)a.m10 * b.m01) +
                       ((int64_t)a.m11 * b.m11)) >> 16);
  out.m12 = (int32_t)((((int64_t)a.m10 * b.m02) +
                       ((int64_t)a.m11 * b.m12)) >> 16) + a.m12;
  return out;
}

bool fgfx_transform2d_invert(fgfx_transform2d_t transform,
                             fgfx_transform2d_t *inverse)
{
  int64_t det;
  fgfx_transform2d_t out;

  if (inverse == NULL)
    {
      return false;
    }

  det = (int64_t)transform.m00 * transform.m11 -
        (int64_t)transform.m01 * transform.m10;
  if (det == 0)
    {
      memset(inverse, 0, sizeof(*inverse));
      return false;
    }

  out.m00 = (int32_t)(((int64_t)transform.m11 << 32) / det);
  out.m01 = (int32_t)(-(((int64_t)transform.m01 << 32) / det));
  out.m10 = (int32_t)(-(((int64_t)transform.m10 << 32) / det));
  out.m11 = (int32_t)(((int64_t)transform.m00 << 32) / det);
  out.m02 = (int32_t)-(((((int64_t)out.m00 * transform.m02) +
                         ((int64_t)out.m01 * transform.m12)) >> 16));
  out.m12 = (int32_t)-(((((int64_t)out.m10 * transform.m02) +
                         ((int64_t)out.m11 * transform.m12)) >> 16));
  *inverse = out;
  return true;
}

static int64_t fgfx_transform2d_apply_x(fgfx_transform2d_t transform,
                                        int64_t x, int64_t y)
{
  return (((int64_t)transform.m00 * x) >> 16) +
         (((int64_t)transform.m01 * y) >> 16) + transform.m02;
}

static int64_t fgfx_transform2d_apply_y(fgfx_transform2d_t transform,
                                        int64_t x, int64_t y)
{
  return (((int64_t)transform.m10 * x) >> 16) +
         (((int64_t)transform.m11 * y) >> 16) + transform.m12;
}

static int32_t fgfx_floor_fixed_i32(int64_t value)
{
  int64_t out = value >> 16;

  if (out < INT32_MIN)
    {
      return INT32_MIN;
    }

  if (out > INT32_MAX)
    {
      return INT32_MAX;
    }

  return (int32_t)out;
}

static int32_t fgfx_ceil_fixed_i32(int64_t value)
{
  return fgfx_floor_fixed_i32(value + 0xffff);
}

fgfx_rect_t fgfx_transform2d_rect_bounds(fgfx_transform2d_t transform,
                                         fgfx_rect_t rect)
{
  int64_t xs[4];
  int64_t ys[4];
  int64_t x0 = (int64_t)rect.x << 16;
  int64_t y0 = (int64_t)rect.y << 16;
  int64_t x1 = (int64_t)(rect.x + rect.w) << 16;
  int64_t y1 = (int64_t)(rect.y + rect.h) << 16;
  int64_t min_x;
  int64_t min_y;
  int64_t max_x;
  int64_t max_y;
  fgfx_rect_t out;
  int i;

  if (rect.w <= 0 || rect.h <= 0)
    {
      return (fgfx_rect_t){0, 0, 0, 0};
    }

  xs[0] = fgfx_transform2d_apply_x(transform, x0, y0);
  ys[0] = fgfx_transform2d_apply_y(transform, x0, y0);
  xs[1] = fgfx_transform2d_apply_x(transform, x1, y0);
  ys[1] = fgfx_transform2d_apply_y(transform, x1, y0);
  xs[2] = fgfx_transform2d_apply_x(transform, x0, y1);
  ys[2] = fgfx_transform2d_apply_y(transform, x0, y1);
  xs[3] = fgfx_transform2d_apply_x(transform, x1, y1);
  ys[3] = fgfx_transform2d_apply_y(transform, x1, y1);

  min_x = max_x = xs[0];
  min_y = max_y = ys[0];
  for (i = 1; i < 4; i++)
    {
      if (xs[i] < min_x) min_x = xs[i];
      if (xs[i] > max_x) max_x = xs[i];
      if (ys[i] < min_y) min_y = ys[i];
      if (ys[i] > max_y) max_y = ys[i];
    }

  out.x = fgfx_floor_fixed_i32(min_x);
  out.y = fgfx_floor_fixed_i32(min_y);
  out.w = fgfx_ceil_fixed_i32(max_x) - out.x;
  out.h = fgfx_ceil_fixed_i32(max_y) - out.y;
  return out;
}

fgfx_2d_state_t fgfx_2d_state_default(void)
{
  fgfx_2d_state_t state;

  state.clip = (fgfx_rect_t){0, 0, INT32_MAX, INT32_MAX};
  state.transform = fgfx_transform2d_identity();
  state.opacity = 255;
  return state;
}

fgfx_3d_state_t fgfx_3d_state_default(void)
{
  fgfx_3d_state_t state;

  memset(&state, 0, sizeof(state));
  state.cull = FGFX_CULL_NONE;
  state.depth_func = FGFX_DEPTH_ALWAYS;
  state.depth_write = false;
  state.blend = FGFX_BLEND_REPLACE;
  state.color_write_mask = FGFX_COLOR_WRITE_ALL;
  state.stencil.enabled = false;
  state.stencil.func = FGFX_COMPARE_ALWAYS;
  state.stencil.reference = 0;
  state.stencil.read_mask = 0xff;
  state.stencil.write_mask = 0xff;
  state.stencil.fail_op = FGFX_STENCIL_KEEP;
  state.stencil.depth_fail_op = FGFX_STENCIL_KEEP;
  state.stencil.pass_op = FGFX_STENCIL_KEEP;
  state.viewport = (fgfx_viewport_t){0, 0, 0, 0};
  state.depth_min = 0.0f;
  state.depth_max = 1.0f;
  state.sampler.filter = FGFX_FILTER_BILINEAR;
  state.sampler.wrap_u = FGFX_TEXTURE_WRAP_CLAMP;
  state.sampler.wrap_v = FGFX_TEXTURE_WRAP_CLAMP;
  state.depth_clip_mode = FGFX_DEPTH_CLIP_MODE_CANONICAL;
  state.depth_clip = false;
  state.ambient_light = (fgfx_color_t){0, 0, 0, 255};
  state.light_count = 0;
  return state;
}

fgfx_status_t fgfx_display_list_init(fgfx_display_list_t *list,
                                     size_t initial_capacity)
{
  if (list == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(list, 0, sizeof(*list));

  if (initial_capacity == 0)
    {
      return FGFX_OK;
    }

  list->commands = calloc(initial_capacity, sizeof(fgfx_command_t));
  if (list->commands == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  list->capacity = initial_capacity;
  return FGFX_OK;
}

void fgfx_display_list_deinit(fgfx_display_list_t *list)
{
  if (list == NULL)
    {
      return;
    }

  free(list->commands);
  memset(list, 0, sizeof(*list));
}

void fgfx_display_list_clear(fgfx_display_list_t *list)
{
  if (list != NULL)
    {
      list->count = 0;
    }
}

size_t fgfx_display_list_count(const fgfx_display_list_t *list)
{
  return list == NULL ? 0 : list->count;
}

static fgfx_status_t fgfx_dl_state_depth(const fgfx_display_list_t *list,
                                         size_t *depth)
{
  const fgfx_command_t *commands;
  size_t d = 0;
  size_t i;

  if (list == NULL || depth == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  commands = (const fgfx_command_t *)list->commands;
  for (i = 0; i < list->count; i++)
    {
      if (commands[i].kind == FGFX_CMD_PUSH_STATE)
        {
          if (d >= FGFX_STATE_STACK_MAX)
            {
              return FGFX_ERR_OVERFLOW;
            }
          d++;
        }
      else if (commands[i].kind == FGFX_CMD_POP_STATE)
        {
          if (d == 0)
            {
              return FGFX_ERR_INVALID;
            }
          d--;
        }
    }

  *depth = d;
  return FGFX_OK;
}

static fgfx_status_t fgfx_dl_layer_depth(const fgfx_display_list_t *list,
                                         size_t *depth)
{
  const fgfx_command_t *commands;
  size_t d = 0;
  size_t i;

  if (list == NULL || depth == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  commands = (const fgfx_command_t *)list->commands;
  for (i = 0; i < list->count; i++)
    {
      if (commands[i].kind == FGFX_CMD_BEGIN_LAYER)
        {
          if (d >= FGFX_LAYER_STACK_MAX)
            {
              return FGFX_ERR_OVERFLOW;
            }

          d++;
        }
      else if (commands[i].kind == FGFX_CMD_END_LAYER)
        {
          if (d == 0)
            {
              return FGFX_ERR_INVALID;
            }

          d--;
        }
    }

  *depth = d;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_push_state(fgfx_display_list_t *list)
{
  fgfx_command_t *cmd;
  size_t depth = 0;
  fgfx_status_t status = fgfx_dl_state_depth(list, &depth);

  if (status != FGFX_OK)
    {
      return status;
    }

  if (depth >= FGFX_STATE_STACK_MAX)
    {
      return FGFX_ERR_OVERFLOW;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_PUSH_STATE);
  return cmd == NULL ? FGFX_ERR_NOMEM : FGFX_OK;
}

fgfx_status_t fgfx_dl_pop_state(fgfx_display_list_t *list)
{
  fgfx_command_t *cmd;
  size_t depth = 0;
  fgfx_status_t status = fgfx_dl_state_depth(list, &depth);

  if (status != FGFX_OK)
    {
      return status;
    }

  if (depth == 0)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_POP_STATE);
  return cmd == NULL ? FGFX_ERR_NOMEM : FGFX_OK;
}

fgfx_status_t fgfx_dl_clip_rect(fgfx_display_list_t *list,
                                fgfx_rect_t rect)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_CLIP_RECT);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.clip_rect.rect = rect;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_set_transform(fgfx_display_list_t *list,
                                    fgfx_transform2d_t transform)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_SET_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.transform.transform = transform;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_concat_transform(fgfx_display_list_t *list,
                                       fgfx_transform2d_t transform)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_CONCAT_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.transform.transform = transform;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_reset_transform(fgfx_display_list_t *list)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_RESET_TRANSFORM);
  return cmd == NULL ? FGFX_ERR_NOMEM : FGFX_OK;
}

fgfx_status_t fgfx_dl_set_opacity(fgfx_display_list_t *list,
                                  uint8_t opacity)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_SET_OPACITY);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.set_opacity.opacity = opacity;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_begin_layer(fgfx_display_list_t *list,
                                  fgfx_rect_t bounds,
                                  uint8_t opacity,
                                  fgfx_blend_t blend)
{
  fgfx_command_t *cmd;
  size_t depth = 0;
  fgfx_status_t status = fgfx_dl_layer_depth(list, &depth);

  if (status != FGFX_OK)
    {
      return status;
    }

  if (depth >= FGFX_LAYER_STACK_MAX)
    {
      return FGFX_ERR_OVERFLOW;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_BEGIN_LAYER);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.begin_layer.bounds = bounds;
  cmd->u.begin_layer.opacity = opacity;
  cmd->u.begin_layer.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_end_layer(fgfx_display_list_t *list)
{
  fgfx_command_t *cmd;
  size_t depth = 0;
  fgfx_status_t status = fgfx_dl_layer_depth(list, &depth);

  if (status != FGFX_OK)
    {
      return status;
    }

  if (depth == 0)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_END_LAYER);
  return cmd == NULL ? FGFX_ERR_NOMEM : FGFX_OK;
}

fgfx_command_t *fgfx_dl_push(fgfx_display_list_t *list, fgfx_cmd_kind_t kind)
{
  fgfx_command_t *commands;
  size_t capacity;
  fgfx_command_t *cmd;

  if (list == NULL)
    {
      return NULL;
    }

  if (list->count == list->capacity)
    {
      capacity = list->capacity == 0 ? 16 : list->capacity * 2;
      commands = realloc(list->commands, capacity * sizeof(fgfx_command_t));
      if (commands == NULL)
        {
          return NULL;
        }

      list->commands = commands;
      list->capacity = capacity;
    }

  commands = (fgfx_command_t *)list->commands;
  cmd = &commands[list->count++];
  memset(cmd, 0, sizeof(*cmd));
  cmd->kind = kind;
  return cmd;
}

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

static fgfx_status_t fgfx_validate_3d_state(const fgfx_3d_state_t *state)
{
  if (state == NULL)
    {
      return FGFX_OK;
    }

  if (state->viewport.w < 0 || state->viewport.h < 0 ||
      state->depth_min > state->depth_max)
    {
      return FGFX_ERR_INVALID;
    }

  if (state->sampler.filter != FGFX_FILTER_NEAREST &&
      state->sampler.filter != FGFX_FILTER_BILINEAR)
    {
      return FGFX_ERR_INVALID;
    }

  if ((state->sampler.wrap_u != FGFX_TEXTURE_WRAP_CLAMP &&
       state->sampler.wrap_u != FGFX_TEXTURE_WRAP_REPEAT) ||
      (state->sampler.wrap_v != FGFX_TEXTURE_WRAP_CLAMP &&
       state->sampler.wrap_v != FGFX_TEXTURE_WRAP_REPEAT))
    {
      return FGFX_ERR_INVALID;
    }

  if (state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_CANONICAL &&
      state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_CLAMP &&
      state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_DISABLED)
    {
      return FGFX_ERR_INVALID;
    }

  if (state->light_count > FGFX_LIGHT_MAX)
    {
      return FGFX_ERR_INVALID;
    }

  for (size_t i = 0; i < state->light_count; i++)
    {
      const fgfx_light_t *light = &state->lights[i];
      if (light->type != FGFX_LIGHT_DIRECTIONAL &&
          light->type != FGFX_LIGHT_POINT)
        {
          return FGFX_ERR_INVALID;
        }

      if (light->type == FGFX_LIGHT_POINT && light->range <= 0.0f)
        {
          return FGFX_ERR_INVALID;
        }
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_validate_primitive(fgfx_primitive_t primitive)
{
  switch (primitive)
    {
      case FGFX_PRIMITIVE_POINTS:
      case FGFX_PRIMITIVE_LINES:
      case FGFX_PRIMITIVE_TRIANGLES:
      case FGFX_PRIMITIVE_TRIANGLE_STRIP:
        return FGFX_OK;
    }

  return FGFX_ERR_INVALID;
}

static bool fgfx_surface_is_valid_texture(const fgfx_surface_t *surface)
{
  uint32_t bpp;

  if (surface == NULL || surface->pixels == NULL ||
      surface->width == 0 || surface->height == 0)
    {
      return false;
    }

  switch (surface->format)
    {
      case FGFX_FORMAT_RGBA8888:
      case FGFX_FORMAT_ARGB8888:
        bpp = 4;
        break;
      case FGFX_FORMAT_RGB565:
        bpp = 2;
        break;
      case FGFX_FORMAT_A8:
        bpp = 1;
        break;
      default:
        return false;
    }

  return surface->stride >= surface->width * bpp;
}

static fgfx_status_t fgfx_validate_texture(const fgfx_texture_t *texture)
{
  return texture != NULL && fgfx_surface_is_valid_texture(texture->surface) ?
         FGFX_OK : FGFX_ERR_INVALID;
}

static fgfx_status_t fgfx_validate_sampler(
                                      const fgfx_sampler_state_t *sampler)
{
  if (sampler == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (sampler->filter != FGFX_FILTER_NEAREST &&
      sampler->filter != FGFX_FILTER_BILINEAR)
    {
      return FGFX_ERR_INVALID;
    }

  if ((sampler->wrap_u != FGFX_TEXTURE_WRAP_CLAMP &&
       sampler->wrap_u != FGFX_TEXTURE_WRAP_REPEAT) ||
      (sampler->wrap_v != FGFX_TEXTURE_WRAP_CLAMP &&
       sampler->wrap_v != FGFX_TEXTURE_WRAP_REPEAT))
    {
      return FGFX_ERR_INVALID;
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_validate_material(
                                      const fgfx_material_t *material)
{
  if (material == NULL ||
      fgfx_validate_sampler(&material->sampler) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  switch (material->mode)
    {
      case FGFX_MATERIAL_VERTEX_COLOR:
      case FGFX_MATERIAL_SOLID_COLOR:
        break;
      case FGFX_MATERIAL_TEXTURED:
      case FGFX_MATERIAL_TEXTURED_VERTEX_COLOR:
        if (fgfx_validate_texture(material->texture) != FGFX_OK)
          {
            return FGFX_ERR_INVALID;
          }
        break;
      default:
        return FGFX_ERR_INVALID;
    }

  if (material->shading != FGFX_MATERIAL_SHADING_UNLIT &&
      material->shading != FGFX_MATERIAL_SHADING_LAMBERT)
    {
      return FGFX_ERR_INVALID;
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_prepare_transform_for_material(
                                      fgfx_transform3d_t *out,
                                      const fgfx_transform3d_t *transform,
                                      const fgfx_material_t *material)
{
  if (!fgfx_transform3d_validate(transform))
    {
      return FGFX_ERR_INVALID;
    }

  *out = *transform;
  if (material != NULL &&
      material->shading == FGFX_MATERIAL_SHADING_LAMBERT &&
      !out->has_normal_matrix)
    {
      if (!fgfx_matrix3_inverse_transpose_from_model(out->model,
                                                     out->normal_matrix))
        {
          return FGFX_ERR_INVALID;
        }

      out->has_normal_matrix = true;
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_validate_mesh(const fgfx_mesh_t *mesh)
{
  const fgfx_index_buffer_t *indices;
  size_t i;

  if (mesh == NULL ||
      fgfx_validate_primitive(mesh->primitive) != FGFX_OK ||
      mesh->vertex_buffer.vertices == NULL ||
      mesh->vertex_buffer.vertex_count == 0)
    {
      return FGFX_ERR_INVALID;
    }

  indices = mesh->index_buffer;
  if (indices != NULL)
    {
      if (indices->indices == NULL || indices->index_count == 0 ||
          (indices->index_type != FGFX_INDEX_U16 &&
           indices->index_type != FGFX_INDEX_U32))
        {
          return FGFX_ERR_INVALID;
        }

      if (indices->index_type == FGFX_INDEX_U16)
        {
          const uint16_t *values = (const uint16_t *)indices->indices;
          for (i = 0; i < indices->index_count; i++)
            {
              if (values[i] >= mesh->vertex_buffer.vertex_count)
                {
                  return FGFX_ERR_INVALID;
                }
            }
        }
      else
        {
          const uint32_t *values = (const uint32_t *)indices->indices;
          for (i = 0; i < indices->index_count; i++)
            {
              if (values[i] >= mesh->vertex_buffer.vertex_count)
                {
                  return FGFX_ERR_INVALID;
                }
            }
        }
    }

  return FGFX_OK;
}

static size_t fgfx_vertex_format_size(fgfx_vertex_format_t format)
{
  switch (format)
    {
      case FGFX_VERTEX_FORMAT_FLOAT2:
        return sizeof(float) * 2u;
      case FGFX_VERTEX_FORMAT_FLOAT3:
        return sizeof(float) * 3u;
      case FGFX_VERTEX_FORMAT_FLOAT4:
        return sizeof(float) * 4u;
      case FGFX_VERTEX_FORMAT_U8X4_UNORM:
        return 4u;
    }

  return 0;
}

static fgfx_status_t fgfx_validate_vertex_array(
                                      const fgfx_vertex_array_t *array)
{
  bool has_position = false;
  size_t i;

  if (array == NULL ||
      fgfx_validate_primitive(array->primitive) != FGFX_OK ||
      array->streams == NULL || array->stream_count == 0 ||
      array->stream_count > FGFX_VERTEX_STREAM_MAX ||
      array->attributes == NULL || array->attribute_count == 0 ||
      array->attribute_count > FGFX_VERTEX_ATTRIBUTE_MAX ||
      array->vertex_count == 0)
    {
      return FGFX_ERR_INVALID;
    }

  for (i = 0; i < array->stream_count; i++)
    {
      if (array->streams[i].data == NULL || array->streams[i].stride == 0)
        {
          return FGFX_ERR_INVALID;
        }
    }

  for (i = 0; i < array->attribute_count; i++)
    {
      const fgfx_vertex_attribute_desc_t *attr = &array->attributes[i];
      size_t size = fgfx_vertex_format_size(attr->format);
      const fgfx_vertex_stream_t *stream;

      if (attr->stream_index >= array->stream_count || size == 0)
        {
          return FGFX_ERR_INVALID;
        }

      switch (attr->attribute)
        {
          case FGFX_VERTEX_ATTR_POSITION:
            if (attr->format != FGFX_VERTEX_FORMAT_FLOAT2 &&
                attr->format != FGFX_VERTEX_FORMAT_FLOAT3 &&
                attr->format != FGFX_VERTEX_FORMAT_FLOAT4)
              {
                return FGFX_ERR_INVALID;
              }
            has_position = true;
            break;

          case FGFX_VERTEX_ATTR_TEXCOORD0:
            if (attr->format != FGFX_VERTEX_FORMAT_FLOAT2)
              {
                return FGFX_ERR_INVALID;
              }
            break;

          case FGFX_VERTEX_ATTR_COLOR0:
            if (attr->format != FGFX_VERTEX_FORMAT_FLOAT4 &&
                attr->format != FGFX_VERTEX_FORMAT_U8X4_UNORM)
              {
                return FGFX_ERR_INVALID;
              }
            break;

          case FGFX_VERTEX_ATTR_NORMAL:
            if (attr->format != FGFX_VERTEX_FORMAT_FLOAT3)
              {
                return FGFX_ERR_INVALID;
              }
            break;

          default:
            return FGFX_ERR_INVALID;
        }

      stream = &array->streams[attr->stream_index];
      if ((size_t)attr->offset + size > stream->stride)
        {
          return FGFX_ERR_INVALID;
        }
    }

  if (!has_position)
    {
      return FGFX_ERR_INVALID;
    }

  if (array->index_buffer != NULL)
    {
      const fgfx_index_buffer_t *indices = array->index_buffer;
      if (indices->indices == NULL || indices->index_count == 0 ||
          (indices->index_type != FGFX_INDEX_U16 &&
           indices->index_type != FGFX_INDEX_U32))
        {
          return FGFX_ERR_INVALID;
        }

      if (indices->index_type == FGFX_INDEX_U16)
        {
          const uint16_t *values = (const uint16_t *)indices->indices;
          for (i = 0; i < indices->index_count; i++)
            {
              if (values[i] >= array->vertex_count)
                {
                  return FGFX_ERR_INVALID;
                }
            }
        }
      else
        {
          const uint32_t *values = (const uint32_t *)indices->indices;
          for (i = 0; i < indices->index_count; i++)
            {
              if (values[i] >= array->vertex_count)
                {
                  return FGFX_ERR_INVALID;
                }
            }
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

fgfx_status_t fgfx_dl_draw_vertices(fgfx_display_list_t *list,
                                    fgfx_primitive_t primitive,
                                    const fgfx_vertex_t *vertices,
                                    size_t vertex_count,
                                    const uint32_t *indices,
                                    size_t index_count,
                                    const fgfx_surface_t *texture,
                                    const float mvp[16],
                                    fgfx_cull_t cull,
                                    fgfx_depth_func_t depth_func,
                                    bool depth_write,
                                    fgfx_blend_t blend)
{
  fgfx_3d_state_t state = fgfx_3d_state_default();

  state.cull = cull;
  state.depth_func = depth_func;
  state.depth_write = depth_write;
  state.blend = blend;

  return fgfx_dl_draw_vertices_ex(list, primitive, vertices, vertex_count,
                                  indices, index_count, texture, mvp, &state);
}

fgfx_status_t fgfx_dl_draw_vertices_ex(fgfx_display_list_t *list,
                                       fgfx_primitive_t primitive,
                                       const fgfx_vertex_t *vertices,
                                       size_t vertex_count,
                                       const uint32_t *indices,
                                       size_t index_count,
                                       const fgfx_surface_t *texture,
                                       const float mvp[16],
                                       const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (vertices == NULL || vertex_count == 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (fgfx_validate_primitive(primitive) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  if (fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTICES);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertices.primitive = primitive;
  cmd->u.draw_vertices.vertices = vertices;
  cmd->u.draw_vertices.vertex_count = vertex_count;
  cmd->u.draw_vertices.indices = indices;
  cmd->u.draw_vertices.index_count = index_count;
  cmd->u.draw_vertices.texture = texture;
  memcpy(cmd->u.draw_vertices.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_vertices.state = state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertices_transform_ex(
                                       fgfx_display_list_t *list,
                                       fgfx_primitive_t primitive,
                                       const fgfx_vertex_t *vertices,
                                       size_t vertex_count,
                                       const uint32_t *indices,
                                       size_t index_count,
                                       const fgfx_surface_t *texture,
                                       const fgfx_transform3d_t *transform,
                                       const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (vertices == NULL || vertex_count == 0 ||
      fgfx_validate_primitive(primitive) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, NULL) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTICES_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertices_transform.primitive = primitive;
  cmd->u.draw_vertices_transform.vertices = vertices;
  cmd->u.draw_vertices_transform.vertex_count = vertex_count;
  cmd->u.draw_vertices_transform.indices = indices;
  cmd->u.draw_vertices_transform.index_count = index_count;
  cmd->u.draw_vertices_transform.texture = texture;
  cmd->u.draw_vertices_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(&prepared,
                               cmd->u.draw_vertices_transform.mvp);
  cmd->u.draw_vertices_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_mesh(fgfx_display_list_t *list,
                                const fgfx_mesh_t *mesh,
                                const fgfx_surface_t *texture,
                                const float mvp[16],
                                fgfx_cull_t cull,
                                fgfx_depth_func_t depth_func,
                                bool depth_write,
                                fgfx_blend_t blend)
{
  fgfx_3d_state_t state = fgfx_3d_state_default();

  state.cull = cull;
  state.depth_func = depth_func;
  state.depth_write = depth_write;
  state.blend = blend;

  return fgfx_dl_draw_mesh_ex(list, mesh, texture, mvp, &state);
}

fgfx_status_t fgfx_dl_draw_mesh_ex(fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_surface_t *texture,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (fgfx_validate_mesh(mesh) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_MESH);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_mesh.mesh = mesh;
  cmd->u.draw_mesh.texture = texture;
  memcpy(cmd->u.draw_mesh.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_mesh.state = state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_mesh_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_surface_t *texture,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (fgfx_validate_mesh(mesh) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, NULL) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_MESH_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_mesh_transform.mesh = mesh;
  cmd->u.draw_mesh_transform.texture = texture;
  cmd->u.draw_mesh_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(&prepared, cmd->u.draw_mesh_transform.mvp);
  cmd->u.draw_mesh_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertices_material(
                                   fgfx_display_list_t *list,
                                   fgfx_primitive_t primitive,
                                   const fgfx_vertex_t *vertices,
                                   size_t vertex_count,
                                   const uint32_t *indices,
                                   size_t index_count,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   fgfx_cull_t cull,
                                   fgfx_depth_func_t depth_func,
                                   bool depth_write,
                                   fgfx_blend_t blend)
{
  fgfx_3d_state_t state = fgfx_3d_state_default();

  state.cull = cull;
  state.depth_func = depth_func;
  state.depth_write = depth_write;
  state.blend = blend;

  return fgfx_dl_draw_vertices_material_ex(list, primitive, vertices,
                                           vertex_count, indices,
                                           index_count, material, mvp,
                                           &state);
}

fgfx_status_t fgfx_dl_draw_vertices_material_ex(
                                   fgfx_display_list_t *list,
                                   fgfx_primitive_t primitive,
                                   const fgfx_vertex_t *vertices,
                                   size_t vertex_count,
                                   const uint32_t *indices,
                                   size_t index_count,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (vertices == NULL || vertex_count == 0 ||
      fgfx_validate_primitive(primitive) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTICES_MATERIAL);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertices_material.primitive = primitive;
  cmd->u.draw_vertices_material.vertices = vertices;
  cmd->u.draw_vertices_material.vertex_count = vertex_count;
  cmd->u.draw_vertices_material.indices = indices;
  cmd->u.draw_vertices_material.index_count = index_count;
  cmd->u.draw_vertices_material.material = material;
  memcpy(cmd->u.draw_vertices_material.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_vertices_material.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertices_material_transform_ex(
                                   fgfx_display_list_t *list,
                                   fgfx_primitive_t primitive,
                                   const fgfx_vertex_t *vertices,
                                   size_t vertex_count,
                                   const uint32_t *indices,
                                   size_t index_count,
                                   const fgfx_material_t *material,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (vertices == NULL || vertex_count == 0 ||
      fgfx_validate_primitive(primitive) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, material) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertices_material_transform.primitive = primitive;
  cmd->u.draw_vertices_material_transform.vertices = vertices;
  cmd->u.draw_vertices_material_transform.vertex_count = vertex_count;
  cmd->u.draw_vertices_material_transform.indices = indices;
  cmd->u.draw_vertices_material_transform.index_count = index_count;
  cmd->u.draw_vertices_material_transform.material = material;
  cmd->u.draw_vertices_material_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(
      &prepared, cmd->u.draw_vertices_material_transform.mvp);
  cmd->u.draw_vertices_material_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_mesh_material(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   fgfx_cull_t cull,
                                   fgfx_depth_func_t depth_func,
                                   bool depth_write,
                                   fgfx_blend_t blend)
{
  fgfx_3d_state_t state = fgfx_3d_state_default();

  state.cull = cull;
  state.depth_func = depth_func;
  state.depth_write = depth_write;
  state.blend = blend;

  return fgfx_dl_draw_mesh_material_ex(list, mesh, material, mvp, &state);
}

fgfx_status_t fgfx_dl_draw_mesh_material_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (fgfx_validate_mesh(mesh) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_MESH_MATERIAL);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_mesh_material.mesh = mesh;
  cmd->u.draw_mesh_material.material = material;
  memcpy(cmd->u.draw_mesh_material.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_mesh_material.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_mesh_material_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_material_t *material,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (fgfx_validate_mesh(mesh) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, material) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_mesh_material_transform.mesh = mesh;
  cmd->u.draw_mesh_material_transform.material = material;
  cmd->u.draw_mesh_material_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(
      &prepared, cmd->u.draw_mesh_material_transform.mvp);
  cmd->u.draw_mesh_material_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertex_array_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_surface_t *texture,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (fgfx_validate_vertex_array(array) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTEX_ARRAY);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertex_array.array = array;
  cmd->u.draw_vertex_array.texture = texture;
  memcpy(cmd->u.draw_vertex_array.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_vertex_array.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertex_array_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_surface_t *texture,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (fgfx_validate_vertex_array(array) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, NULL) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertex_array_transform.array = array;
  cmd->u.draw_vertex_array_transform.texture = texture;
  cmd->u.draw_vertex_array_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(&prepared,
                               cmd->u.draw_vertex_array_transform.mvp);
  cmd->u.draw_vertex_array_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertex_array_material_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (fgfx_validate_vertex_array(array) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertex_array_material.array = array;
  cmd->u.draw_vertex_array_material.material = material;
  memcpy(cmd->u.draw_vertex_array_material.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_vertex_array_material.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertex_array_material_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_material_t *material,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (fgfx_validate_vertex_array(array) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, material) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertex_array_material_transform.array = array;
  cmd->u.draw_vertex_array_material_transform.material = material;
  cmd->u.draw_vertex_array_material_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(
      &prepared, cmd->u.draw_vertex_array_material_transform.mvp);
  cmd->u.draw_vertex_array_material_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}
