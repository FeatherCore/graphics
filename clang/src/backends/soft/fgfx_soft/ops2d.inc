static void op_clear(fgfx_surface_t *target, fgfx_color_t color,
                     fgfx_diagnostics_t *diag)
{
  uint32_t x;
  uint32_t y;

  for (y = 0; y < target->height; y++)
    {
      for (x = 0; x < target->width; x++)
        {
          write_pixel_raw(target, (int32_t)x, (int32_t)y, color);
        }
    }

  if (target->depth != NULL)
    {
      for (y = 0; y < target->height; y++)
        {
          float *row = target->depth + y * target->depth_stride;
          for (x = 0; x < target->width; x++)
            {
              row[x] = 1.0f;
            }
        }
    }

  if (target->stencil != NULL)
    {
      for (y = 0; y < target->height; y++)
        {
          memset(target->stencil + y * target->stencil_stride, 0,
                 target->width);
        }
    }

  diag->pixels_touched += (uint64_t)target->width * target->height;
}

static void op_fill_rect(fgfx_surface_t *target, const soft_state_t *st,
                         fgfx_rect_t rect, fgfx_color_t color,
                         fgfx_blend_t blend, fgfx_diagnostics_t *diag)
{
  fgfx_rect_t dst;
  int32_t x;
  int32_t y;

  if (st != NULL && !st->invertible)
    {
      return;
    }

  dst = st == NULL ? rect : fgfx_transform2d_rect_bounds(st->state.transform,
                                                        rect);
  dst = clip_rect_state(dst, target, st);
  for (y = dst.y; y < dst.y + dst.h; y++)
    {
      for (x = dst.x; x < dst.x + dst.w; x++)
        {
          if (st != NULL)
            {
              int64_t lx = fixed_center_x(&st->inverse, x, y);
              int64_t ly = fixed_center_y(&st->inverse, x, y);
              if (!center_inside_rect(lx, ly, rect))
                {
                  continue;
                }
            }

          write_pixel_state(target, st, x, y, color, blend,
                            FGFX_ALPHA_STRAIGHT);
        }
    }

  diag->pixels_touched += (uint64_t)dst.w * (uint64_t)dst.h;
}

static void op_line(fgfx_surface_t *target, const soft_state_t *st,
                    int32_t x0, int32_t y0,
                    int32_t x1, int32_t y1, fgfx_color_t color,
                    fgfx_blend_t blend, fgfx_diagnostics_t *diag)
{
  int32_t dx = x0 < x1 ? x1 - x0 : x0 - x1;
  int32_t sx = x0 < x1 ? 1 : -1;
  int32_t dy = y0 < y1 ? y0 - y1 : y1 - y0;
  int32_t sy = y0 < y1 ? 1 : -1;
  int32_t err = dx + dy;

  for (;;)
    {
      if (st == NULL || point_in_rect_i32(x0, y0, st->state.clip))
        {
          write_pixel_state(target, st, x0, y0, color, blend,
                            FGFX_ALPHA_STRAIGHT);
          diag->pixels_touched++;
        }
      if (x0 == x1 && y0 == y1)
        {
          break;
        }

      int32_t e2 = 2 * err;
      if (e2 >= dy)
        {
          err += dy;
          x0 += sx;
        }

      if (e2 <= dx)
        {
          err += dx;
          y0 += sy;
        }
    }
}

static void op_line_3d(fgfx_surface_t *target, const soft_state_t *st,
                       int32_t x0, int32_t y0,
                       int32_t x1, int32_t y1, fgfx_color_t color,
                       fgfx_blend_t blend, uint8_t mask,
                       fgfx_diagnostics_t *diag)
{
  int32_t dx = x0 < x1 ? x1 - x0 : x0 - x1;
  int32_t sx = x0 < x1 ? 1 : -1;
  int32_t dy = y0 < y1 ? y0 - y1 : y1 - y0;
  int32_t sy = y0 < y1 ? 1 : -1;
  int32_t err = dx + dy;

  for (;;)
    {
      if (st == NULL || point_in_rect_i32(x0, y0, st->state.clip))
        {
          write_pixel_masked(target, x0, y0, color, blend, mask);
          diag->pixels_touched++;
        }
      if (x0 == x1 && y0 == y1)
        {
          break;
        }

      int32_t e2 = 2 * err;
      if (e2 >= dy)
        {
          err += dy;
          x0 += sx;
        }

      if (e2 <= dx)
        {
          err += dx;
          y0 += sy;
        }
    }
}

static fgfx_color_t lerp_color(fgfx_color_t a, fgfx_color_t b, int32_t num,
                               int32_t den)
{
  fgfx_color_t out;

  if (den <= 0)
    {
      return a;
    }

  out.r = clamp_u8(((int)a.r * (den - num) + (int)b.r * num) / den);
  out.g = clamp_u8(((int)a.g * (den - num) + (int)b.g * num) / den);
  out.b = clamp_u8(((int)a.b * (den - num) + (int)b.b * num) / den);
  out.a = clamp_u8(((int)a.a * (den - num) + (int)b.a * num) / den);
  return out;
}

static fgfx_color_t sample_nearest(const fgfx_surface_t *surface, float u,
                                   float v)
{
  int32_t x = (int32_t)floorf(u + 0.5f);
  int32_t y = (int32_t)floorf(v + 0.5f);

  if (x < 0)
    {
      x = 0;
    }
  else if (x >= (int32_t)surface->width)
    {
      x = (int32_t)surface->width - 1;
    }

  if (y < 0)
    {
      y = 0;
    }
  else if (y >= (int32_t)surface->height)
    {
      y = (int32_t)surface->height - 1;
    }

  return read_pixel(surface, x, y);
}

static fgfx_color_t sample_bilinear(const fgfx_surface_t *surface, float u,
                                    float v)
{
  int32_t x0 = (int32_t)floorf(u);
  int32_t y0 = (int32_t)floorf(v);
  int32_t x1 = x0 + 1;
  int32_t y1 = y0 + 1;
  float fx = u - (float)x0;
  float fy = v - (float)y0;
  fgfx_color_t c00 = sample_nearest(surface, (float)x0, (float)y0);
  fgfx_color_t c10 = sample_nearest(surface, (float)x1, (float)y0);
  fgfx_color_t c01 = sample_nearest(surface, (float)x0, (float)y1);
  fgfx_color_t c11 = sample_nearest(surface, (float)x1, (float)y1);
  fgfx_color_t out;

  out.r = clamp_u8((int)((1.0f - fy) *
                         ((1.0f - fx) * c00.r + fx * c10.r) +
                         fy * ((1.0f - fx) * c01.r + fx * c11.r)));
  out.g = clamp_u8((int)((1.0f - fy) *
                         ((1.0f - fx) * c00.g + fx * c10.g) +
                         fy * ((1.0f - fx) * c01.g + fx * c11.g)));
  out.b = clamp_u8((int)((1.0f - fy) *
                         ((1.0f - fx) * c00.b + fx * c10.b) +
                         fy * ((1.0f - fx) * c01.b + fx * c11.b)));
  out.a = clamp_u8((int)((1.0f - fy) *
                         ((1.0f - fx) * c00.a + fx * c10.a) +
                         fy * ((1.0f - fx) * c01.a + fx * c11.a)));
  return out;
}

static fgfx_color_t sample_surface(const fgfx_surface_t *surface, float u,
                                   float v, fgfx_filter_t filter)
{
  return filter == FGFX_FILTER_BILINEAR ?
         sample_bilinear(surface, u, v) : sample_nearest(surface, u, v);
}

static int32_t wrap_coord_i32(int32_t coord, int32_t size,
                              fgfx_texture_wrap_t wrap)
{
  if (size <= 0)
    {
      return 0;
    }

  if (wrap == FGFX_TEXTURE_WRAP_REPEAT)
    {
      coord %= size;
      if (coord < 0)
        {
          coord += size;
        }

      return coord;
    }

  if (coord < 0)
    {
      return 0;
    }

  if (coord >= size)
    {
      return size - 1;
    }

  return coord;
}

static fgfx_color_t sample_nearest_sampler(const fgfx_surface_t *surface,
                                           float u, float v,
                                           fgfx_texture_wrap_t wrap_u,
                                           fgfx_texture_wrap_t wrap_v)
{
  int32_t x = wrap_coord_i32((int32_t)floorf(u + 0.5f),
                             (int32_t)surface->width, wrap_u);
  int32_t y = wrap_coord_i32((int32_t)floorf(v + 0.5f),
                             (int32_t)surface->height, wrap_v);
  return read_pixel(surface, x, y);
}

static fgfx_color_t sample_bilinear_sampler(const fgfx_surface_t *surface,
                                            float u, float v,
                                            fgfx_texture_wrap_t wrap_u,
                                            fgfx_texture_wrap_t wrap_v)
{
  int32_t x0 = (int32_t)floorf(u);
  int32_t y0 = (int32_t)floorf(v);
  float fx = u - (float)x0;
  float fy = v - (float)y0;
  fgfx_color_t c00 = sample_nearest_sampler(surface, (float)x0, (float)y0,
                                            wrap_u, wrap_v);
  fgfx_color_t c10 = sample_nearest_sampler(surface, (float)(x0 + 1),
                                            (float)y0, wrap_u, wrap_v);
  fgfx_color_t c01 = sample_nearest_sampler(surface, (float)x0,
                                            (float)(y0 + 1), wrap_u, wrap_v);
  fgfx_color_t c11 = sample_nearest_sampler(surface, (float)(x0 + 1),
                                            (float)(y0 + 1), wrap_u, wrap_v);
  fgfx_color_t out;

  out.r = clamp_u8((int)((1.0f - fy) *
                         ((1.0f - fx) * c00.r + fx * c10.r) +
                         fy * ((1.0f - fx) * c01.r + fx * c11.r)));
  out.g = clamp_u8((int)((1.0f - fy) *
                         ((1.0f - fx) * c00.g + fx * c10.g) +
                         fy * ((1.0f - fx) * c01.g + fx * c11.g)));
  out.b = clamp_u8((int)((1.0f - fy) *
                         ((1.0f - fx) * c00.b + fx * c10.b) +
                         fy * ((1.0f - fx) * c01.b + fx * c11.b)));
  out.a = clamp_u8((int)((1.0f - fy) *
                         ((1.0f - fx) * c00.a + fx * c10.a) +
                         fy * ((1.0f - fx) * c01.a + fx * c11.a)));
  return out;
}

static fgfx_color_t sample_surface_sampler(
                          const fgfx_surface_t *surface, float u, float v,
                          const fgfx_sampler_state_t *sampler)
{
  return sampler->filter == FGFX_FILTER_BILINEAR ?
         sample_bilinear_sampler(surface, u, v, sampler->wrap_u,
                                 sampler->wrap_v) :
         sample_nearest_sampler(surface, u, v, sampler->wrap_u,
                                sampler->wrap_v);
}

static bool center_inside_rect(int64_t sx_center, int64_t sy_center,
                               fgfx_rect_t rect)
{
  int64_t min_x = (int64_t)rect.x << 16;
  int64_t min_y = (int64_t)rect.y << 16;
  int64_t max_x = (int64_t)(rect.x + rect.w) << 16;
  int64_t max_y = (int64_t)(rect.y + rect.h) << 16;

  return sx_center >= min_x && sx_center < max_x &&
         sy_center >= min_y && sy_center < max_y;
}

static int32_t clamp_shape_radius(fgfx_rect_t rect, int32_t radius)
{
  int32_t max_radius;

  rect = fgfx_rect_normalize(rect);
  max_radius = rect.w < rect.h ? rect.w / 2 : rect.h / 2;
  if (radius < 0)
    {
      return 0;
    }

  return radius > max_radius ? max_radius : radius;
}

static fgfx_corner_radii_t clamp_corner_radii(fgfx_rect_t rect,
                                              fgfx_corner_radii_t radii)
{
  rect = fgfx_rect_normalize(rect);
  radii.top_left = clamp_shape_radius(rect, radii.top_left);
  radii.top_right = clamp_shape_radius(rect, radii.top_right);
  radii.bottom_right = clamp_shape_radius(rect, radii.bottom_right);
  radii.bottom_left = clamp_shape_radius(rect, radii.bottom_left);
  return radii;
}

static bool center_inside_rounded_rect(int64_t sx_center, int64_t sy_center,
                                       fgfx_rect_t rect, int32_t radius)
{
  int64_t left_inner;
  int64_t right_inner;
  int64_t top_inner;
  int64_t bottom_inner;
  int64_t cx;
  int64_t cy;
  int64_t dx;
  int64_t dy;
  int64_t rfixed;

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect) ||
      !center_inside_rect(sx_center, sy_center, rect))
    {
      return false;
    }

  radius = clamp_shape_radius(rect, radius);
  if (radius <= 0)
    {
      return true;
    }

  left_inner = (int64_t)(rect.x + radius) << 16;
  right_inner = (int64_t)(rect.x + rect.w - radius) << 16;
  top_inner = (int64_t)(rect.y + radius) << 16;
  bottom_inner = (int64_t)(rect.y + rect.h - radius) << 16;

  if ((sx_center >= left_inner && sx_center < right_inner) ||
      (sy_center >= top_inner && sy_center < bottom_inner))
    {
      return true;
    }

  cx = sx_center < left_inner ? left_inner : right_inner;
  cy = sy_center < top_inner ? top_inner : bottom_inner;
  dx = sx_center - cx;
  dy = sy_center - cy;
  rfixed = (int64_t)radius << 16;
  return dx * dx + dy * dy <= rfixed * rfixed;
}

static bool center_inside_rounded_rect_radii(int64_t sx_center,
                                             int64_t sy_center,
                                             fgfx_rect_t rect,
                                             fgfx_corner_radii_t radii)
{
  int64_t left;
  int64_t right;
  int64_t top;
  int64_t bottom;
  int32_t radius;
  int64_t cx;
  int64_t cy;
  int64_t dx;
  int64_t dy;
  int64_t rfixed;

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect) ||
      !center_inside_rect(sx_center, sy_center, rect))
    {
      return false;
    }

  radii = clamp_corner_radii(rect, radii);
  left = (int64_t)rect.x << 16;
  right = (int64_t)(rect.x + rect.w) << 16;
  top = (int64_t)rect.y << 16;
  bottom = (int64_t)(rect.y + rect.h) << 16;

  if (sx_center < ((int64_t)(rect.x + radii.top_left) << 16) &&
      sy_center < ((int64_t)(rect.y + radii.top_left) << 16))
    {
      radius = radii.top_left;
      cx = (int64_t)(rect.x + radius) << 16;
      cy = (int64_t)(rect.y + radius) << 16;
    }
  else if (sx_center >= ((int64_t)(rect.x + rect.w - radii.top_right) << 16) &&
           sy_center < ((int64_t)(rect.y + radii.top_right) << 16))
    {
      radius = radii.top_right;
      cx = (int64_t)(rect.x + rect.w - radius) << 16;
      cy = (int64_t)(rect.y + radius) << 16;
    }
  else if (sx_center >= ((int64_t)(rect.x + rect.w -
                                   radii.bottom_right) << 16) &&
           sy_center >= ((int64_t)(rect.y + rect.h -
                                   radii.bottom_right) << 16))
    {
      radius = radii.bottom_right;
      cx = (int64_t)(rect.x + rect.w - radius) << 16;
      cy = (int64_t)(rect.y + rect.h - radius) << 16;
    }
  else if (sx_center < ((int64_t)(rect.x + radii.bottom_left) << 16) &&
           sy_center >= ((int64_t)(rect.y + rect.h -
                                   radii.bottom_left) << 16))
    {
      radius = radii.bottom_left;
      cx = (int64_t)(rect.x + radius) << 16;
      cy = (int64_t)(rect.y + rect.h - radius) << 16;
    }
  else
    {
      (void)left;
      (void)right;
      (void)top;
      (void)bottom;
      return true;
    }

  if (radius <= 0)
    {
      return true;
    }

  dx = sx_center - cx;
  dy = sy_center - cy;
  rfixed = (int64_t)radius << 16;
  return dx * dx + dy * dy <= rfixed * rfixed;
}

static bool center_inside_ellipse(int64_t sx_center, int64_t sy_center,
                                  fgfx_rect_t rect)
{
  double x;
  double y;
  double cx;
  double cy;
  double rx;
  double ry;
  double dx;
  double dy;

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect) ||
      !center_inside_rect(sx_center, sy_center, rect))
    {
      return false;
    }

  rx = (double)rect.w * 0.5;
  ry = (double)rect.h * 0.5;
  if (rx <= 0.0 || ry <= 0.0)
    {
      return false;
    }

  x = (double)sx_center / 65536.0;
  y = (double)sy_center / 65536.0;
  cx = (double)rect.x + rx;
  cy = (double)rect.y + ry;
  dx = (x - cx) / rx;
  dy = (y - cy) / ry;
  return dx * dx + dy * dy <= 1.0;
}

static fgfx_rect_t inset_rect(fgfx_rect_t rect, int32_t inset)
{
  rect = fgfx_rect_normalize(rect);
  rect.x += inset;
  rect.y += inset;
  rect.w -= inset * 2;
  rect.h -= inset * 2;
  return fgfx_rect_normalize(rect);
}

static void op_rounded_rect(fgfx_surface_t *target, const soft_state_t *st,
                            fgfx_rect_t rect, int32_t radius,
                            int32_t thickness, bool stroke,
                            fgfx_color_t color, fgfx_blend_t blend,
                            fgfx_diagnostics_t *diag)
{
  fgfx_rect_t dst;
  fgfx_rect_t inner;
  int32_t inner_radius;
  int32_t x;
  int32_t y;

  if (st != NULL && !st->invertible)
    {
      return;
    }

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return;
    }

  radius = clamp_shape_radius(rect, radius);
  thickness = thickness <= 0 ? 1 : thickness;
  inner = inset_rect(rect, thickness);
  inner_radius = radius - thickness;
  if (inner_radius < 0)
    {
      inner_radius = 0;
    }

  dst = st == NULL ? rect :
        fgfx_transform2d_rect_bounds(st->state.transform, rect);
  dst = clip_rect_state(dst, target, st);
  for (y = dst.y; y < dst.y + dst.h; y++)
    {
      for (x = dst.x; x < dst.x + dst.w; x++)
        {
          int64_t local_x = st == NULL ? (((int64_t)x << 16) + 0x8000) :
                            fixed_center_x(&st->inverse, x, y);
          int64_t local_y = st == NULL ? (((int64_t)y << 16) + 0x8000) :
                            fixed_center_y(&st->inverse, x, y);
          bool inside = center_inside_rounded_rect(local_x, local_y,
                                                   rect, radius);
          if (stroke && inside && !fgfx_rect_is_empty(inner))
            {
              inside = !center_inside_rounded_rect(local_x, local_y,
                                                   inner, inner_radius);
            }

          if (inside)
            {
              write_pixel_state(target, st, x, y, color, blend,
                                FGFX_ALPHA_STRAIGHT);
            }
        }
    }

  diag->pixels_touched += (uint64_t)dst.w * (uint64_t)dst.h;
}

static fgfx_corner_radii_t inset_radii(fgfx_corner_radii_t radii,
                                       int32_t inset)
{
  radii.top_left = radii.top_left > inset ? radii.top_left - inset : 0;
  radii.top_right = radii.top_right > inset ? radii.top_right - inset : 0;
  radii.bottom_right = radii.bottom_right > inset ?
                       radii.bottom_right - inset : 0;
  radii.bottom_left = radii.bottom_left > inset ?
                      radii.bottom_left - inset : 0;
  return radii;
}

static void op_rounded_rect_radii(fgfx_surface_t *target,
                                  const soft_state_t *st,
                                  fgfx_rect_t rect,
                                  fgfx_corner_radii_t radii,
                                  int32_t thickness, bool stroke,
                                  fgfx_color_t color, fgfx_blend_t blend,
                                  fgfx_diagnostics_t *diag)
{
  fgfx_rect_t dst;
  fgfx_rect_t inner;
  fgfx_corner_radii_t inner_radii;
  int32_t x;
  int32_t y;

  if (st != NULL && !st->invertible)
    {
      return;
    }

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return;
    }

  radii = clamp_corner_radii(rect, radii);
  thickness = thickness <= 0 ? 1 : thickness;
  inner = inset_rect(rect, thickness);
  inner_radii = inset_radii(radii, thickness);
  inner_radii = clamp_corner_radii(inner, inner_radii);

  dst = st == NULL ? rect :
        fgfx_transform2d_rect_bounds(st->state.transform, rect);
  dst = clip_rect_state(dst, target, st);
  for (y = dst.y; y < dst.y + dst.h; y++)
    {
      for (x = dst.x; x < dst.x + dst.w; x++)
        {
          int64_t local_x = st == NULL ? (((int64_t)x << 16) + 0x8000) :
                            fixed_center_x(&st->inverse, x, y);
          int64_t local_y = st == NULL ? (((int64_t)y << 16) + 0x8000) :
                            fixed_center_y(&st->inverse, x, y);
          bool inside = center_inside_rounded_rect_radii(local_x, local_y,
                                                         rect, radii);
          if (stroke && inside && !fgfx_rect_is_empty(inner))
            {
              inside = !center_inside_rounded_rect_radii(local_x, local_y,
                                                         inner, inner_radii);
            }

          if (inside)
            {
              write_pixel_state(target, st, x, y, color, blend,
                                FGFX_ALPHA_STRAIGHT);
            }
        }
    }

  diag->pixels_touched += (uint64_t)dst.w * (uint64_t)dst.h;
}

static void op_ellipse(fgfx_surface_t *target, const soft_state_t *st,
                       fgfx_rect_t rect, int32_t thickness, bool stroke,
                       fgfx_color_t color, fgfx_blend_t blend,
                       fgfx_diagnostics_t *diag)
{
  fgfx_rect_t dst;
  fgfx_rect_t inner;
  int32_t x;
  int32_t y;

  if (st != NULL && !st->invertible)
    {
      return;
    }

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return;
    }

  thickness = thickness <= 0 ? 1 : thickness;
  inner = inset_rect(rect, thickness);
  dst = st == NULL ? rect :
        fgfx_transform2d_rect_bounds(st->state.transform, rect);
  dst = clip_rect_state(dst, target, st);
  for (y = dst.y; y < dst.y + dst.h; y++)
    {
      for (x = dst.x; x < dst.x + dst.w; x++)
        {
          int64_t local_x = st == NULL ? (((int64_t)x << 16) + 0x8000) :
                            fixed_center_x(&st->inverse, x, y);
          int64_t local_y = st == NULL ? (((int64_t)y << 16) + 0x8000) :
                            fixed_center_y(&st->inverse, x, y);
          bool inside = center_inside_ellipse(local_x, local_y, rect);
          if (stroke && inside && !fgfx_rect_is_empty(inner))
            {
              inside = !center_inside_ellipse(local_x, local_y, inner);
            }

          if (inside)
            {
              write_pixel_state(target, st, x, y, color, blend,
                                FGFX_ALPHA_STRAIGHT);
            }
        }
    }

  diag->pixels_touched += (uint64_t)dst.w * (uint64_t)dst.h;
}

static void op_blit(fgfx_surface_t *target, const soft_state_t *st,
                    const fgfx_command_t *cmd, fgfx_diagnostics_t *diag)
{
  fgfx_rect_t dst;
  float sx_scale;
  float sy_scale;
  int32_t x;
  int32_t y;

  if (st != NULL && !st->invertible)
    {
      return;
    }

  if (!valid_surface(cmd->u.blit.src) || cmd->u.blit.dst_rect.w == 0 ||
      cmd->u.blit.dst_rect.h == 0)
    {
      return;
    }

  dst = st == NULL ? cmd->u.blit.dst_rect :
        fgfx_transform2d_rect_bounds(st->state.transform,
                                     cmd->u.blit.dst_rect);
  dst = clip_rect_state(dst, target, st);
  sx_scale = (float)cmd->u.blit.src_rect.w / (float)cmd->u.blit.dst_rect.w;
  sy_scale = (float)cmd->u.blit.src_rect.h / (float)cmd->u.blit.dst_rect.h;

  for (y = dst.y; y < dst.y + dst.h; y++)
    {
      for (x = dst.x; x < dst.x + dst.w; x++)
        {
          int32_t lx = x;
          int32_t ly = y;
          float sx = (float)cmd->u.blit.src_rect.x +
                     ((float)lx - (float)cmd->u.blit.dst_rect.x + 0.5f) *
                     sx_scale - 0.5f;
          float sy = (float)cmd->u.blit.src_rect.y +
                     ((float)ly - (float)cmd->u.blit.dst_rect.y + 0.5f) *
                     sy_scale - 0.5f;
          fgfx_color_t color = sample_surface(cmd->u.blit.src, sx, sy,
                                              cmd->u.blit.filter);

          if (st != NULL)
            {
              int64_t lxc = fixed_center_x(&st->inverse, x, y);
              int64_t lyc = fixed_center_y(&st->inverse, x, y);
              if (!center_inside_rect(lxc, lyc, cmd->u.blit.dst_rect))
                {
                  continue;
                }

              lx = fixed_center_to_pixel(lxc);
              ly = fixed_center_to_pixel(lyc);
              sx = (float)cmd->u.blit.src_rect.x +
                   (((float)(lxc - ((int64_t)cmd->u.blit.dst_rect.x << 16)) /
                     65536.0f) * sx_scale) - 0.5f;
              sy = (float)cmd->u.blit.src_rect.y +
                   (((float)(lyc - ((int64_t)cmd->u.blit.dst_rect.y << 16)) /
                     65536.0f) * sy_scale) - 0.5f;
              color = sample_surface(cmd->u.blit.src, sx, sy,
                                     cmd->u.blit.filter);
            }

          write_pixel_state(target, st, x, y, color, cmd->u.blit.blend,
                            cmd->u.blit.alpha_mode);
        }
    }

  diag->pixels_touched += (uint64_t)dst.w * (uint64_t)dst.h;
}

static void op_blit_affine(fgfx_surface_t *target, const soft_state_t *st,
                           const fgfx_command_t *cmd,
                           fgfx_diagnostics_t *diag)
{
  fgfx_rect_t dst;
  int32_t x;
  int32_t y;

  if (st != NULL && !st->invertible)
    {
      return;
    }

  if (!valid_surface(cmd->u.blit_affine.src) ||
      cmd->u.blit_affine.src_rect.w <= 0 ||
      cmd->u.blit_affine.src_rect.h <= 0)
    {
      return;
    }

  dst = st == NULL ? cmd->u.blit_affine.dst_bounds :
        fgfx_transform2d_rect_bounds(st->state.transform,
                                     cmd->u.blit_affine.dst_bounds);
  dst = clip_rect_state(dst, target, st);
  for (y = dst.y; y < dst.y + dst.h; y++)
    {
      for (x = dst.x; x < dst.x + dst.w; x++)
        {
          int64_t local_x = st == NULL ? (((int64_t)x << 16) + 0x8000) :
                            fixed_center_x(&st->inverse, x, y);
          int64_t local_y = st == NULL ? (((int64_t)y << 16) + 0x8000) :
                            fixed_center_y(&st->inverse, x, y);
          int64_t sx_center;
          int64_t sy_center;
          float sx;
          float sy;
          fgfx_color_t color;

          if (!center_inside_rect(local_x, local_y,
                                  cmd->u.blit_affine.dst_bounds))
            {
              continue;
            }

          sx_center =
            (((int64_t)cmd->u.blit_affine.dst_to_src.m00 * local_x) >> 16) +
            (((int64_t)cmd->u.blit_affine.dst_to_src.m01 * local_y) >> 16) +
            cmd->u.blit_affine.dst_to_src.m02;
          sy_center =
            (((int64_t)cmd->u.blit_affine.dst_to_src.m10 * local_x) >> 16) +
            (((int64_t)cmd->u.blit_affine.dst_to_src.m11 * local_y) >> 16) +
            cmd->u.blit_affine.dst_to_src.m12;

          if (!center_inside_rect(sx_center, sy_center,
                                  cmd->u.blit_affine.src_rect))
            {
              continue;
            }

          sx = (float)(sx_center - 0x8000) / 65536.0f;
          sy = (float)(sy_center - 0x8000) / 65536.0f;
          color = sample_surface(cmd->u.blit_affine.src, sx, sy,
                                 cmd->u.blit_affine.filter);
          write_pixel_state(target, st, x, y, color,
                            cmd->u.blit_affine.blend,
                            cmd->u.blit_affine.alpha_mode);
        }
    }

  diag->pixels_touched += (uint64_t)dst.w * (uint64_t)dst.h;
}

static void op_mask_blend(fgfx_surface_t *target, const soft_state_t *st,
                          const fgfx_command_t *cmd, fgfx_diagnostics_t *diag)
{
  fgfx_rect_t dst;
  float sx_scale;
  float sy_scale;
  int32_t x;
  int32_t y;

  if (st != NULL && !st->invertible)
    {
      return;
    }

  if (!valid_surface(cmd->u.mask_blend.mask) ||
      cmd->u.mask_blend.dst_rect.w == 0 ||
      cmd->u.mask_blend.dst_rect.h == 0)
    {
      return;
    }

  dst = st == NULL ? cmd->u.mask_blend.dst_rect :
        fgfx_transform2d_rect_bounds(st->state.transform,
                                     cmd->u.mask_blend.dst_rect);
  dst = clip_rect_state(dst, target, st);
  sx_scale = (float)cmd->u.mask_blend.mask_rect.w /
             (float)cmd->u.mask_blend.dst_rect.w;
  sy_scale = (float)cmd->u.mask_blend.mask_rect.h /
             (float)cmd->u.mask_blend.dst_rect.h;

  for (y = dst.y; y < dst.y + dst.h; y++)
    {
      for (x = dst.x; x < dst.x + dst.w; x++)
        {
          int32_t lx = x;
          int32_t ly = y;
          float sx = (float)cmd->u.mask_blend.mask_rect.x +
                     ((float)lx - (float)cmd->u.mask_blend.dst_rect.x) *
                     sx_scale;
          float sy = (float)cmd->u.mask_blend.mask_rect.y +
                     ((float)ly - (float)cmd->u.mask_blend.dst_rect.y) *
                     sy_scale;
          fgfx_color_t color = cmd->u.mask_blend.color;

          if (st != NULL)
            {
              int64_t lxc = fixed_center_x(&st->inverse, x, y);
              int64_t lyc = fixed_center_y(&st->inverse, x, y);
              if (!center_inside_rect(lxc, lyc, cmd->u.mask_blend.dst_rect))
                {
                  continue;
                }

              lx = fixed_center_to_pixel(lxc);
              ly = fixed_center_to_pixel(lyc);
              sx = (float)cmd->u.mask_blend.mask_rect.x +
                   ((float)lx - (float)cmd->u.mask_blend.dst_rect.x) *
                   sx_scale;
              sy = (float)cmd->u.mask_blend.mask_rect.y +
                   ((float)ly - (float)cmd->u.mask_blend.dst_rect.y) *
                   sy_scale;
            }

          fgfx_color_t mask = sample_nearest(cmd->u.mask_blend.mask, sx, sy);
          color.a = (uint8_t)(((int)color.a * mask.a + 127) / 255);
          write_pixel_state(target, st, x, y, color,
                            cmd->u.mask_blend.blend,
                            FGFX_ALPHA_STRAIGHT);
        }
    }

  diag->pixels_touched += (uint64_t)dst.w * (uint64_t)dst.h;
}

static bool point_in_path(const fgfx_point_t *points, size_t count,
                          int32_t x, int32_t y)
{
  bool inside = false;
  size_t i;
  size_t j = count - 1;
  float px = (float)x + 0.5f;
  float py = (float)y + 0.5f;

  for (i = 0; i < count; j = i++)
    {
      float yi = (float)points[i].y;
      float yj = (float)points[j].y;
      float xi = (float)points[i].x;
      float xj = (float)points[j].x;

      if (((yi > py) != (yj > py)) &&
          (px < (xj - xi) * (py - yi) / (yj - yi) + xi))
        {
          inside = !inside;
        }
    }

  return inside;
}

static fgfx_point_t transform_point(const soft_state_t *st, fgfx_point_t p)
{
  int64_t x;
  int64_t y;
  fgfx_point_t out;

  if (st == NULL)
    {
      return p;
    }

  x = ((int64_t)p.x << 16);
  y = ((int64_t)p.y << 16);
  out.x = (int32_t)(((((int64_t)st->state.transform.m00 * x) >> 16) +
                     (((int64_t)st->state.transform.m01 * y) >> 16) +
                     st->state.transform.m02 + 0x8000) >> 16);
  out.y = (int32_t)(((((int64_t)st->state.transform.m10 * x) >> 16) +
                     (((int64_t)st->state.transform.m11 * y) >> 16) +
                     st->state.transform.m12 + 0x8000) >> 16);
  return out;
}

static float stroke_style_pattern_length(const fgfx_stroke_style_t *style)
{
  float total = 0.0f;
  size_t i;

  if (style == NULL || style->dash_count == 0)
    {
      return 0.0f;
    }

  for (i = 0; i < style->dash_count; i++)
    {
      total += (float)style->dash[i];
    }

  return total;
}

static bool stroke_style_dash_on(const fgfx_stroke_style_t *style,
                                 float distance)
{
  float total;
  float d;
  size_t i;

  if (style == NULL || style->dash_count == 0)
    {
      return true;
    }

  total = stroke_style_pattern_length(style);
  if (total <= 0.0f)
    {
      return true;
    }

  d = fmodf(distance + (float)style->dash_phase, total);
  if (d < 0.0f)
    {
      d += total;
    }

  for (i = 0; i < style->dash_count; i++)
    {
      if (d < (float)style->dash[i])
        {
          return (i & 1u) == 0;
        }
      d -= (float)style->dash[i];
    }

  return false;
}

static bool stroke_segment_covers(float px, float py, fgfx_point_t p0,
                                  fgfx_point_t p1,
                                  const fgfx_stroke_style_t *style,
                                  float cumulative)
{
  float vx = (float)(p1.x - p0.x);
  float vy = (float)(p1.y - p0.y);
  float len = sqrtf(vx * vx + vy * vy);
  float half;
  float t;
  float nx;
  float ny;
  float dx;
  float dy;
  float dist;

  if (style == NULL || len <= 0.0f)
    {
      return false;
    }

  half = (float)style->thickness * 0.5f;
  t = ((px - (float)p0.x) * vx + (py - (float)p0.y) * vy) / len;

  if (style->cap == FGFX_STROKE_CAP_SQUARE)
    {
      if (t < -half || t > len + half)
        {
          return false;
        }
      nx = (float)p0.x + (t < 0.0f ? 0.0f : (t > len ? len : t)) *
           vx / len;
      ny = (float)p0.y + (t < 0.0f ? 0.0f : (t > len ? len : t)) *
           vy / len;
    }
  else if (style->cap == FGFX_STROKE_CAP_ROUND)
    {
      if (t < 0.0f)
        {
          nx = (float)p0.x;
          ny = (float)p0.y;
        }
      else if (t > len)
        {
          nx = (float)p1.x;
          ny = (float)p1.y;
        }
      else
        {
          nx = (float)p0.x + t * vx / len;
          ny = (float)p0.y + t * vy / len;
        }
    }
  else
    {
      if (t < 0.0f || t > len)
        {
          return false;
        }
      nx = (float)p0.x + t * vx / len;
      ny = (float)p0.y + t * vy / len;
    }

  dx = px - nx;
  dy = py - ny;
  dist = sqrtf(dx * dx + dy * dy);
  if (dist > half)
    {
      return false;
    }

  if (t < 0.0f)
    {
      t = 0.0f;
    }
  else if (t > len)
    {
      t = len;
    }

  return stroke_style_dash_on(style, cumulative + t);
}

static float stroke_segment_length(fgfx_point_t a, fgfx_point_t b)
{
  float dx = (float)(b.x - a.x);
  float dy = (float)(b.y - a.y);
  return sqrtf(dx * dx + dy * dy);
}

static void op_stroke_polyline(fgfx_surface_t *target,
                               const soft_state_t *st,
                               const fgfx_point_t *points, size_t count,
                               bool closed,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color, fgfx_blend_t blend,
                               fgfx_diagnostics_t *diag)
{
  float cumulative[128];
  float total = 0.0f;
  int32_t min_x;
  int32_t min_y;
  int32_t max_x;
  int32_t max_y;
  int32_t inflate;
  fgfx_rect_t bounds;
  int32_t x;
  int32_t y;
  size_t i;
  size_t segment_count;

  if (points == NULL || count < 2 || style == NULL || style->thickness <= 0)
    {
      return;
    }

  segment_count = closed ? count : count - 1;
  if (segment_count == 0 || segment_count > 127)
    {
      return;
    }

  min_x = max_x = points[0].x;
  min_y = max_y = points[0].y;
  cumulative[0] = 0.0f;
  for (i = 0; i < count; i++)
    {
      if (points[i].x < min_x)
        {
          min_x = points[i].x;
        }
      if (points[i].x > max_x)
        {
          max_x = points[i].x;
        }
      if (points[i].y < min_y)
        {
          min_y = points[i].y;
        }
      if (points[i].y > max_y)
        {
          max_y = points[i].y;
        }
    }

  for (i = 0; i < segment_count; i++)
    {
      fgfx_point_t a = points[i];
      fgfx_point_t b = points[(i + 1) % count];
      cumulative[i] = total;
      total += stroke_segment_length(a, b);
    }

  inflate = (style->thickness + 3) / 2;
  if (style->cap == FGFX_STROKE_CAP_SQUARE)
    {
      inflate += (style->thickness + 1) / 2;
    }

  bounds = (fgfx_rect_t){min_x - inflate, min_y - inflate,
                         max_x - min_x + 1 + inflate * 2,
                         max_y - min_y + 1 + inflate * 2};
  bounds = clip_rect_state(bounds, target, st);

  for (y = bounds.y; y < bounds.y + bounds.h; y++)
    {
      for (x = bounds.x; x < bounds.x + bounds.w; x++)
        {
          float px = (float)x + 0.5f;
          float py = (float)y + 0.5f;
          bool hit = false;

          for (i = 0; i < segment_count; i++)
            {
              fgfx_point_t a = points[i];
              fgfx_point_t b = points[(i + 1) % count];
              if (stroke_segment_covers(px, py, a, b, style,
                                        cumulative[i]))
                {
                  hit = true;
                  break;
                }
            }

          if (!hit && closed && style->join != FGFX_STROKE_JOIN_BEVEL)
            {
              float half = (float)style->thickness * 0.5f;
              for (i = 0; i < count; i++)
                {
                  float dx = px - (float)points[i].x;
                  float dy = py - (float)points[i].y;
                  if (sqrtf(dx * dx + dy * dy) <= half &&
                      stroke_style_dash_on(style, cumulative[i % segment_count]))
                    {
                      hit = true;
                      break;
                    }
                }
            }

          if (hit)
            {
              write_pixel_state(target, st, x, y, color, blend,
                                FGFX_ALPHA_STRAIGHT);
            }
        }
    }

  diag->pixels_touched += (uint64_t)bounds.w * (uint64_t)bounds.h;
}

static void transform_points_if_needed(const soft_state_t *st,
                                       const fgfx_point_t *src,
                                       fgfx_point_t *dst,
                                       size_t count)
{
  size_t i;

  for (i = 0; i < count; i++)
    {
      dst[i] = st == NULL ? src[i] : transform_point(st, src[i]);
    }
}

static void op_line_styled(fgfx_surface_t *target, const soft_state_t *st,
                           int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                           const fgfx_stroke_style_t *style,
                           fgfx_color_t color, fgfx_blend_t blend,
                           fgfx_diagnostics_t *diag)
{
  fgfx_point_t local[2];
  fgfx_point_t points[2];

  if (st != NULL && !st->invertible)
    {
      return;
    }

  local[0] = (fgfx_point_t){x0, y0};
  local[1] = (fgfx_point_t){x1, y1};
  transform_points_if_needed(st, local, points, 2);
  op_stroke_polyline(target, st, points, 2, false, style, color, blend, diag);
}

static void op_stroke_path_styled(fgfx_surface_t *target,
                                  const soft_state_t *st,
                                  const fgfx_point_t *src, size_t count,
                                  bool closed,
                                  const fgfx_stroke_style_t *style,
                                  fgfx_color_t color, fgfx_blend_t blend,
                                  fgfx_diagnostics_t *diag)
{
  fgfx_point_t points[128];

  if (st != NULL && !st->invertible)
    {
      return;
    }

  if (src == NULL || count < 2 || count > 128)
    {
      return;
    }

  transform_points_if_needed(st, src, points, count);
  op_stroke_polyline(target, st, points, count, closed, style, color, blend,
                     diag);
}

static void op_stroke_rect_styled(fgfx_surface_t *target,
                                  const soft_state_t *st,
                                  fgfx_rect_t rect,
                                  const fgfx_stroke_style_t *style,
                                  fgfx_color_t color, fgfx_blend_t blend,
                                  fgfx_diagnostics_t *diag)
{
  fgfx_point_t local[4];

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return;
    }

  local[0] = (fgfx_point_t){rect.x, rect.y};
  local[1] = (fgfx_point_t){rect.x + rect.w, rect.y};
  local[2] = (fgfx_point_t){rect.x + rect.w, rect.y + rect.h};
  local[3] = (fgfx_point_t){rect.x, rect.y + rect.h};
  op_stroke_path_styled(target, st, local, 4, true, style, color, blend,
                        diag);
}

static size_t append_point_unique(fgfx_point_t *points, size_t count,
                                  size_t capacity, fgfx_point_t point)
{
  if (count > 0 &&
      points[count - 1].x == point.x && points[count - 1].y == point.y)
    {
      return count;
    }

  if (count < capacity)
    {
      points[count++] = point;
    }

  return count;
}

static size_t append_arc(fgfx_point_t *points, size_t count, size_t capacity,
                         float cx, float cy, float radius,
                         float start, float end, int steps)
{
  int i;

  if (radius <= 0.0f)
    {
      return count;
    }

  for (i = 0; i <= steps; i++)
    {
      float t = start + (end - start) * ((float)i / (float)steps);
      fgfx_point_t p =
        {
          (int32_t)lroundf(cx + cosf(t) * radius),
          (int32_t)lroundf(cy + sinf(t) * radius)
        };
      count = append_point_unique(points, count, capacity, p);
    }

  return count;
}

static size_t rounded_rect_radii_points(fgfx_rect_t rect,
                                        fgfx_corner_radii_t radii,
                                        fgfx_point_t *points,
                                        size_t capacity)
{
  const float pi = 3.14159265358979323846f;
  size_t count = 0;
  int steps = 5;

  rect = fgfx_rect_normalize(rect);
  radii = clamp_corner_radii(rect, radii);
  count = append_point_unique(points, count, capacity,
                              (fgfx_point_t){rect.x + radii.top_left,
                                             rect.y});
  count = append_point_unique(points, count, capacity,
                              (fgfx_point_t){rect.x + rect.w -
                                             radii.top_right, rect.y});
  count = append_arc(points, count, capacity,
                     (float)(rect.x + rect.w - radii.top_right),
                     (float)(rect.y + radii.top_right),
                     (float)radii.top_right, -pi * 0.5f, 0.0f, steps);
  count = append_point_unique(points, count, capacity,
                              (fgfx_point_t){rect.x + rect.w,
                                             rect.y + rect.h -
                                             radii.bottom_right});
  count = append_arc(points, count, capacity,
                     (float)(rect.x + rect.w - radii.bottom_right),
                     (float)(rect.y + rect.h - radii.bottom_right),
                     (float)radii.bottom_right, 0.0f, pi * 0.5f, steps);
  count = append_point_unique(points, count, capacity,
                              (fgfx_point_t){rect.x + radii.bottom_left,
                                             rect.y + rect.h});
  count = append_arc(points, count, capacity,
                     (float)(rect.x + radii.bottom_left),
                     (float)(rect.y + rect.h - radii.bottom_left),
                     (float)radii.bottom_left, pi * 0.5f, pi, steps);
  count = append_point_unique(points, count, capacity,
                              (fgfx_point_t){rect.x,
                                             rect.y + radii.top_left});
  count = append_arc(points, count, capacity,
                     (float)(rect.x + radii.top_left),
                     (float)(rect.y + radii.top_left),
                     (float)radii.top_left, pi, pi * 1.5f, steps);
  return count;
}

static void op_stroke_rounded_rect_radii_styled(
                                  fgfx_surface_t *target,
                                  const soft_state_t *st,
                                  fgfx_rect_t rect,
                                  fgfx_corner_radii_t radii,
                                  const fgfx_stroke_style_t *style,
                                  fgfx_color_t color, fgfx_blend_t blend,
                                  fgfx_diagnostics_t *diag)
{
  fgfx_point_t points[64];
  size_t count;

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return;
    }

  count = rounded_rect_radii_points(rect, radii, points, 64);
  op_stroke_path_styled(target, st, points, count, true, style, color, blend,
                        diag);
}

static void op_stroke_ellipse_styled(fgfx_surface_t *target,
                                     const soft_state_t *st,
                                     fgfx_rect_t rect,
                                     const fgfx_stroke_style_t *style,
                                     fgfx_color_t color,
                                     fgfx_blend_t blend,
                                     fgfx_diagnostics_t *diag)
{
  const float pi = 3.14159265358979323846f;
  fgfx_point_t points[64];
  size_t count = 0;
  int i;
  int steps = 40;
  float cx;
  float cy;
  float rx;
  float ry;

  rect = fgfx_rect_normalize(rect);
  if (fgfx_rect_is_empty(rect))
    {
      return;
    }

  cx = (float)rect.x + (float)rect.w * 0.5f;
  cy = (float)rect.y + (float)rect.h * 0.5f;
  rx = (float)rect.w * 0.5f;
  ry = (float)rect.h * 0.5f;
  for (i = 0; i < steps; i++)
    {
      float t = ((float)i / (float)steps) * 2.0f * pi;
      fgfx_point_t p =
        {
          (int32_t)lroundf(cx + cosf(t) * rx),
          (int32_t)lroundf(cy + sinf(t) * ry)
        };
      count = append_point_unique(points, count, 64, p);
    }

  op_stroke_path_styled(target, st, points, count, true, style, color, blend,
                        diag);
}

static void op_fill_path_points(fgfx_surface_t *target, const soft_state_t *st,
                                const fgfx_point_t *points, size_t count,
                                fgfx_color_t color, fgfx_blend_t blend,
                                fgfx_diagnostics_t *diag)
{
  int32_t min_x = points[0].x;
  int32_t max_x = points[0].x;
  int32_t min_y = points[0].y;
  int32_t max_y = points[0].y;
  int32_t x;
  int32_t y;
  size_t i;

  for (i = 1; i < count; i++)
    {
      if (points[i].x < min_x)
        {
          min_x = points[i].x;
        }
      if (points[i].x > max_x)
        {
          max_x = points[i].x;
        }
      if (points[i].y < min_y)
        {
          min_y = points[i].y;
        }
      if (points[i].y > max_y)
        {
          max_y = points[i].y;
        }
    }

  {
    fgfx_rect_t bounds = {min_x, min_y, max_x - min_x + 1,
                          max_y - min_y + 1};
    bounds = clip_rect_state(bounds, target, st);
    min_x = bounds.x;
    min_y = bounds.y;
    max_x = bounds.x + bounds.w - 1;
    max_y = bounds.y + bounds.h - 1;
  }

  for (y = min_y; y <= max_y; y++)
    {
      for (x = min_x; x <= max_x; x++)
        {
          if (point_in_path(points, count, x, y))
            {
              write_pixel_state(target, st, x, y, color, blend,
                                FGFX_ALPHA_STRAIGHT);
              diag->pixels_touched++;
            }
        }
    }
}

static void op_fill_path(fgfx_surface_t *target, const soft_state_t *st,
                         const fgfx_command_t *cmd, fgfx_diagnostics_t *diag)
{
  const fgfx_point_t *points = cmd->u.fill_path.points;
  size_t count = cmd->u.fill_path.point_count;
  fgfx_point_t transformed[64];
  size_t i;

  if (count < 3)
    {
      return;
    }

  if (st != NULL)
    {
      if (!st->invertible)
        {
          return;
        }

      if (count > 64)
        {
          return;
        }

      for (i = 0; i < count; i++)
        {
          transformed[i] = transform_point(st, points[i]);
        }

      points = transformed;
    }

  op_fill_path_points(target, st, points, count, cmd->u.fill_path.color,
                      cmd->u.fill_path.blend, diag);
}

static void op_stroke_path(fgfx_surface_t *target, const soft_state_t *st,
                           const fgfx_command_t *cmd, fgfx_diagnostics_t *diag)
{
  const fgfx_point_t *points = cmd->u.stroke_path.points;
  size_t count = cmd->u.stroke_path.point_count;
  fgfx_point_t transformed[64];
  size_t i;

  if (st != NULL)
    {
      if (!st->invertible)
        {
          return;
        }

      if (count > 64)
        {
          return;
        }

      for (i = 0; i < count; i++)
        {
          transformed[i] = transform_point(st, points[i]);
        }

      points = transformed;
    }

  for (i = 0; i + 1 < count; i++)
    {
      op_line(target, st, points[i].x, points[i].y, points[i + 1].x,
              points[i + 1].y, cmd->u.stroke_path.color,
              cmd->u.stroke_path.blend, diag);
    }

  if (cmd->u.stroke_path.closed)
    {
      op_line(target, st, points[count - 1].x, points[count - 1].y,
              points[0].x, points[0].y, cmd->u.stroke_path.color,
              cmd->u.stroke_path.blend, diag);
    }
}

