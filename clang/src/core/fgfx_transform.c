/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_display_list_internal.h"

#include <limits.h>
#include <math.h>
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

void fgfx_transform3d_compose_mvp(const fgfx_transform3d_t *transform,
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

fgfx_status_t fgfx_prepare_transform_for_material(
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

