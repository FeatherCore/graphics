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

