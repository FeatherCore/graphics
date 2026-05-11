#include "../../core/fgfx_internal.h"

#include <math.h>
#include <string.h>

#define FGFX_NEAR_CLIP_EPSILON 0.000001f
#define FGFX_CLIP_DISTANCE_EPSILON 0.000001f
#define FGFX_CLIP_POLY_MAX 16

typedef enum
{
  FGFX_CLIP_PLANE_W_MIN = 0,
  FGFX_CLIP_PLANE_LEFT,
  FGFX_CLIP_PLANE_RIGHT,
  FGFX_CLIP_PLANE_BOTTOM,
  FGFX_CLIP_PLANE_TOP,
  FGFX_CLIP_PLANE_NEAR_Z,
  FGFX_CLIP_PLANE_FAR_Z,
  FGFX_CLIP_PLANE_COUNT
} clip_plane_t;

typedef struct
{
  float x;
  float y;
  float z;
  float w;
  float u;
  float v;
  fgfx_color_t color;
  fgfx_color_t light;
} clip_vertex_t;

typedef struct
{
  float x;
  float y;
  float z;
  float z01;
  float inv_w;
  float u;
  float v;
  fgfx_color_t color;
  fgfx_color_t light;
} soft_vertex_t;

typedef struct
{
  fgfx_2d_state_t state;
  fgfx_transform2d_t inverse;
  bool invertible;
} soft_state_t;

typedef struct
{
  fgfx_surface_t surface;
  fgfx_surface_t *parent;
  soft_state_t parent_state;
  size_t parent_state_depth;
  fgfx_rect_t bounds;
  uint8_t opacity;
  fgfx_blend_t blend;
  size_t arena_mark;
  size_t arena_bytes;
  bool active;
} soft_layer_t;

static bool center_inside_rect(int64_t sx_center, int64_t sy_center,
                               fgfx_rect_t rect);

static uint8_t clamp_u8(int value)
{
  if (value < 0)
    {
      return 0;
    }

  if (value > 255)
    {
      return 255;
    }

  return (uint8_t)value;
}

static int bytes_per_pixel(fgfx_format_t format)
{
  switch (format)
    {
      case FGFX_FORMAT_RGBA8888:
      case FGFX_FORMAT_ARGB8888:
        return 4;
      case FGFX_FORMAT_RGB565:
        return 2;
      case FGFX_FORMAT_A8:
        return 1;
      default:
        return 0;
    }
}

static bool valid_surface(const fgfx_surface_t *surface)
{
  uint32_t min_stride;
  int bpp;

  if (surface == NULL || surface->pixels == NULL ||
      surface->width == 0 || surface->height == 0)
    {
      return false;
    }

  bpp = bytes_per_pixel(surface->format);
  if (bpp == 0)
    {
      return false;
    }

  min_stride = surface->width * (uint32_t)bpp;
  return surface->stride >= min_stride;
}

static fgfx_color_t read_pixel(const fgfx_surface_t *surface, int32_t x,
                               int32_t y)
{
  const uint8_t *p;
  uint16_t rgb565;
  fgfx_color_t color = {0, 0, 0, 0};

  if (!valid_surface(surface) || x < 0 || y < 0 ||
      x >= (int32_t)surface->width || y >= (int32_t)surface->height)
    {
      return color;
    }

  p = surface->pixels + (uint32_t)y * surface->stride +
      (uint32_t)x * (uint32_t)bytes_per_pixel(surface->format);

  switch (surface->format)
    {
      case FGFX_FORMAT_RGBA8888:
        color.r = p[0];
        color.g = p[1];
        color.b = p[2];
        color.a = p[3];
        break;

      case FGFX_FORMAT_ARGB8888:
        color.a = p[0];
        color.r = p[1];
        color.g = p[2];
        color.b = p[3];
        break;

      case FGFX_FORMAT_RGB565:
        rgb565 = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
        color.r = (uint8_t)((((rgb565 >> 11) & 0x1f) * 255) / 31);
        color.g = (uint8_t)((((rgb565 >> 5) & 0x3f) * 255) / 63);
        color.b = (uint8_t)(((rgb565 & 0x1f) * 255) / 31);
        color.a = 255;
        break;

      case FGFX_FORMAT_A8:
        color.r = 255;
        color.g = 255;
        color.b = 255;
        color.a = p[0];
        break;
    }

  return color;
}

static void write_pixel_raw(fgfx_surface_t *surface, int32_t x, int32_t y,
                            fgfx_color_t color)
{
  uint8_t *p;
  uint16_t rgb565;

  if (!valid_surface(surface) || x < 0 || y < 0 ||
      x >= (int32_t)surface->width || y >= (int32_t)surface->height)
    {
      return;
    }

  p = surface->pixels + (uint32_t)y * surface->stride +
      (uint32_t)x * (uint32_t)bytes_per_pixel(surface->format);

  switch (surface->format)
    {
      case FGFX_FORMAT_RGBA8888:
        p[0] = color.r;
        p[1] = color.g;
        p[2] = color.b;
        p[3] = color.a;
        break;

      case FGFX_FORMAT_ARGB8888:
        p[0] = color.a;
        p[1] = color.r;
        p[2] = color.g;
        p[3] = color.b;
        break;

      case FGFX_FORMAT_RGB565:
        rgb565 = (uint16_t)(((color.r * 31 + 127) / 255) << 11) |
                 (uint16_t)(((color.g * 63 + 127) / 255) << 5) |
                 (uint16_t)((color.b * 31 + 127) / 255);
        p[0] = (uint8_t)(rgb565 & 0xff);
        p[1] = (uint8_t)(rgb565 >> 8);
        break;

      case FGFX_FORMAT_A8:
        p[0] = color.a;
        break;
    }
}

static fgfx_color_t blend_pixel(fgfx_color_t src, fgfx_color_t dst,
                                fgfx_blend_t blend,
                                fgfx_alpha_mode_t alpha_mode)
{
  int sa;
  int inv_sa;
  fgfx_color_t out;

  switch (blend)
    {
      case FGFX_BLEND_REPLACE:
        return src;

      case FGFX_BLEND_ADD:
        out.r = clamp_u8((int)src.r + (int)dst.r);
        out.g = clamp_u8((int)src.g + (int)dst.g);
        out.b = clamp_u8((int)src.b + (int)dst.b);
        out.a = clamp_u8((int)src.a + (int)dst.a);
        return out;

      case FGFX_BLEND_SRC_OVER:
      default:
        sa = src.a;
        inv_sa = 255 - sa;
        if (alpha_mode == FGFX_ALPHA_PREMULTIPLIED)
          {
            out.r = clamp_u8((int)src.r + ((int)dst.r * inv_sa + 127) / 255);
            out.g = clamp_u8((int)src.g + ((int)dst.g * inv_sa + 127) / 255);
            out.b = clamp_u8((int)src.b + ((int)dst.b * inv_sa + 127) / 255);
          }
        else
          {
            out.r = clamp_u8(((int)src.r * sa + (int)dst.r * inv_sa + 127) / 255);
            out.g = clamp_u8(((int)src.g * sa + (int)dst.g * inv_sa + 127) / 255);
            out.b = clamp_u8(((int)src.b * sa + (int)dst.b * inv_sa + 127) / 255);
          }

        out.a = clamp_u8(sa + ((int)dst.a * inv_sa + 127) / 255);
        return out;
    }
}

static fgfx_color_t apply_opacity(fgfx_color_t color, uint8_t opacity,
                                  fgfx_blend_t blend,
                                  fgfx_alpha_mode_t alpha_mode)
{
  if (opacity == 255)
    {
      return color;
    }

  if (blend == FGFX_BLEND_ADD || alpha_mode == FGFX_ALPHA_PREMULTIPLIED)
    {
      color.r = (uint8_t)(((int)color.r * opacity + 127) / 255);
      color.g = (uint8_t)(((int)color.g * opacity + 127) / 255);
      color.b = (uint8_t)(((int)color.b * opacity + 127) / 255);
    }

  color.a = (uint8_t)(((int)color.a * opacity + 127) / 255);
  return color;
}

static void write_pixel(fgfx_surface_t *surface, int32_t x, int32_t y,
                        fgfx_color_t color, fgfx_blend_t blend,
                        fgfx_alpha_mode_t alpha_mode)
{
  fgfx_color_t dst;

  if (blend == FGFX_BLEND_REPLACE)
    {
      write_pixel_raw(surface, x, y, color);
      return;
    }

  dst = read_pixel(surface, x, y);
  write_pixel_raw(surface, x, y, blend_pixel(color, dst, blend, alpha_mode));
}

static bool point_in_rect_i32(int32_t x, int32_t y, fgfx_rect_t rect)
{
  return x >= rect.x && y >= rect.y &&
         x < rect.x + rect.w && y < rect.y + rect.h;
}

static void write_pixel_state(fgfx_surface_t *surface, const soft_state_t *st,
                              int32_t x, int32_t y, fgfx_color_t color,
                              fgfx_blend_t blend,
                              fgfx_alpha_mode_t alpha_mode)
{
  if (st != NULL && !point_in_rect_i32(x, y, st->state.clip))
    {
      return;
    }

  if (st != NULL)
    {
      color = apply_opacity(color, st->state.opacity, blend, alpha_mode);
    }

  write_pixel(surface, x, y, color, blend, alpha_mode);
}

static void write_pixel_masked(fgfx_surface_t *surface, int32_t x, int32_t y,
                               fgfx_color_t color, fgfx_blend_t blend,
                               uint8_t mask)
{
  fgfx_color_t dst;
  fgfx_color_t out;

  if (mask == FGFX_COLOR_WRITE_ALL)
    {
      write_pixel(surface, x, y, color, blend, FGFX_ALPHA_STRAIGHT);
      return;
    }

  dst = read_pixel(surface, x, y);
  out = blend_pixel(color, dst, blend, FGFX_ALPHA_STRAIGHT);

  if ((mask & FGFX_COLOR_WRITE_R) == 0)
    {
      out.r = dst.r;
    }
  if ((mask & FGFX_COLOR_WRITE_G) == 0)
    {
      out.g = dst.g;
    }
  if ((mask & FGFX_COLOR_WRITE_B) == 0)
    {
      out.b = dst.b;
    }
  if ((mask & FGFX_COLOR_WRITE_A) == 0)
    {
      out.a = dst.a;
    }

  write_pixel_raw(surface, x, y, out);
}

static fgfx_rect_t clip_rect(fgfx_rect_t rect, const fgfx_surface_t *target)
{
  int32_t x0 = rect.x < 0 ? 0 : rect.x;
  int32_t y0 = rect.y < 0 ? 0 : rect.y;
  int32_t x1 = rect.x + rect.w;
  int32_t y1 = rect.y + rect.h;

  if (x1 > (int32_t)target->width)
    {
      x1 = (int32_t)target->width;
    }

  if (y1 > (int32_t)target->height)
    {
      y1 = (int32_t)target->height;
    }

  if (x1 < x0)
    {
      x1 = x0;
    }

  if (y1 < y0)
    {
      y1 = y0;
    }

  rect.x = x0;
  rect.y = y0;
  rect.w = x1 - x0;
  rect.h = y1 - y0;
  return rect;
}

static fgfx_rect_t clip_rect_state(fgfx_rect_t rect,
                                   const fgfx_surface_t *target,
                                   const soft_state_t *st)
{
  rect = clip_rect(rect, target);
  if (st != NULL)
    {
      rect = fgfx_rect_intersection(rect, st->state.clip);
    }

  return rect;
}

static void soft_state_init(soft_state_t *st, const fgfx_surface_t *target)
{
  st->state = fgfx_2d_state_default();
  st->state.clip = clip_rect((fgfx_rect_t){0, 0, (int32_t)target->width,
                                           (int32_t)target->height},
                             target);
  st->state.transform = fgfx_transform2d_identity();
  st->state.opacity = 255;
  st->inverse = fgfx_transform2d_identity();
  st->invertible = true;
}

static void soft_state_update_inverse(soft_state_t *st)
{
  st->invertible = fgfx_transform2d_invert(st->state.transform,
                                           &st->inverse);
}

static fgfx_status_t soft_apply_state_command(const fgfx_command_t *cmd,
                                              const fgfx_surface_t *target,
                                              soft_state_t *st,
                                              soft_state_t *stack,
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

        stack[(*depth)++] = *st;
        return FGFX_OK;

      case FGFX_CMD_POP_STATE:
        if (*depth == 0)
          {
            return FGFX_ERR_INVALID;
          }

        *st = stack[--(*depth)];
        return FGFX_OK;

      case FGFX_CMD_CLIP_RECT:
        clip = fgfx_transform2d_rect_bounds(st->state.transform,
                                            cmd->u.clip_rect.rect);
        st->state.clip = fgfx_rect_intersection(st->state.clip,
                                                clip_rect(clip, target));
        return FGFX_OK;

      case FGFX_CMD_SET_TRANSFORM:
        st->state.transform = cmd->u.transform.transform;
        soft_state_update_inverse(st);
        return FGFX_OK;

      case FGFX_CMD_CONCAT_TRANSFORM:
        st->state.transform =
          fgfx_transform2d_multiply(st->state.transform,
                                    cmd->u.transform.transform);
        soft_state_update_inverse(st);
        return FGFX_OK;

      case FGFX_CMD_RESET_TRANSFORM:
        st->state.transform = fgfx_transform2d_identity();
        soft_state_update_inverse(st);
        return FGFX_OK;

      case FGFX_CMD_SET_OPACITY:
        st->state.opacity = cmd->u.set_opacity.opacity;
        return FGFX_OK;

      default:
        return FGFX_ERR_UNSUPPORTED;
    }
}

static bool soft_is_state_command(const fgfx_command_t *cmd)
{
  return cmd != NULL && cmd->kind >= FGFX_CMD_PUSH_STATE;
}

static fgfx_transform2d_t soft_translation_transform(int32_t x, int32_t y)
{
  fgfx_transform2d_t transform = fgfx_transform2d_identity();

  transform.m02 = x << 16;
  transform.m12 = y << 16;
  return transform;
}

static void soft_state_shift_to_layer(soft_state_t *state,
                                      fgfx_rect_t bounds)
{
  fgfx_transform2d_t shift =
    soft_translation_transform(-bounds.x, -bounds.y);

  state->state.clip.x -= bounds.x;
  state->state.clip.y -= bounds.y;
  state->state.clip = fgfx_rect_intersection(
    state->state.clip, (fgfx_rect_t){0, 0, bounds.w, bounds.h});
  state->state.transform =
    fgfx_transform2d_multiply(shift, state->state.transform);
  soft_state_update_inverse(state);
}

static fgfx_status_t soft_layer_alloc(fgfx_layer_workspace_t *workspace,
                                      size_t bytes,
                                      uint8_t **pixels,
                                      size_t *mark)
{
  if (workspace == NULL || workspace->pixels == NULL || pixels == NULL ||
      mark == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  if (bytes > workspace->pixel_capacity ||
      workspace->used > workspace->pixel_capacity - bytes)
    {
      workspace->overflow = true;
      return FGFX_ERR_NOMEM;
    }

  *mark = workspace->used;
  *pixels = workspace->pixels + workspace->used;
  workspace->used += bytes;
  if (workspace->used > workspace->high_watermark)
    {
      workspace->high_watermark = workspace->used;
    }

  return FGFX_OK;
}

static fgfx_status_t soft_begin_layer(const fgfx_command_t *cmd,
                                      fgfx_surface_t **current_target,
                                      soft_state_t *state,
                                      soft_layer_t *layers,
                                      size_t *layer_depth,
                                      size_t state_depth,
                                      fgfx_layer_workspace_t *workspace)
{
  soft_layer_t *layer;
  fgfx_rect_t bounds;
  int bpp;
  size_t bytes;
  uint8_t *pixels;
  size_t mark;

  if (cmd == NULL || current_target == NULL || *current_target == NULL ||
      state == NULL || layers == NULL || layer_depth == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (*layer_depth >= FGFX_LAYER_STACK_MAX)
    {
      return FGFX_ERR_OVERFLOW;
    }

  layer = &layers[(*layer_depth)++];
  memset(layer, 0, sizeof(*layer));
  layer->parent = *current_target;
  layer->parent_state = *state;
  layer->parent_state_depth = state_depth;
  layer->bounds = cmd->u.begin_layer.bounds;
  layer->opacity = cmd->u.begin_layer.opacity;
  layer->blend = cmd->u.begin_layer.blend;
  layer->arena_mark = workspace == NULL ? 0 : workspace->used;

  bounds = fgfx_transform2d_rect_bounds(state->state.transform,
                                        cmd->u.begin_layer.bounds);
  bounds = clip_rect_state(bounds, *current_target, state);
  layer->bounds = bounds;
  if (fgfx_rect_is_empty(bounds))
    {
      layer->active = false;
      return FGFX_OK;
    }

  bpp = bytes_per_pixel((*current_target)->format);
  if (bpp <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  bytes = (size_t)bounds.w * (size_t)bounds.h * (size_t)bpp;
  if (soft_layer_alloc(workspace, bytes, &pixels, &mark) != FGFX_OK)
    {
      return FGFX_ERR_NOMEM;
    }

  memset(pixels, 0, bytes);
  layer->active = true;
  layer->arena_mark = mark;
  layer->arena_bytes = bytes;
  layer->surface.width = (uint32_t)bounds.w;
  layer->surface.height = (uint32_t)bounds.h;
  layer->surface.stride = (uint32_t)bounds.w * (uint32_t)bpp;
  layer->surface.format = (*current_target)->format;
  layer->surface.pixels = pixels;
  layer->surface.depth = NULL;
  layer->surface.depth_stride = 0;
  layer->surface.stencil = NULL;
  layer->surface.stencil_stride = 0;
  layer->surface.state = 0;

  *current_target = &layer->surface;
  *state = layer->parent_state;
  soft_state_shift_to_layer(state, bounds);
  return FGFX_OK;
}

static void soft_composite_layer(fgfx_surface_t *parent,
                                 const soft_layer_t *layer,
                                 fgfx_diagnostics_t *diag)
{
  int32_t x;
  int32_t y;

  if (parent == NULL || layer == NULL || !layer->active)
    {
      return;
    }

  for (y = 0; y < (int32_t)layer->surface.height; y++)
    {
      for (x = 0; x < (int32_t)layer->surface.width; x++)
        {
          fgfx_color_t color = read_pixel(&layer->surface, x, y);

          if (layer->opacity != 255)
            {
              color.a = (uint8_t)(((uint16_t)color.a *
                                    (uint16_t)layer->opacity + 127u) /
                                   255u);
            }

          if (color.a == 0 && layer->blend != FGFX_BLEND_REPLACE)
            {
              continue;
            }

          write_pixel(parent, layer->bounds.x + x, layer->bounds.y + y,
                      color, layer->blend, FGFX_ALPHA_STRAIGHT);
        }
    }

  if (diag != NULL)
    {
      diag->pixels_touched +=
        (uint64_t)layer->surface.width * (uint64_t)layer->surface.height;
    }
}

static fgfx_status_t soft_end_layer(fgfx_surface_t **current_target,
                                    soft_state_t *state,
                                    soft_layer_t *layers,
                                    size_t *layer_depth,
                                    size_t *state_depth,
                                    fgfx_layer_workspace_t *workspace,
                                    fgfx_diagnostics_t *diag)
{
  soft_layer_t layer;

  if (current_target == NULL || state == NULL || layers == NULL ||
      layer_depth == NULL || state_depth == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (*layer_depth == 0)
    {
      return FGFX_ERR_INVALID;
    }

  layer = layers[--(*layer_depth)];
  *current_target = layer.parent;
  *state = layer.parent_state;
  *state_depth = layer.parent_state_depth;

  if (layer.active)
    {
      soft_composite_layer(layer.parent, &layer, diag);
    }

  if (workspace != NULL)
    {
      workspace->used = layer.arena_mark;
    }

  return FGFX_OK;
}

static int64_t fixed_center_x(const fgfx_transform2d_t *transform,
                              int32_t x, int32_t y)
{
  int64_t px = ((int64_t)x << 16) + 0x8000;
  int64_t py = ((int64_t)y << 16) + 0x8000;

  return (((int64_t)transform->m00 * px) >> 16) +
         (((int64_t)transform->m01 * py) >> 16) +
         transform->m02;
}

static int64_t fixed_center_y(const fgfx_transform2d_t *transform,
                              int32_t x, int32_t y)
{
  int64_t px = ((int64_t)x << 16) + 0x8000;
  int64_t py = ((int64_t)y << 16) + 0x8000;

  return (((int64_t)transform->m10 * px) >> 16) +
         (((int64_t)transform->m11 * py) >> 16) +
         transform->m12;
}

static int32_t fixed_center_to_pixel(int64_t value)
{
  return (int32_t)((value - 0x8000) >> 16);
}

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

static fgfx_rect_t effective_viewport(const fgfx_surface_t *target,
                                      const fgfx_3d_state_t *state)
{
  fgfx_rect_t rect;

  if (state->viewport.w <= 0 || state->viewport.h <= 0)
    {
      rect = (fgfx_rect_t){0, 0, (int32_t)target->width,
                           (int32_t)target->height};
    }
  else
    {
      rect = (fgfx_rect_t){state->viewport.x, state->viewport.y,
                           state->viewport.w, state->viewport.h};
    }

  return clip_rect(rect, target);
}

static fgfx_rect_t effective_3d_clip(const fgfx_surface_t *target,
                                     const soft_state_t *st,
                                     const fgfx_3d_state_t *state)
{
  fgfx_rect_t clip = effective_viewport(target, state);

  if (st != NULL)
    {
      clip = fgfx_rect_intersection(clip, st->state.clip);
    }

  return clip_rect(clip, target);
}

static const fgfx_3d_state_t *draw_cmd_state(const fgfx_command_t *cmd)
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

static const float *draw_cmd_mvp(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.mvp;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.mvp;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.mvp;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.mvp;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.mvp;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.mvp;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.mvp;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.mvp;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.mvp;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.mvp;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.mvp;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return cmd->u.draw_vertices.mvp;
    }
}

static const fgfx_transform3d_t *draw_cmd_transform(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return &cmd->u.draw_vertices_transform.transform;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return &cmd->u.draw_mesh_transform.transform;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return &cmd->u.draw_vertices_material_transform.transform;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return &cmd->u.draw_mesh_material_transform.transform;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return &cmd->u.draw_vertex_array_transform.transform;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return &cmd->u.draw_vertex_array_material_transform.transform;
      default:
        return NULL;
    }
}

static fgfx_primitive_t draw_cmd_primitive(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.mesh->primitive;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.primitive;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.mesh->primitive;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.primitive;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.mesh->primitive;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.primitive;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.mesh->primitive;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.array->primitive;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.array->primitive;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.array->primitive;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.array->primitive;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return cmd->u.draw_vertices.primitive;
    }
}

static const fgfx_vertex_t *draw_cmd_vertices(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.mesh->vertex_buffer.vertices;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.vertices;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.mesh->vertex_buffer.vertices;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.vertices;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.mesh->vertex_buffer.vertices;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.vertices;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.mesh->vertex_buffer.vertices;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return cmd->u.draw_vertices.vertices;
    }
}

static size_t draw_cmd_vertex_count(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.mesh->vertex_buffer.vertex_count;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.vertex_count;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.mesh->vertex_buffer.vertex_count;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.vertex_count;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.mesh->vertex_buffer.vertex_count;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.vertex_count;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.mesh->vertex_buffer.vertex_count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.array->vertex_count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.array->vertex_count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.array->vertex_count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.array->vertex_count;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return cmd->u.draw_vertices.vertex_count;
    }
}

static const fgfx_vertex_array_t *draw_cmd_vertex_array(
                                      const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.array;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.array;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.array;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.array;
      default:
        return NULL;
    }
}

static float read_float_unaligned(const uint8_t *src)
{
  float value;
  memcpy(&value, src, sizeof(value));
  return value;
}

static uint8_t float_unorm_to_u8(float value)
{
  if (value <= 0.0f)
    {
      return 0;
    }
  if (value >= 1.0f)
    {
      return 255;
    }

  return clamp_u8((int)lrintf(value * 255.0f));
}

static bool decode_vertex_array_vertex(const fgfx_vertex_array_t *array,
                                       uint32_t index,
                                       fgfx_vertex_t *out)
{
  size_t i;

  if (array == NULL || out == NULL || index >= array->vertex_count)
    {
      return false;
    }

  *out = (fgfx_vertex_t){0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                         {255, 255, 255, 255}, 0.0f, 0.0f, 1.0f};

  for (i = 0; i < array->attribute_count; i++)
    {
      const fgfx_vertex_attribute_desc_t *attr = &array->attributes[i];
      const fgfx_vertex_stream_t *stream;
      const uint8_t *src;
      float f0;
      float f1;
      float f2;
      float f3;

      if (attr->stream_index >= array->stream_count)
        {
          return false;
        }

      stream = &array->streams[attr->stream_index];
      if (stream->data == NULL || stream->stride == 0)
        {
          return false;
        }

      src = (const uint8_t *)stream->data + stream->stride * index +
            attr->offset;

      switch (attr->format)
        {
          case FGFX_VERTEX_FORMAT_FLOAT2:
            f0 = read_float_unaligned(src);
            f1 = read_float_unaligned(src + sizeof(float));
            if (attr->attribute == FGFX_VERTEX_ATTR_POSITION)
              {
                out->x = f0;
                out->y = f1;
                out->z = 0.0f;
                out->w = 1.0f;
              }
            else if (attr->attribute == FGFX_VERTEX_ATTR_TEXCOORD0)
              {
                out->u = f0;
                out->v = f1;
              }
            break;

          case FGFX_VERTEX_FORMAT_FLOAT3:
            f0 = read_float_unaligned(src);
            f1 = read_float_unaligned(src + sizeof(float));
            f2 = read_float_unaligned(src + sizeof(float) * 2u);
            if (attr->attribute == FGFX_VERTEX_ATTR_POSITION)
              {
                out->x = f0;
                out->y = f1;
                out->z = f2;
                out->w = 1.0f;
              }
            else if (attr->attribute == FGFX_VERTEX_ATTR_NORMAL)
              {
                out->normal_x = f0;
                out->normal_y = f1;
                out->normal_z = f2;
              }
            break;

          case FGFX_VERTEX_FORMAT_FLOAT4:
            f0 = read_float_unaligned(src);
            f1 = read_float_unaligned(src + sizeof(float));
            f2 = read_float_unaligned(src + sizeof(float) * 2u);
            f3 = read_float_unaligned(src + sizeof(float) * 3u);
            if (attr->attribute == FGFX_VERTEX_ATTR_POSITION)
              {
                out->x = f0;
                out->y = f1;
                out->z = f2;
                out->w = f3;
              }
            else if (attr->attribute == FGFX_VERTEX_ATTR_COLOR0)
              {
                out->color = (fgfx_color_t){float_unorm_to_u8(f0),
                                            float_unorm_to_u8(f1),
                                            float_unorm_to_u8(f2),
                                            float_unorm_to_u8(f3)};
              }
            break;

          case FGFX_VERTEX_FORMAT_U8X4_UNORM:
            if (attr->attribute == FGFX_VERTEX_ATTR_COLOR0)
              {
                out->color = (fgfx_color_t){src[0], src[1], src[2],
                                            src[3]};
              }
            break;
        }
    }

  return true;
}

static bool draw_cmd_vertex_at(const fgfx_command_t *cmd, uint32_t index,
                               fgfx_vertex_t *out)
{
  const fgfx_vertex_array_t *array = draw_cmd_vertex_array(cmd);
  if (array != NULL)
    {
      return decode_vertex_array_vertex(array, index, out);
    }

  if (index >= draw_cmd_vertex_count(cmd) || out == NULL)
    {
      return false;
    }

  *out = draw_cmd_vertices(cmd)[index];
  return true;
}

static const fgfx_surface_t *draw_cmd_texture(const fgfx_command_t *cmd)
{
  const fgfx_material_t *material;

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.texture;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.texture;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.texture;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        material = cmd->u.draw_vertices_material.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        material = cmd->u.draw_mesh_material.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        material = cmd->u.draw_vertices_material_transform.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        material = cmd->u.draw_mesh_material_transform.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.texture;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        material = cmd->u.draw_vertex_array_material.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        material = cmd->u.draw_vertex_array_material_transform.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.texture;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return cmd->u.draw_vertices.texture;
    }
}

static const fgfx_material_t *draw_cmd_material(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.material;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.material;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.material;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.material;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.material;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.material;
      default:
        return NULL;
    }
}

static const fgfx_sampler_state_t *draw_cmd_sampler(const fgfx_command_t *cmd)
{
  const fgfx_material_t *material = draw_cmd_material(cmd);
  return material == NULL ? &draw_cmd_state(cmd)->sampler : &material->sampler;
}

static void normalize3(float *x, float *y, float *z)
{
  float len = sqrtf((*x) * (*x) + (*y) * (*y) + (*z) * (*z));
  if (len <= 0.000001f)
    {
      *x = 0.0f;
      *y = 0.0f;
      *z = 0.0f;
      return;
    }

  *x /= len;
  *y /= len;
  *z /= len;
}

static fgfx_color_t vertex_light_color(const fgfx_command_t *cmd,
                                       const fgfx_vertex_t *src)
{
  const fgfx_material_t *material = draw_cmd_material(cmd);
  const fgfx_3d_state_t *state = draw_cmd_state(cmd);
  const fgfx_transform3d_t *transform = draw_cmd_transform(cmd);
  float px = src->x;
  float py = src->y;
  float pz = src->z;
  float nx;
  float ny;
  float nz;
  float r;
  float g;
  float b;
  size_t i;

  if (material == NULL || material->shading == FGFX_MATERIAL_SHADING_UNLIT)
    {
      return (fgfx_color_t){255, 255, 255, 255};
    }

  nx = src->normal_x;
  ny = src->normal_y;
  nz = src->normal_z;
  if (fabsf(nx) <= 0.000001f && fabsf(ny) <= 0.000001f &&
      fabsf(nz) <= 0.000001f)
    {
      nz = 1.0f;
    }

  if (transform != NULL)
    {
      const float *m = transform->model;
      float w = src->w == 0.0f ? 1.0f : src->w;
      float wx = m[0] * src->x + m[4] * src->y + m[8] * src->z + m[12] * w;
      float wy = m[1] * src->x + m[5] * src->y + m[9] * src->z + m[13] * w;
      float wz = m[2] * src->x + m[6] * src->y + m[10] * src->z + m[14] * w;
      float ww = m[3] * src->x + m[7] * src->y + m[11] * src->z + m[15] * w;

      if (fabsf(ww) > 0.000001f)
        {
          wx /= ww;
          wy /= ww;
          wz /= ww;
        }

      px = wx;
      py = wy;
      pz = wz;

      if (transform->has_normal_matrix)
        {
          const float *n = transform->normal_matrix;
          float tx = n[0] * nx + n[3] * ny + n[6] * nz;
          float ty = n[1] * nx + n[4] * ny + n[7] * nz;
          float tz = n[2] * nx + n[5] * ny + n[8] * nz;
          nx = tx;
          ny = ty;
          nz = tz;
        }
    }

  normalize3(&nx, &ny, &nz);

  r = (float)state->ambient_light.r / 255.0f;
  g = (float)state->ambient_light.g / 255.0f;
  b = (float)state->ambient_light.b / 255.0f;

  for (i = 0; i < state->light_count && i < FGFX_LIGHT_MAX; i++)
    {
      const fgfx_light_t *light = &state->lights[i];
      float lx = light->x;
      float ly = light->y;
      float lz = light->z;
      float attenuation = 1.0f;
      float diffuse;

      if (light->type == FGFX_LIGHT_POINT)
        {
          float dx = lx - px;
          float dy = ly - py;
          float dz = lz - pz;
          float distance = sqrtf(dx * dx + dy * dy + dz * dz);
          if (light->range <= 0.0f || distance >= light->range)
            {
              continue;
            }

          attenuation = 1.0f - distance / light->range;
          lx = dx;
          ly = dy;
          lz = dz;
        }

      normalize3(&lx, &ly, &lz);
      diffuse = nx * lx + ny * ly + nz * lz;
      if (diffuse <= 0.0f)
        {
          continue;
        }

      r += ((float)light->color.r / 255.0f) * diffuse * attenuation;
      g += ((float)light->color.g / 255.0f) * diffuse * attenuation;
      b += ((float)light->color.b / 255.0f) * diffuse * attenuation;
    }

  if (r > 1.0f)
    {
      r = 1.0f;
    }
  if (g > 1.0f)
    {
      g = 1.0f;
    }
  if (b > 1.0f)
    {
      b = 1.0f;
    }

  return (fgfx_color_t){
    clamp_u8((int)lrintf(r * 255.0f)),
    clamp_u8((int)lrintf(g * 255.0f)),
    clamp_u8((int)lrintf(b * 255.0f)),
    255
  };
}

static size_t draw_cmd_index_count(const fgfx_command_t *cmd)
{
  if (cmd->kind == FGFX_CMD_DRAW_MESH)
    {
      return cmd->u.draw_mesh.mesh->index_buffer == NULL ?
             draw_cmd_vertex_count(cmd) :
             cmd->u.draw_mesh.mesh->index_buffer->index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM)
    {
      return cmd->u.draw_mesh_transform.mesh->index_buffer == NULL ?
             draw_cmd_vertex_count(cmd) :
             cmd->u.draw_mesh_transform.mesh->index_buffer->index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL)
    {
      return cmd->u.draw_mesh_material.mesh->index_buffer == NULL ?
             draw_cmd_vertex_count(cmd) :
             cmd->u.draw_mesh_material.mesh->index_buffer->index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM)
    {
      return cmd->u.draw_mesh_material_transform.mesh->index_buffer == NULL ?
             draw_cmd_vertex_count(cmd) :
             cmd->u.draw_mesh_material_transform.mesh->index_buffer->index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM)
    {
      const fgfx_vertex_array_t *array = draw_cmd_vertex_array(cmd);
      return array->index_buffer == NULL ? draw_cmd_vertex_count(cmd) :
             array->index_buffer->index_count;
    }

  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL)
    {
      return cmd->u.draw_vertices_material.indices == NULL ?
             cmd->u.draw_vertices_material.vertex_count :
             cmd->u.draw_vertices_material.index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_TRANSFORM)
    {
      return cmd->u.draw_vertices_transform.indices == NULL ?
             cmd->u.draw_vertices_transform.vertex_count :
             cmd->u.draw_vertices_transform.index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM)
    {
      return cmd->u.draw_vertices_material_transform.indices == NULL ?
             cmd->u.draw_vertices_material_transform.vertex_count :
             cmd->u.draw_vertices_material_transform.index_count;
    }

  return cmd->u.draw_vertices.indices == NULL ?
         cmd->u.draw_vertices.vertex_count : cmd->u.draw_vertices.index_count;
}

static clip_vertex_t make_clip_vertex(const fgfx_command_t *cmd,
                                      const fgfx_vertex_t *src)
{
  const float *m = draw_cmd_mvp(cmd);
  float x = src->x;
  float y = src->y;
  float z = src->z;
  float w = src->w == 0.0f ? 1.0f : src->w;
  clip_vertex_t out;

  out.x = m[0] * x + m[4] * y + m[8] * z + m[12] * w;
  out.y = m[1] * x + m[5] * y + m[9] * z + m[13] * w;
  out.z = m[2] * x + m[6] * y + m[10] * z + m[14] * w;
  out.w = m[3] * x + m[7] * y + m[11] * z + m[15] * w;
  out.u = src->u;
  out.v = src->v;
  out.color = src->color;
  out.light = vertex_light_color(cmd, src);
  return out;
}

static clip_vertex_t lerp_clip_vertex(clip_vertex_t a, clip_vertex_t b,
                                      float t)
{
  clip_vertex_t out;

  out.x = a.x + (b.x - a.x) * t;
  out.y = a.y + (b.y - a.y) * t;
  out.z = a.z + (b.z - a.z) * t;
  out.w = a.w + (b.w - a.w) * t;
  out.u = a.u + (b.u - a.u) * t;
  out.v = a.v + (b.v - a.v) * t;
  out.color.r = clamp_u8((int)lrintf((float)a.color.r +
                                     ((float)b.color.r -
                                      (float)a.color.r) * t));
  out.color.g = clamp_u8((int)lrintf((float)a.color.g +
                                     ((float)b.color.g -
                                      (float)a.color.g) * t));
  out.color.b = clamp_u8((int)lrintf((float)a.color.b +
                                     ((float)b.color.b -
                                      (float)a.color.b) * t));
  out.color.a = clamp_u8((int)lrintf((float)a.color.a +
                                     ((float)b.color.a -
                                      (float)a.color.a) * t));
  out.light.r = clamp_u8((int)lrintf((float)a.light.r +
                                     ((float)b.light.r -
                                      (float)a.light.r) * t));
  out.light.g = clamp_u8((int)lrintf((float)a.light.g +
                                     ((float)b.light.g -
                                      (float)a.light.g) * t));
  out.light.b = clamp_u8((int)lrintf((float)a.light.b +
                                     ((float)b.light.b -
                                      (float)a.light.b) * t));
  out.light.a = 255;
  return out;
}

static float clip_plane_distance(clip_vertex_t v, clip_plane_t plane)
{
  switch (plane)
    {
      case FGFX_CLIP_PLANE_W_MIN:
        return v.w - FGFX_NEAR_CLIP_EPSILON;
      case FGFX_CLIP_PLANE_LEFT:
        return v.x + v.w;
      case FGFX_CLIP_PLANE_RIGHT:
        return v.w - v.x;
      case FGFX_CLIP_PLANE_BOTTOM:
        return v.y + v.w;
      case FGFX_CLIP_PLANE_TOP:
        return v.w - v.y;
      case FGFX_CLIP_PLANE_NEAR_Z:
        return v.z + v.w;
      case FGFX_CLIP_PLANE_FAR_Z:
      default:
        return v.w - v.z;
    }
}

static bool clip_vertex_projectable(clip_vertex_t v)
{
  return v.w >= FGFX_NEAR_CLIP_EPSILON;
}

static bool clip_vertex_inside_plane(clip_vertex_t v, clip_plane_t plane)
{
  if (plane == FGFX_CLIP_PLANE_W_MIN)
    {
      return clip_vertex_projectable(v);
    }

  return clip_plane_distance(v, plane) >= -FGFX_CLIP_DISTANCE_EPSILON;
}

static bool clip_plane_enabled(clip_plane_t plane, fgfx_depth_clip_mode_t mode)
{
  if ((plane == FGFX_CLIP_PLANE_NEAR_Z ||
       plane == FGFX_CLIP_PLANE_FAR_Z) &&
      mode != FGFX_DEPTH_CLIP_MODE_CANONICAL)
    {
      return false;
    }

  return true;
}

static bool clip_vertex_inside_frustum(clip_vertex_t v,
                                       fgfx_depth_clip_mode_t mode)
{
  int plane;

  for (plane = 0; plane < FGFX_CLIP_PLANE_COUNT; plane++)
    {
      if (!clip_plane_enabled((clip_plane_t)plane, mode))
        {
          continue;
        }

      if (!clip_vertex_inside_plane(v, (clip_plane_t)plane))
        {
          return false;
        }
    }

  return true;
}

static bool project_clip_vertex(const clip_vertex_t *src,
                                const fgfx_surface_t *target,
                                const fgfx_3d_state_t *state,
                                soft_vertex_t *dst)
{
  fgfx_rect_t viewport = effective_viewport(target, state);
  float inv_w;
  float z01;

  if (!clip_vertex_projectable(*src) || viewport.w <= 0 || viewport.h <= 0)
    {
      memset(dst, 0, sizeof(*dst));
      return false;
    }

  inv_w = 1.0f / src->w;
  z01 = src->z * inv_w * 0.5f + 0.5f;
  if (state->depth_clip_mode == FGFX_DEPTH_CLIP_MODE_CLAMP)
    {
      if (z01 < 0.0f)
        {
          z01 = 0.0f;
        }
      else if (z01 > 1.0f)
        {
          z01 = 1.0f;
        }
    }

  dst->x = (float)viewport.x +
           (src->x * inv_w * 0.5f + 0.5f) * (float)(viewport.w - 1);
  dst->y = (float)viewport.y +
           (0.5f - src->y * inv_w * 0.5f) * (float)(viewport.h - 1);
  dst->z01 = z01;
  dst->z = state->depth_min + z01 * (state->depth_max - state->depth_min);
  dst->inv_w = inv_w;
  dst->u = src->u * inv_w;
  dst->v = src->v * inv_w;
  dst->color = src->color;
  dst->light = src->light;
  return true;
}

static bool transform_vertex(const fgfx_command_t *cmd,
                             const fgfx_vertex_t *src,
                             const fgfx_surface_t *target,
                             soft_vertex_t *dst)
{
  const fgfx_3d_state_t *state = draw_cmd_state(cmd);
  clip_vertex_t clip = make_clip_vertex(cmd, src);
  if (!clip_vertex_inside_frustum(clip,
                                  state->depth_clip_mode))
    {
      memset(dst, 0, sizeof(*dst));
      return false;
    }

  return project_clip_vertex(&clip, target, state, dst);
}

static bool clip_segment_plane(clip_vertex_t *a, clip_vertex_t *b,
                               clip_plane_t plane)
{
  bool a_in = clip_vertex_inside_plane(*a, plane);
  bool b_in = clip_vertex_inside_plane(*b, plane);
  float da;
  float db;
  float denom;
  float t;

  if (!a_in && !b_in)
    {
      return false;
    }

  if (a_in && b_in)
    {
      return true;
    }

  da = clip_plane_distance(*a, plane);
  db = clip_plane_distance(*b, plane);
  denom = da - db;
  if (denom == 0.0f)
    {
      return false;
    }

  t = da / denom;
  if (t < 0.0f)
    {
      t = 0.0f;
    }
  else if (t > 1.0f)
    {
      t = 1.0f;
    }

  if (!a_in)
    {
      *a = lerp_clip_vertex(*a, *b, t);
    }
  else
    {
      *b = lerp_clip_vertex(*a, *b, t);
    }

  return true;
}

static bool clip_line_frustum(clip_vertex_t a, clip_vertex_t b,
                              fgfx_depth_clip_mode_t mode,
                              clip_vertex_t *out_a, clip_vertex_t *out_b)
{
  int plane;

  for (plane = 0; plane < FGFX_CLIP_PLANE_COUNT; plane++)
    {
      if (!clip_plane_enabled((clip_plane_t)plane, mode))
        {
          continue;
        }

      if (!clip_segment_plane(&a, &b, (clip_plane_t)plane))
        {
          return false;
        }
    }

  *out_a = a;
  *out_b = b;
  return true;
}

static size_t clip_polygon_plane(const clip_vertex_t *in, size_t in_count,
                                 clip_vertex_t *out, clip_plane_t plane)
{
  size_t count = 0;
  size_t i;

  for (i = 0; i < in_count; i++)
    {
      clip_vertex_t current = in[i];
      clip_vertex_t next = in[(i + 1) % in_count];
      bool current_in = clip_vertex_inside_plane(current, plane);
      bool next_in = clip_vertex_inside_plane(next, plane);

      if (current_in && next_in)
        {
          if (count < FGFX_CLIP_POLY_MAX)
            {
              out[count++] = next;
            }
        }
      else if (current_in && !next_in)
        {
          float da = clip_plane_distance(current, plane);
          float db = clip_plane_distance(next, plane);
          float denom = da - db;
          float t = denom == 0.0f ? 0.0f : da / denom;

          if (t < 0.0f)
            {
              t = 0.0f;
            }
          else if (t > 1.0f)
            {
              t = 1.0f;
            }

          if (count < FGFX_CLIP_POLY_MAX)
            {
              out[count++] = lerp_clip_vertex(current, next, t);
            }
        }
      else if (!current_in && next_in)
        {
          float da = clip_plane_distance(current, plane);
          float db = clip_plane_distance(next, plane);
          float denom = da - db;
          float t = denom == 0.0f ? 0.0f : da / denom;

          if (t < 0.0f)
            {
              t = 0.0f;
            }
          else if (t > 1.0f)
            {
              t = 1.0f;
            }

          if (count < FGFX_CLIP_POLY_MAX)
            {
              out[count++] = lerp_clip_vertex(current, next, t);
            }

          if (count < FGFX_CLIP_POLY_MAX)
            {
              out[count++] = next;
            }
        }
    }

  return count;
}

static size_t clip_triangle_frustum(const clip_vertex_t in[3],
                                    fgfx_depth_clip_mode_t mode,
                                    clip_vertex_t out[FGFX_CLIP_POLY_MAX])
{
  clip_vertex_t a[FGFX_CLIP_POLY_MAX];
  clip_vertex_t b[FGFX_CLIP_POLY_MAX];
  clip_vertex_t *src = a;
  clip_vertex_t *dst = b;
  size_t count = 3;
  int plane;
  size_t i;

  if (clip_vertex_inside_frustum(in[0], mode) &&
      clip_vertex_inside_frustum(in[1], mode) &&
      clip_vertex_inside_frustum(in[2], mode))
    {
      out[0] = in[0];
      out[1] = in[1];
      out[2] = in[2];
      return 3;
    }

  a[0] = in[0];
  a[1] = in[1];
  a[2] = in[2];

  for (plane = 0; plane < FGFX_CLIP_PLANE_COUNT; plane++)
    {
      if (!clip_plane_enabled((clip_plane_t)plane, mode))
        {
          continue;
        }

      count = clip_polygon_plane(src, count, dst, (clip_plane_t)plane);
      if (count < 3)
        {
          return 0;
        }

      {
        clip_vertex_t *tmp = src;
        src = dst;
        dst = tmp;
      }
    }

  for (i = 0; i < count; i++)
    {
      out[i] = src[i];
    }

  return count;
}

static float edge(float ax, float ay, float bx, float by, float px, float py)
{
  return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

static bool depth_pass(fgfx_surface_t *target, int32_t x, int32_t y,
                       float z, fgfx_depth_func_t func)
{
  float current;

  if (target->depth == NULL)
    {
      return true;
    }

  current = target->depth[(uint32_t)y * target->depth_stride + (uint32_t)x];
  switch (func)
    {
      case FGFX_DEPTH_LESS:
        return z < current;
      case FGFX_DEPTH_LEQUAL:
        return z <= current;
      case FGFX_DEPTH_EQUAL:
        return fabsf(z - current) <= 0.000001f;
      case FGFX_DEPTH_NOTEQUAL:
        return fabsf(z - current) > 0.000001f;
      case FGFX_DEPTH_GREATER:
        return z > current;
      case FGFX_DEPTH_GEQUAL:
        return z >= current;
      case FGFX_DEPTH_ALWAYS:
      default:
        return true;
    }
}

static void depth_write(fgfx_surface_t *target, int32_t x, int32_t y, float z)
{
  if (target->depth != NULL)
    {
      target->depth[(uint32_t)y * target->depth_stride + (uint32_t)x] = z;
    }
}

static bool compare_u8(uint8_t left, uint8_t right,
                       fgfx_compare_func_t func)
{
  switch (func)
    {
      case FGFX_COMPARE_EQUAL:
        return left == right;
      case FGFX_COMPARE_NOTEQUAL:
        return left != right;
      case FGFX_COMPARE_LESS:
        return left < right;
      case FGFX_COMPARE_LEQUAL:
        return left <= right;
      case FGFX_COMPARE_GREATER:
        return left > right;
      case FGFX_COMPARE_GEQUAL:
        return left >= right;
      case FGFX_COMPARE_ALWAYS:
      default:
        return true;
    }
}

static uint8_t stencil_read(const fgfx_surface_t *target, int32_t x,
                            int32_t y)
{
  if (target->stencil == NULL)
    {
      return 0;
    }

  return target->stencil[(uint32_t)y * target->stencil_stride +
                         (uint32_t)x];
}

static bool stencil_pass(const fgfx_surface_t *target, int32_t x, int32_t y,
                         const fgfx_stencil_state_t *state)
{
  uint8_t current;
  uint8_t reference;

  if (!state->enabled || target->stencil == NULL)
    {
      return true;
    }

  current = stencil_read(target, x, y) & state->read_mask;
  reference = state->reference & state->read_mask;
  return compare_u8(reference, current, state->func);
}

static uint8_t stencil_apply_op(uint8_t current, uint8_t reference,
                                uint8_t write_mask, fgfx_stencil_op_t op)
{
  uint8_t value;

  switch (op)
    {
      case FGFX_STENCIL_ZERO:
        value = 0;
        break;
      case FGFX_STENCIL_REPLACE:
        value = reference;
        break;
      case FGFX_STENCIL_INCR:
        value = current == 0xff ? 0xff : (uint8_t)(current + 1);
        break;
      case FGFX_STENCIL_DECR:
        value = current == 0 ? 0 : (uint8_t)(current - 1);
        break;
      case FGFX_STENCIL_INVERT:
        value = (uint8_t)~current;
        break;
      case FGFX_STENCIL_KEEP:
      default:
        value = current;
        break;
    }

  return (uint8_t)((current & (uint8_t)~write_mask) |
                   (value & write_mask));
}

static void stencil_update(fgfx_surface_t *target, int32_t x, int32_t y,
                           const fgfx_stencil_state_t *state,
                           fgfx_stencil_op_t op)
{
  uint8_t *slot;

  if (!state->enabled || target->stencil == NULL)
    {
      return;
    }

  slot = target->stencil + (uint32_t)y * target->stencil_stride +
         (uint32_t)x;
  *slot = stencil_apply_op(*slot, state->reference, state->write_mask, op);
}

static fgfx_color_t shade_triangle(const fgfx_command_t *cmd,
                                   const soft_vertex_t v[3],
                                   float w0, float w1, float w2)
{
  float iw = v[0].inv_w * w0 + v[1].inv_w * w1 + v[2].inv_w * w2;
  float inv_iw = iw == 0.0f ? 1.0f : 1.0f / iw;
  const fgfx_material_t *material = draw_cmd_material(cmd);
  fgfx_color_t color;
  fgfx_color_t light;

  color.r = clamp_u8((int)((v[0].color.r * w0 * v[0].inv_w +
                            v[1].color.r * w1 * v[1].inv_w +
                            v[2].color.r * w2 * v[2].inv_w) * inv_iw));
  color.g = clamp_u8((int)((v[0].color.g * w0 * v[0].inv_w +
                            v[1].color.g * w1 * v[1].inv_w +
                            v[2].color.g * w2 * v[2].inv_w) * inv_iw));
  color.b = clamp_u8((int)((v[0].color.b * w0 * v[0].inv_w +
                            v[1].color.b * w1 * v[1].inv_w +
                            v[2].color.b * w2 * v[2].inv_w) * inv_iw));
  color.a = clamp_u8((int)((v[0].color.a * w0 * v[0].inv_w +
                            v[1].color.a * w1 * v[1].inv_w +
                            v[2].color.a * w2 * v[2].inv_w) * inv_iw));

  if (material != NULL &&
      (material->mode == FGFX_MATERIAL_SOLID_COLOR ||
       material->mode == FGFX_MATERIAL_TEXTURED))
    {
      color = material->base_color;
    }
  else if (material != NULL &&
           material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR)
    {
      color.r = (uint8_t)(((int)color.r * material->base_color.r + 127) /
                          255);
      color.g = (uint8_t)(((int)color.g * material->base_color.g + 127) /
                          255);
      color.b = (uint8_t)(((int)color.b * material->base_color.b + 127) /
                          255);
      color.a = (uint8_t)(((int)color.a * material->base_color.a + 127) /
                          255);
    }

  if (material != NULL && material->shading == FGFX_MATERIAL_SHADING_LAMBERT)
    {
      light.r = clamp_u8((int)((v[0].light.r * w0 * v[0].inv_w +
                                v[1].light.r * w1 * v[1].inv_w +
                                v[2].light.r * w2 * v[2].inv_w) * inv_iw));
      light.g = clamp_u8((int)((v[0].light.g * w0 * v[0].inv_w +
                                v[1].light.g * w1 * v[1].inv_w +
                                v[2].light.g * w2 * v[2].inv_w) * inv_iw));
      light.b = clamp_u8((int)((v[0].light.b * w0 * v[0].inv_w +
                                v[1].light.b * w1 * v[1].inv_w +
                                v[2].light.b * w2 * v[2].inv_w) * inv_iw));

      color.r = (uint8_t)(((int)color.r * light.r + 127) / 255);
      color.g = (uint8_t)(((int)color.g * light.g + 127) / 255);
      color.b = (uint8_t)(((int)color.b * light.b + 127) / 255);
    }

  if (valid_surface(draw_cmd_texture(cmd)))
    {
      const fgfx_surface_t *texture = draw_cmd_texture(cmd);
      float u = (v[0].u * w0 + v[1].u * w1 + v[2].u * w2) * inv_iw;
      float vv = (v[0].v * w0 + v[1].v * w1 + v[2].v * w2) * inv_iw;
      fgfx_color_t tex = sample_surface_sampler(
          texture,
          u * (texture->width - 1),
          vv * (texture->height - 1),
          draw_cmd_sampler(cmd));
      color.r = (uint8_t)(((int)color.r * tex.r + 127) / 255);
      color.g = (uint8_t)(((int)color.g * tex.g + 127) / 255);
      color.b = (uint8_t)(((int)color.b * tex.b + 127) / 255);
      color.a = (uint8_t)(((int)color.a * tex.a + 127) / 255);
    }

  return color;
}

static fgfx_color_t shade_soft_vertex(const fgfx_command_t *cmd,
                                      const soft_vertex_t *v)
{
  const fgfx_material_t *material = draw_cmd_material(cmd);
  fgfx_color_t color = v->color;

  if (material != NULL &&
      (material->mode == FGFX_MATERIAL_SOLID_COLOR ||
       material->mode == FGFX_MATERIAL_TEXTURED))
    {
      color = material->base_color;
    }
  else if (material != NULL &&
           material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR)
    {
      color.r = (uint8_t)(((int)color.r * material->base_color.r + 127) /
                          255);
      color.g = (uint8_t)(((int)color.g * material->base_color.g + 127) /
                          255);
      color.b = (uint8_t)(((int)color.b * material->base_color.b + 127) /
                          255);
      color.a = (uint8_t)(((int)color.a * material->base_color.a + 127) /
                          255);
    }

  if (material != NULL && material->shading == FGFX_MATERIAL_SHADING_LAMBERT)
    {
      color.r = (uint8_t)(((int)color.r * v->light.r + 127) / 255);
      color.g = (uint8_t)(((int)color.g * v->light.g + 127) / 255);
      color.b = (uint8_t)(((int)color.b * v->light.b + 127) / 255);
    }
  return color;
}

static void raster_triangle(fgfx_surface_t *target, const soft_state_t *st,
                            const fgfx_command_t *cmd,
                            const soft_vertex_t v[3],
                            fgfx_diagnostics_t *diag)
{
  float area;
  float min_xf;
  float max_xf;
  float min_yf;
  float max_yf;
  fgfx_rect_t clip;
  int32_t min_x;
  int32_t max_x;
  int32_t min_y;
  int32_t max_y;
  int32_t x;
  int32_t y;
  const fgfx_3d_state_t *state = draw_cmd_state(cmd);

  area = edge(v[0].x, v[0].y, v[1].x, v[1].y, v[2].x, v[2].y);
  if (area == 0.0f)
    {
      return;
    }

  if ((state->cull == FGFX_CULL_BACK && area < 0.0f) ||
      (state->cull == FGFX_CULL_FRONT && area > 0.0f))
    {
      return;
    }

  min_xf = fminf(v[0].x, fminf(v[1].x, v[2].x));
  max_xf = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
  min_yf = fminf(v[0].y, fminf(v[1].y, v[2].y));
  max_yf = fmaxf(v[0].y, fmaxf(v[1].y, v[2].y));

  min_x = (int32_t)floorf(min_xf);
  max_x = (int32_t)ceilf(max_xf);
  min_y = (int32_t)floorf(min_yf);
  max_y = (int32_t)ceilf(max_yf);

  clip = effective_3d_clip(target, st, state);
  if (clip.w <= 0 || clip.h <= 0)
    {
      return;
    }

  min_x = min_x < clip.x ? clip.x : min_x;
  min_y = min_y < clip.y ? clip.y : min_y;
  max_x = max_x >= clip.x + clip.w ? clip.x + clip.w - 1 : max_x;
  max_y = max_y >= clip.y + clip.h ? clip.y + clip.h - 1 : max_y;

  for (y = min_y; y <= max_y; y++)
    {
      for (x = min_x; x <= max_x; x++)
        {
          float px = (float)x + 0.5f;
          float py = (float)y + 0.5f;
          float w0 = edge(v[1].x, v[1].y, v[2].x, v[2].y, px, py) / area;
          float w1 = edge(v[2].x, v[2].y, v[0].x, v[0].y, px, py) / area;
          float w2 = edge(v[0].x, v[0].y, v[1].x, v[1].y, px, py) / area;
          float z01;
          float z;
          fgfx_color_t color;
          if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f)
            {
              continue;
            }

          z01 = v[0].z01 * w0 + v[1].z01 * w1 + v[2].z01 * w2;
          if (state->depth_clip && (z01 < 0.0f || z01 > 1.0f))
            {
              continue;
            }

          if (!stencil_pass(target, x, y, &state->stencil))
            {
              stencil_update(target, x, y, &state->stencil,
                             state->stencil.fail_op);
              continue;
            }

          z = v[0].z * w0 + v[1].z * w1 + v[2].z * w2;
          if (!depth_pass(target, x, y, z, state->depth_func))
            {
              stencil_update(target, x, y, &state->stencil,
                             state->stencil.depth_fail_op);
              continue;
            }

          color = shade_triangle(cmd, v, w0, w1, w2);
          write_pixel_masked(target, x, y, color, state->blend,
                             state->color_write_mask);

          if (state->depth_write)
            {
              depth_write(target, x, y, z);
            }

          stencil_update(target, x, y, &state->stencil,
                         state->stencil.pass_op);
          diag->pixels_touched++;
        }
    }
}

static void draw_triangle(fgfx_surface_t *target, const soft_state_t *st,
                          const fgfx_command_t *cmd,
                          uint32_t i0, uint32_t i1, uint32_t i2,
                          fgfx_diagnostics_t *diag)
{
  clip_vertex_t in[3];
  clip_vertex_t clipped[FGFX_CLIP_POLY_MAX];
  fgfx_vertex_t v0;
  fgfx_vertex_t v1;
  fgfx_vertex_t v2;
  size_t vertex_count = draw_cmd_vertex_count(cmd);
  const fgfx_3d_state_t *state = draw_cmd_state(cmd);
  size_t clipped_count;
  size_t i;

  if (i0 >= vertex_count || i1 >= vertex_count || i2 >= vertex_count)
    {
      return;
    }

  if (!draw_cmd_vertex_at(cmd, i0, &v0) ||
      !draw_cmd_vertex_at(cmd, i1, &v1) ||
      !draw_cmd_vertex_at(cmd, i2, &v2))
    {
      return;
    }

  in[0] = make_clip_vertex(cmd, &v0);
  in[1] = make_clip_vertex(cmd, &v1);
  in[2] = make_clip_vertex(cmd, &v2);
  clipped_count = clip_triangle_frustum(in, state->depth_clip_mode, clipped);
  if (clipped_count < 3)
    {
      return;
    }

  for (i = 1; i + 1 < clipped_count; i++)
    {
      soft_vertex_t projected[3];

      if (!project_clip_vertex(&clipped[0], target, state, &projected[0]) ||
          !project_clip_vertex(&clipped[i], target, state, &projected[1]) ||
          !project_clip_vertex(&clipped[i + 1], target, state,
                               &projected[2]))
        {
          continue;
        }

      raster_triangle(target, st, cmd, projected, diag);
    }
}

static uint32_t fetch_index(const fgfx_command_t *cmd, size_t i)
{
  if (cmd->kind == FGFX_CMD_DRAW_MESH ||
      cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL ||
      cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM ||
      cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM)
    {
      const fgfx_index_buffer_t *indices =
        cmd->kind == FGFX_CMD_DRAW_MESH ?
        cmd->u.draw_mesh.mesh->index_buffer :
        cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM ?
        cmd->u.draw_mesh_transform.mesh->index_buffer :
        cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL ?
        cmd->u.draw_mesh_material.mesh->index_buffer :
        cmd->u.draw_mesh_material_transform.mesh->index_buffer;
      if (indices != NULL)
        {
          if (indices->index_type == FGFX_INDEX_U16)
            {
              return ((const uint16_t *)indices->indices)[i];
            }

          return ((const uint32_t *)indices->indices)[i];
        }

      return (uint32_t)i;
    }

  if (cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM)
    {
      const fgfx_vertex_array_t *array = draw_cmd_vertex_array(cmd);
      const fgfx_index_buffer_t *indices = array->index_buffer;
      if (indices != NULL)
        {
          if (indices->index_type == FGFX_INDEX_U16)
            {
              return ((const uint16_t *)indices->indices)[i];
            }

          return ((const uint32_t *)indices->indices)[i];
        }

      return (uint32_t)i;
    }

  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL)
    {
      if (cmd->u.draw_vertices_material.indices != NULL)
        {
          return cmd->u.draw_vertices_material.indices[i];
        }

      return (uint32_t)i;
    }
  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_TRANSFORM)
    {
      if (cmd->u.draw_vertices_transform.indices != NULL)
        {
          return cmd->u.draw_vertices_transform.indices[i];
        }

      return (uint32_t)i;
    }
  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM)
    {
      if (cmd->u.draw_vertices_material_transform.indices != NULL)
        {
          return cmd->u.draw_vertices_material_transform.indices[i];
        }

      return (uint32_t)i;
    }

  if (cmd->u.draw_vertices.indices != NULL)
    {
      return cmd->u.draw_vertices.indices[i];
    }

  return (uint32_t)i;
}

static void op_draw_vertices(fgfx_surface_t *target, const soft_state_t *st,
                             const fgfx_command_t *cmd,
                             fgfx_diagnostics_t *diag)
{
  const fgfx_3d_state_t *state = draw_cmd_state(cmd);
  size_t vertex_count = draw_cmd_vertex_count(cmd);
  size_t count = draw_cmd_index_count(cmd);
  size_t i;

  switch (draw_cmd_primitive(cmd))
    {
      case FGFX_PRIMITIVE_POINTS:
        for (i = 0; i < count; i++)
          {
            uint32_t idx = fetch_index(cmd, i);
            fgfx_vertex_t vertex;
            soft_vertex_t v;
            fgfx_rect_t clip;
            if (idx >= vertex_count)
              {
                continue;
              }

            if (!draw_cmd_vertex_at(cmd, idx, &vertex) ||
                !transform_vertex(cmd, &vertex, target, &v))
              {
                continue;
              }

            if (state->depth_clip && (v.z01 < 0.0f || v.z01 > 1.0f))
              {
                continue;
              }

            clip = effective_3d_clip(target, st, state);
            if (point_in_rect_i32((int32_t)roundf(v.x), (int32_t)roundf(v.y),
                                  clip))
              {
                write_pixel_masked(target, (int32_t)roundf(v.x),
                                   (int32_t)roundf(v.y),
                                   shade_soft_vertex(cmd, &v),
                                   state->blend,
                                   state->color_write_mask);
                diag->pixels_touched++;
              }
          }
        break;

      case FGFX_PRIMITIVE_LINES:
        for (i = 0; i + 1 < count; i += 2)
          {
            uint32_t a = fetch_index(cmd, i);
            uint32_t b = fetch_index(cmd, i + 1);
            fgfx_vertex_t vertex_a;
            fgfx_vertex_t vertex_b;
            clip_vertex_t ca;
            clip_vertex_t cb;
            clip_vertex_t clipped_a;
            clip_vertex_t clipped_b;
            soft_vertex_t va;
            soft_vertex_t vb;
            if (a >= vertex_count || b >= vertex_count)
              {
                continue;
              }

            if (!draw_cmd_vertex_at(cmd, a, &vertex_a) ||
                !draw_cmd_vertex_at(cmd, b, &vertex_b))
              {
                continue;
              }

            ca = make_clip_vertex(cmd, &vertex_a);
            cb = make_clip_vertex(cmd, &vertex_b);
            if (!clip_line_frustum(ca, cb, state->depth_clip_mode,
                                   &clipped_a, &clipped_b) ||
                !project_clip_vertex(&clipped_a, target, state, &va) ||
                !project_clip_vertex(&clipped_b, target, state, &vb))
              {
                continue;
              }

            if (state->depth_clip &&
                ((va.z01 < 0.0f || va.z01 > 1.0f) ||
                 (vb.z01 < 0.0f || vb.z01 > 1.0f)))
              {
                continue;
              }

            {
              soft_state_t line_state;
              if (st == NULL)
                {
                  soft_state_init(&line_state, target);
                }
              else
                {
                  line_state = *st;
                }
              line_state.state.clip = effective_3d_clip(
                  target, st, state);
              op_line_3d(target, &line_state, (int32_t)roundf(va.x),
                       (int32_t)roundf(va.y),
                       (int32_t)roundf(vb.x),
                       (int32_t)roundf(vb.y),
                       shade_soft_vertex(cmd, &va), state->blend,
                       state->color_write_mask, diag);
            }
          }
        break;

      case FGFX_PRIMITIVE_TRIANGLE_STRIP:
        for (i = 0; i + 2 < count; i++)
          {
            if ((i & 1u) == 0)
              {
                draw_triangle(target, st, cmd, fetch_index(cmd, i),
                              fetch_index(cmd, i + 1),
                              fetch_index(cmd, i + 2), diag);
              }
            else
              {
                draw_triangle(target, st, cmd, fetch_index(cmd, i + 1),
                              fetch_index(cmd, i),
                              fetch_index(cmd, i + 2), diag);
              }
          }
        break;

      case FGFX_PRIMITIVE_TRIANGLES:
      default:
        for (i = 0; i + 2 < count; i += 3)
          {
            draw_triangle(target, st, cmd, fetch_index(cmd, i),
                          fetch_index(cmd, i + 1),
                          fetch_index(cmd, i + 2), diag);
          }
        break;
    }
}

static fgfx_caps_t soft_get_caps(const fgfx_backend_t *backend)
{
  fgfx_caps_t caps;

  (void)backend;
  memset(&caps, 0, sizeof(caps));
  caps.profile_2d = true;
  caps.profile_3d = true;
  caps.surface_formats = (1u << FGFX_FORMAT_RGBA8888) |
                         (1u << FGFX_FORMAT_ARGB8888) |
                         (1u << FGFX_FORMAT_RGB565) |
                         (1u << FGFX_FORMAT_A8);
  caps.texture_formats = caps.surface_formats;
  caps.blend_modes = (1u << FGFX_BLEND_REPLACE) |
                     (1u << FGFX_BLEND_SRC_OVER) |
                     (1u << FGFX_BLEND_ADD);
  caps.clip = true;
  caps.clear = true;
  caps.fill_rect = true;
  caps.stroke_rect = true;
  caps.stroke_style = true;
  caps.dash_stroke = true;
  caps.rounded_rect = true;
  caps.corner_radii = true;
  caps.ellipse = true;
  caps.line = true;
  caps.blit = true;
  caps.blit_scale = true;
  caps.blit_affine = true;
  caps.filter_nearest = true;
  caps.filter_bilinear = true;
  caps.mask = true;
  caps.path = true;
  caps.gradient = true;
  caps.transform_2d = true;
  caps.opacity = true;
  caps.layer = true;
  caps.depth_stencil = true;
  caps.viewport_3d = true;
  caps.sampler_state_3d = true;
  caps.mvp_matrix = true;
  caps.depth_clip_mode_3d = true;
  caps.mesh_resource = true;
  caps.index_u16 = true;
  caps.index_u32 = true;
  caps.texture_resource = true;
  caps.material_resource = true;
  caps.render_target = true;
  caps.texture_feedback = true;
  caps.material_solid_color = true;
  caps.material_textured = true;
  caps.vertex_normals = true;
  caps.material_lighting = true;
  caps.directional_light = true;
  caps.point_light = true;
  caps.max_lights = FGFX_LIGHT_MAX;
  caps.transform_3d = true;
  caps.normal_matrix_3d = true;
  caps.camera_3d = true;
  caps.vertex_layout = true;
  caps.vertex_streams = true;
  caps.vertex_format_float = true;
  caps.vertex_format_unorm8 = true;
  caps.max_vertex_streams = FGFX_VERTEX_STREAM_MAX;
  caps.max_vertex_attributes = FGFX_VERTEX_ATTRIBUTE_MAX;
  caps.command_list = true;
  return caps;
}

static uint64_t soft_region_area(const fgfx_region_t *region)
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

static bool soft_barrier_has_op(const fgfx_barrier_plan_t *plan,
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

static fgfx_status_t soft_estimate(const fgfx_backend_t *backend,
                                   const fgfx_display_list_t *list,
                                   const fgfx_surface_t *target,
                                   const fgfx_frame_plan_t *plan,
                                   fgfx_cost_t *cost)
{
  uint64_t dirty_area;
  uint64_t bytes_per_pixel;

  (void)backend;
  if (list == NULL || target == NULL || plan == NULL || cost == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(cost, 0, sizeof(*cost));
  dirty_area = soft_region_area(plan->dirty);
  bytes_per_pixel = target->format == FGFX_FORMAT_RGB565 ? 2u :
                    target->format == FGFX_FORMAT_A8 ? 1u : 4u;

  cost->cpu_cycles = (uint64_t)list->count * 96u + dirty_area * 10u +
                     (uint64_t)plan->barriers->count * 64u;
  cost->bus_bytes_read = dirty_area * bytes_per_pixel;
  cost->bus_bytes_written = dirty_area * bytes_per_pixel;
  cost->submit_count = list->count == 0 ? 0u : 1u;
  cost->barrier_count = (uint32_t)plan->barriers->count;
  cost->command_bytes = (uint32_t)list->count * 32u;

  if (soft_barrier_has_op(plan->barriers, FGFX_BARRIER_FLUSH_CPU))
    {
      cost->cache_flush_bytes = (uint32_t)(dirty_area * bytes_per_pixel);
    }

  if (soft_barrier_has_op(plan->barriers, FGFX_BARRIER_INVALIDATE_CPU))
    {
      cost->cache_invalidate_bytes =
        (uint32_t)(dirty_area * bytes_per_pixel);
    }

  return FGFX_OK;
}

static void soft_render_command(const fgfx_command_t *cmd,
                                fgfx_surface_t *target,
                                soft_state_t *state,
                                fgfx_diagnostics_t *diag)
{
  diag->op_count++;
  diag->soft_ops++;

  switch (cmd->kind)
    {
      case FGFX_CMD_CLEAR:
        op_clear(target, cmd->u.clear.color, diag);
        break;

      case FGFX_CMD_FILL_RECT:
        op_fill_rect(target, state, cmd->u.fill_rect.rect,
                     cmd->u.fill_rect.color,
                     cmd->u.fill_rect.blend, diag);
        break;

      case FGFX_CMD_STROKE_RECT:
        {
          fgfx_rect_t r = cmd->u.stroke_rect.rect;
          int32_t t = cmd->u.stroke_rect.thickness <= 0 ?
                      1 : cmd->u.stroke_rect.thickness;
          op_fill_rect(target, state, (fgfx_rect_t){r.x, r.y, r.w, t},
                       cmd->u.stroke_rect.color,
                       cmd->u.stroke_rect.blend, diag);
          op_fill_rect(target, state,
                       (fgfx_rect_t){r.x, r.y + r.h - t, r.w, t},
                       cmd->u.stroke_rect.color,
                       cmd->u.stroke_rect.blend, diag);
          op_fill_rect(target, state, (fgfx_rect_t){r.x, r.y, t, r.h},
                       cmd->u.stroke_rect.color,
                       cmd->u.stroke_rect.blend, diag);
          op_fill_rect(target, state,
                       (fgfx_rect_t){r.x + r.w - t, r.y, t, r.h},
                       cmd->u.stroke_rect.color,
                       cmd->u.stroke_rect.blend, diag);
        }
        break;

      case FGFX_CMD_STROKE_RECT_STYLED:
        op_stroke_rect_styled(target, state,
                              cmd->u.stroke_rect_styled.rect,
                              &cmd->u.stroke_rect_styled.style,
                              cmd->u.stroke_rect_styled.color,
                              cmd->u.stroke_rect_styled.blend, diag);
        break;

      case FGFX_CMD_FILL_ROUNDED_RECT:
        op_rounded_rect(target, state, cmd->u.fill_rounded_rect.rect,
                        cmd->u.fill_rounded_rect.radius, 0, false,
                        cmd->u.fill_rounded_rect.color,
                        cmd->u.fill_rounded_rect.blend, diag);
        break;

      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        op_rounded_rect_radii(target, state,
                              cmd->u.fill_rounded_rect_radii.rect,
                              cmd->u.fill_rounded_rect_radii.radii, 0,
                              false,
                              cmd->u.fill_rounded_rect_radii.color,
                              cmd->u.fill_rounded_rect_radii.blend, diag);
        break;

      case FGFX_CMD_STROKE_ROUNDED_RECT:
        op_rounded_rect(target, state, cmd->u.stroke_rounded_rect.rect,
                        cmd->u.stroke_rounded_rect.radius,
                        cmd->u.stroke_rounded_rect.thickness, true,
                        cmd->u.stroke_rounded_rect.color,
                        cmd->u.stroke_rounded_rect.blend, diag);
        break;

      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        op_stroke_rounded_rect_radii_styled(
                              target, state,
                              cmd->u.stroke_rounded_rect_radii.rect,
                              cmd->u.stroke_rounded_rect_radii.radii,
                              &cmd->u.stroke_rounded_rect_radii.style,
                              cmd->u.stroke_rounded_rect_radii.color,
                              cmd->u.stroke_rounded_rect_radii.blend, diag);
        break;

      case FGFX_CMD_FILL_ELLIPSE:
        op_ellipse(target, state, cmd->u.fill_ellipse.rect, 0, false,
                   cmd->u.fill_ellipse.color,
                   cmd->u.fill_ellipse.blend, diag);
        break;

      case FGFX_CMD_STROKE_ELLIPSE:
        op_ellipse(target, state, cmd->u.stroke_ellipse.rect,
                   cmd->u.stroke_ellipse.thickness, true,
                   cmd->u.stroke_ellipse.color,
                   cmd->u.stroke_ellipse.blend, diag);
        break;

      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        op_stroke_ellipse_styled(target, state,
                                 cmd->u.stroke_ellipse_styled.rect,
                                 &cmd->u.stroke_ellipse_styled.style,
                                 cmd->u.stroke_ellipse_styled.color,
                                 cmd->u.stroke_ellipse_styled.blend, diag);
        break;

      case FGFX_CMD_LINE:
        if (state != NULL)
          {
            fgfx_point_t p0 = transform_point(state,
                                (fgfx_point_t){cmd->u.line.x0,
                                               cmd->u.line.y0});
            fgfx_point_t p1 = transform_point(state,
                                (fgfx_point_t){cmd->u.line.x1,
                                               cmd->u.line.y1});
            op_line(target, state, p0.x, p0.y, p1.x, p1.y,
                    cmd->u.line.color, cmd->u.line.blend, diag);
          }
        else
          {
            op_line(target, NULL, cmd->u.line.x0, cmd->u.line.y0,
                    cmd->u.line.x1, cmd->u.line.y1,
                    cmd->u.line.color, cmd->u.line.blend, diag);
          }
        break;

      case FGFX_CMD_LINE_STYLED:
        op_line_styled(target, state, cmd->u.line_styled.x0,
                       cmd->u.line_styled.y0, cmd->u.line_styled.x1,
                       cmd->u.line_styled.y1, &cmd->u.line_styled.style,
                       cmd->u.line_styled.color, cmd->u.line_styled.blend,
                       diag);
        break;

      case FGFX_CMD_GRADIENT_RECT:
        {
          fgfx_rect_t r = state == NULL ? cmd->u.gradient_rect.rect :
                          fgfx_transform2d_rect_bounds(
                            state->state.transform,
                            cmd->u.gradient_rect.rect);
          int32_t x;
          int32_t y;
          if (state != NULL && !state->invertible)
            {
              break;
            }
          r = clip_rect_state(r, target, state);
          for (y = r.y; y < r.y + r.h; y++)
            {
              for (x = r.x; x < r.x + r.w; x++)
                {
                  int32_t lx = x;
                  int32_t ly = y;
                  if (state != NULL)
                    {
                      int64_t lxc = fixed_center_x(&state->inverse, x, y);
                      int64_t lyc = fixed_center_y(&state->inverse, x, y);
                      if (!center_inside_rect(lxc, lyc,
                                              cmd->u.gradient_rect.rect))
                        {
                          continue;
                        }
                      lx = fixed_center_to_pixel(lxc);
                      ly = fixed_center_to_pixel(lyc);
                    }
                  int32_t num = cmd->u.gradient_rect.vertical ?
                                ly - cmd->u.gradient_rect.rect.y :
                                lx - cmd->u.gradient_rect.rect.x;
                  int32_t den = cmd->u.gradient_rect.vertical ?
                                cmd->u.gradient_rect.rect.h - 1 :
                                cmd->u.gradient_rect.rect.w - 1;
                  fgfx_color_t c = lerp_color(cmd->u.gradient_rect.c0,
                                              cmd->u.gradient_rect.c1,
                                              num, den);
                  write_pixel_state(target, state, x, y, c,
                                    cmd->u.gradient_rect.blend,
                                    FGFX_ALPHA_STRAIGHT);
                }
            }
          diag->pixels_touched += (uint64_t)r.w * (uint64_t)r.h;
        }
        break;

      case FGFX_CMD_BLIT:
        op_blit(target, state, cmd, diag);
        break;

      case FGFX_CMD_BLIT_AFFINE:
        op_blit_affine(target, state, cmd, diag);
        break;

      case FGFX_CMD_MASK_BLEND:
        op_mask_blend(target, state, cmd, diag);
        break;

      case FGFX_CMD_FILL_PATH:
        op_fill_path(target, state, cmd, diag);
        break;

      case FGFX_CMD_STROKE_PATH:
        op_stroke_path(target, state, cmd, diag);
        break;

      case FGFX_CMD_STROKE_PATH_STYLED:
        op_stroke_path_styled(target, state,
                              cmd->u.stroke_path_styled.points,
                              cmd->u.stroke_path_styled.point_count,
                              cmd->u.stroke_path_styled.closed,
                              &cmd->u.stroke_path_styled.style,
                              cmd->u.stroke_path_styled.color,
                              cmd->u.stroke_path_styled.blend, diag);
        break;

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
        op_draw_vertices(target, state, cmd, diag);
        break;

      default:
        diag->unsupported_ops++;
        break;
    }
}

fgfx_status_t fgfx_soft_render_range(const fgfx_display_list_t *list,
                                     size_t first, size_t count,
                                     fgfx_surface_t *target,
                                     fgfx_diagnostics_t *diag)
{
  return fgfx_soft_render_range_with_workspace(list, first, count, target,
                                               diag, NULL);
}

fgfx_status_t fgfx_soft_render_range_with_workspace(
                                     const fgfx_display_list_t *list,
                                     size_t first, size_t count,
                                     fgfx_surface_t *target,
                                     fgfx_diagnostics_t *diag,
                                     fgfx_layer_workspace_t *workspace)
{
  fgfx_diagnostics_t local_diag;
  const fgfx_command_t *commands;
  fgfx_surface_t *current_target;
  soft_state_t state;
  soft_state_t stack[FGFX_STATE_STACK_MAX];
  soft_layer_t layers[FGFX_LAYER_STACK_MAX];
  size_t state_depth = 0;
  size_t layer_depth = 0;
  size_t i;
  size_t end;

  if (list == NULL || !valid_surface(target))
    {
      return FGFX_ERR_INVALID;
    }

  if (diag == NULL)
    {
      memset(&local_diag, 0, sizeof(local_diag));
      diag = &local_diag;
    }

  if (first > list->count || count > list->count - first)
    {
      return FGFX_ERR_INVALID;
    }

  commands = (const fgfx_command_t *)list->commands;
  end = first + count;
  current_target = target;
  soft_state_init(&state, target);
  for (i = 0; i < first; i++)
    {
      if (commands[i].kind == FGFX_CMD_BEGIN_LAYER ||
          commands[i].kind == FGFX_CMD_END_LAYER)
        {
          return FGFX_ERR_UNSUPPORTED;
        }
      else if (soft_is_state_command(&commands[i]))
        {
          fgfx_status_t status =
            soft_apply_state_command(&commands[i], target, &state, stack,
                                     &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }
        }
    }

  for (i = first; i < end; i++)
    {
      if (commands[i].kind == FGFX_CMD_BEGIN_LAYER)
        {
          fgfx_status_t status =
            soft_begin_layer(&commands[i], &current_target, &state, layers,
                             &layer_depth, state_depth, workspace);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      if (commands[i].kind == FGFX_CMD_END_LAYER)
        {
          fgfx_status_t status =
            soft_end_layer(&current_target, &state, layers, &layer_depth,
                           &state_depth, workspace, diag);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      if (layer_depth > 0 && !layers[layer_depth - 1].active)
        {
          continue;
        }

      if (soft_is_state_command(&commands[i]))
        {
          fgfx_status_t status =
            soft_apply_state_command(&commands[i], current_target, &state,
                                     stack, &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      soft_render_command(&commands[i], current_target, &state, diag);
    }

  if (layer_depth != 0)
    {
      return FGFX_ERR_INVALID;
    }

  return diag->unsupported_ops == 0 ? FGFX_OK : FGFX_ERR_UNSUPPORTED;
}

static fgfx_status_t soft_render(const fgfx_backend_t *backend,
                                 const fgfx_display_list_t *list,
                                 fgfx_surface_t *target,
                                 fgfx_diagnostics_t *diag)
{
  fgfx_diagnostics_t local_diag;
  fgfx_barrier_op_t barrier_ops[4];
  fgfx_barrier_plan_t barrier_plan;
  fgfx_status_t ret;

  (void)backend;
  if (list == NULL || !valid_surface(target))
    {
      return FGFX_ERR_INVALID;
    }

  if (diag == NULL)
    {
      memset(&local_diag, 0, sizeof(local_diag));
      diag = &local_diag;
    }

  fgfx_barrier_plan_init(&barrier_plan, barrier_ops,
                         sizeof(barrier_ops) / sizeof(barrier_ops[0]));
  if (fgfx_surface_prepare(target, FGFX_SURFACE_CPU_WRITE,
                           &barrier_plan) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  ret = fgfx_soft_render_range(list, 0, list->count, target, diag);
  fgfx_surface_commit(target, FGFX_SURFACE_CPU_WRITE);
  return ret;
}

const fgfx_backend_t *fgfx_soft_backend(void)
{
  static const fgfx_backend_t backend =
  {
    "fgfx-soft-c",
    NULL,
    soft_get_caps,
    soft_render,
    soft_estimate
  };

  return &backend;
}
