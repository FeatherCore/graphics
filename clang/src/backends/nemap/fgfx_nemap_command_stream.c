/*
 * FGFX source note / FGFX 源码说明:
 * NEMAP command-list register/value stream builder.
 * NEMAP command-list 寄存器/数值流构造器。
 * Keep this layer factual: it emits FGFX-native register streams using NEMAP
 * register and draw-opcode values covered by reference-source evidence.
 * 本层只输出 FGFX 自己的寄存器流；寄存器与 draw opcode 数值来自已证实参考证据。
 */

#include "fgfx_nemap_regs.h"
#include "platform/fgfx_nemap_platform.h"

#include <math.h>
#include <stdint.h>

uint32_t fgfx_nemap_pack_xy(int32_t x, int32_t y)
{
  return (((uint32_t)y & 0xffffu) << 16) | ((uint32_t)x & 0xffffu);
}

uint32_t fgfx_nemap_pack_rgba(fgfx_color_t color)
{
  return ((uint32_t)color.r) |
         ((uint32_t)color.g << 8) |
         ((uint32_t)color.b << 16) |
         ((uint32_t)color.a << 24);
}

static uint32_t nemap_float_bits(float value)
{
  union
  {
    float f;
    uint32_t u;
  } bits;

  bits.f = value;
  return bits.u;
}

static float nemap_fixed16_to_float(int32_t value)
{
  return (float)value / 65536.0f;
}

static int32_t nemap_f2fx_i32(float value)
{
  float bias = value >= 0.0f ? 0.5f : -0.5f;
  return (int32_t)(value * 65536.0f + bias);
}

static int32_t nemap_clamp_i64_to_i32(int64_t value)
{
  if (value > INT32_MAX)
    {
      return INT32_MAX;
    }
  if (value < INT32_MIN)
    {
      return INT32_MIN;
    }
  return (int32_t)value;
}

static int32_t nemap_round_double_to_i32(double value)
{
  if (value > (double)INT32_MAX)
    {
      return INT32_MAX;
    }
  if (value < (double)INT32_MIN)
    {
      return INT32_MIN;
    }

  return (int32_t)(value >= 0.0 ? value + 0.5 : value - 0.5);
}

static int32_t nemap_fixed_round_to_i32(int32_t value)
{
  return (int32_t)(((int64_t)value + 0x8000) >> 16);
}

static int32_t nemap_transform_apply_x(fgfx_transform2d_t transform,
                                       int64_t x,
                                       int64_t y)
{
  int64_t value =
    (((int64_t)transform.m00 * x) >> 16) +
    (((int64_t)transform.m01 * y) >> 16) +
    (int64_t)transform.m02;

  return nemap_clamp_i64_to_i32(value);
}

static int32_t nemap_transform_apply_y(fgfx_transform2d_t transform,
                                       int64_t x,
                                       int64_t y)
{
  int64_t value =
    (((int64_t)transform.m10 * x) >> 16) +
    (((int64_t)transform.m11 * y) >> 16) +
    (int64_t)transform.m12;

  return nemap_clamp_i64_to_i32(value);
}

static void nemap_transform_rect_corner(fgfx_transform2d_t transform,
                                        int64_t x,
                                        int64_t y,
                                        int32_t *out_x,
                                        int32_t *out_y)
{
  int64_t fx = x * 65536;
  int64_t fy = y * 65536;
  int32_t tx = nemap_transform_apply_x(transform, fx, fy);
  int32_t ty = nemap_transform_apply_y(transform, fx, fy);

  if (out_x != NULL)
    {
      *out_x = nemap_fixed_round_to_i32(tx);
    }

  if (out_y != NULL)
    {
      *out_y = nemap_fixed_round_to_i32(ty);
    }
}

static fgfx_color_t nemap_opacity_const_color(uint8_t opacity)
{
  fgfx_color_t color;

  color.r = opacity;
  color.g = opacity;
  color.b = opacity;
  color.a = opacity;
  return color;
}

uint32_t fgfx_nemap_command_stream_entry_offset(
                               const fgfx_nemap_reg_write_t *entry)
{
  return entry == NULL ? 0u : fgfx_nemap_reg_offset(entry->reg);
}

void fgfx_nemap_command_stream_init(fgfx_nemap_command_stream_t *stream,
                               fgfx_nemap_reg_write_t *entries,
                               size_t capacity)
{
  if (stream == NULL)
    {
      return;
    }

  stream->entries = entries;
  stream->count = 0;
  stream->capacity = capacity;
  stream->overflow = false;
}

void fgfx_nemap_command_stream_clear(fgfx_nemap_command_stream_t *stream)
{
  if (stream != NULL)
    {
      stream->count = 0;
      stream->overflow = false;
    }
}

fgfx_status_t fgfx_nemap_command_stream_write(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t reg, uint32_t value)
{
  if (stream == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (stream->overflow || stream->count >= stream->capacity)
    {
      stream->overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  if (stream->entries == NULL)
    {
      stream->overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  stream->entries[stream->count].reg = reg;
  stream->entries[stream->count].value = value;
  stream->count++;
  return FGFX_OK;
}

fgfx_status_t fgfx_nemap_command_stream_write_hold(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t reg, uint32_t value)
{
  return fgfx_nemap_command_stream_write(stream,
                                         fgfx_nemap_reg_with_hold(reg),
                                         value);
}

static fgfx_rect_t nemap_normalize_rect(fgfx_rect_t rect)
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

static fgfx_status_t nemap_write_clip(fgfx_nemap_command_stream_t *stream,
                                      uint32_t min_reg,
                                      uint32_t max_reg,
                                      fgfx_rect_t rect)
{
  fgfx_status_t status;
  int32_t x1;
  int32_t y1;
  int32_t x0;
  int32_t y0;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  x1 = rect.x + rect.w;
  y1 = rect.y + rect.h;
  x0 = rect.x < 0 ? 0 : rect.x;
  y0 = rect.y < 0 ? 0 : rect.y;
  status = fgfx_nemap_command_stream_write(stream, min_reg,
                                           fgfx_nemap_pack_xy(x0, y0));
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_write(stream, max_reg,
                                         fgfx_nemap_pack_xy(x1, y1));
}

fgfx_status_t fgfx_nemap_command_stream_set_clip(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect)
{
  return nemap_write_clip(stream, FGFX_NEMAP_REG_CLIPMIN,
                          FGFX_NEMAP_REG_CLIPMAX, rect);
}

fgfx_status_t fgfx_nemap_command_stream_set_clip2(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect)
{
  return nemap_write_clip(stream, FGFX_NEMAP_REG_CLIPMIN1,
                          FGFX_NEMAP_REG_CLIPMAX1, rect);
}

fgfx_status_t fgfx_nemap_command_stream_set_clid(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t clid)
{
  return fgfx_nemap_command_stream_write(stream, FGFX_NEMAP_REG_CLID, clid);
}

fgfx_status_t fgfx_nemap_command_stream_request_completion_interrupt(
                               fgfx_nemap_command_stream_t *stream)
{
  return fgfx_nemap_command_stream_write(stream, FGFX_NEMAP_REG_INTERRUPT,
                                         FGFX_NEMAP_INTERRUPT_CL_COMPLETE);
}

static fgfx_status_t nemap_texture_regs(uint32_t slot,
                                        uint32_t *base,
                                        uint32_t *base_h)
{
  if (base == NULL || base_h == NULL || slot > 3u)
    {
      return FGFX_ERR_INVALID;
    }

  *base = slot * 16u;
  switch (slot)
    {
    case 0:
      *base_h = FGFX_NEMAP_REG_TEX0_BASE_H;
      break;
    case 1:
      *base_h = FGFX_NEMAP_REG_TEX1_BASE_H;
      break;
    case 2:
      *base_h = FGFX_NEMAP_REG_TEX2_BASE_H;
      break;
    default:
      *base_h = FGFX_NEMAP_REG_TEX3_BASE_H;
      break;
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_nemap_command_stream_bind_surface_desc(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t slot,
                               uintptr_t bus_addr,
                               uint32_t width,
                               uint32_t height,
                               fgfx_format_t format,
                               uint32_t stride,
                               fgfx_filter_t filter)
{
  uint32_t base;
  uint32_t base_h;
  uint32_t nemap_format;
  uint32_t mode;
  uint32_t high;
  fgfx_status_t status;

  if (stream == NULL || width == 0u || height == 0u)
    {
      return FGFX_ERR_INVALID;
    }

  status = nemap_texture_regs(slot, &base, &base_h);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_format_from_fgfx(format, &nemap_format);
  if (status != FGFX_OK)
    {
      return status;
    }

  mode = fgfx_nemap_filter_from_fgfx(filter) | FGFX_NEMAP_TEX_CLAMP;
  status = fgfx_nemap_command_stream_write(stream, base,
                                           (uint32_t)bus_addr);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, base + 4u,
    fgfx_nemap_pack_fstride(nemap_format, mode, stride));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, base + 8u, fgfx_nemap_pack_resxy(width, height));
  if (status != FGFX_OK)
    {
      return status;
    }

  high = (uint32_t)(((uint64_t)bus_addr) >> 32);
  return high == 0u ? FGFX_OK :
    fgfx_nemap_command_stream_write(stream, base_h, high);
}

fgfx_status_t fgfx_nemap_command_stream_bind_surface(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t slot,
                               uintptr_t bus_addr,
                               const fgfx_surface_t *surface,
                               fgfx_filter_t filter)
{
  if (surface == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  return fgfx_nemap_command_stream_bind_surface_desc(
    stream, slot, bus_addr, surface->width, surface->height,
    surface->format, surface->stride, filter);
}

fgfx_status_t fgfx_nemap_command_stream_bind_target(
                               fgfx_nemap_command_stream_t *stream,
                               uintptr_t bus_addr,
                               const fgfx_surface_t *target)
{
  return fgfx_nemap_command_stream_bind_surface(stream, 0u, bus_addr,
                                                target,
                                                FGFX_FILTER_NEAREST);
}

fgfx_status_t fgfx_nemap_command_stream_set_tex_color(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_color_t color)
{
  return fgfx_nemap_command_stream_write(stream, FGFX_NEMAP_REG_TEX1_COLOR,
                                         fgfx_nemap_pack_rgba(color));
}

fgfx_status_t fgfx_nemap_command_stream_set_const_color(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t index,
                               fgfx_color_t color)
{
  if (index > 3u)
    {
      return FGFX_ERR_INVALID;
    }

  return fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_C0 + (index * 4u), fgfx_nemap_pack_rgba(color));
}

fgfx_status_t fgfx_nemap_command_stream_matmul_bypass(
                               fgfx_nemap_command_stream_t *stream,
                               bool enable)
{
  return fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_MATMULT,
    enable ? FGFX_NEMAP_MATMULT_BYPASS : 0u);
}

fgfx_status_t fgfx_nemap_command_stream_set_frag_ptr(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t ptr)
{
  return fgfx_nemap_command_stream_write(stream, FGFX_NEMAP_REG_CODEPTR,
                                         ptr);
}

fgfx_status_t fgfx_nemap_command_stream_load_frag_shader(
                               fgfx_nemap_command_stream_t *stream,
                               const uint32_t *instruction_words,
                               size_t instruction_count,
                               uint32_t codeptr)
{
  fgfx_status_t status;
  size_t i;

  if (instruction_count > 0u && instruction_words == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  status = fgfx_nemap_command_stream_write(stream, FGFX_NEMAP_REG_IMEM_ADDR,
                                           codeptr);
  if (status != FGFX_OK)
    {
      return status;
    }

  for (i = 0; i < instruction_count; i++)
    {
      status = fgfx_nemap_command_stream_write(
        stream, FGFX_NEMAP_REG_IMEM_DATA_LOW, instruction_words[i * 2u]);
      if (status != FGFX_OK)
        {
          return status;
        }

      status = fgfx_nemap_command_stream_write(
        stream, FGFX_NEMAP_REG_IMEM_DATA_HIGH,
        instruction_words[i * 2u + 1u]);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_nemap_command_stream_bootstrap_pipeline(
                               fgfx_nemap_command_stream_t *stream)
{
  static const uint32_t pass_shader[2] = {0u, 0u};
  static const uint32_t draw_color_shader[2] =
  {
    0x08000002u, 0x80000009u
  };
  fgfx_status_t status;
  uint32_t codeptr;

  for (codeptr = FGFX_NEMAP_PRELOAD_ADDR - 7u;
       codeptr < FGFX_NEMAP_PRELOAD_ADDR;
       codeptr++)
    {
      status = fgfx_nemap_command_stream_load_frag_shader(
        stream, pass_shader, 1u, codeptr);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  status = fgfx_nemap_command_stream_load_frag_shader(
    stream, draw_color_shader, 1u, FGFX_NEMAP_PRELOAD_ADDR);
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, FGFX_NEMAP_BL_SRC);
}

static fgfx_status_t nemap_command_stream_draw_box_flags(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               uint32_t flags)
{
  fgfx_status_t status;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_STARTXY,
    fgfx_nemap_pack_xy(rect.x, rect.y));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_ENDXY,
    fgfx_nemap_pack_xy(rect.x + rect.w, rect.y + rect.h));
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_write_hold(
    stream, FGFX_NEMAP_REG_DRAW_CMD_NOHOLD, flags | FGFX_NEMAP_DRAW_BOX);
}

static fgfx_status_t nemap_command_stream_draw_box(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect)
{
  return nemap_command_stream_draw_box_flags(stream, rect, 0u);
}

static fgfx_status_t nemap_command_stream_draw_quad_flags(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t x0fx,
                               int32_t y0fx,
                               int32_t x1fx,
                               int32_t y1fx,
                               int32_t x2fx,
                               int32_t y2fx,
                               int32_t x3fx,
                               int32_t y3fx,
                               uint32_t flags)
{
  fgfx_status_t status;

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_PT0_X, (uint32_t)x0fx);
  if (status != FGFX_OK)
    {
      return status;
    }
  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_PT0_Y, (uint32_t)y0fx);
  if (status != FGFX_OK)
    {
      return status;
    }
  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_PT1_X, (uint32_t)x1fx);
  if (status != FGFX_OK)
    {
      return status;
    }
  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_PT1_Y, (uint32_t)y1fx);
  if (status != FGFX_OK)
    {
      return status;
    }
  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_PT2_X, (uint32_t)x2fx);
  if (status != FGFX_OK)
    {
      return status;
    }
  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_PT2_Y, (uint32_t)y2fx);
  if (status != FGFX_OK)
    {
      return status;
    }
  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_PT3_X, (uint32_t)x3fx);
  if (status != FGFX_OK)
    {
      return status;
    }
  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_PT3_Y, (uint32_t)y3fx);
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_write_hold(
    stream, FGFX_NEMAP_REG_DRAW_CMD_NOHOLD, flags | FGFX_NEMAP_DRAW_QUAD);
}

static fgfx_status_t nemap_command_stream_draw_quad(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t x0fx,
                               int32_t y0fx,
                               int32_t x1fx,
                               int32_t y1fx,
                               int32_t x2fx,
                               int32_t y2fx,
                               int32_t x3fx,
                               int32_t y3fx)
{
  return nemap_command_stream_draw_quad_flags(
    stream, x0fx, y0fx, x1fx, y1fx, x2fx, y2fx, x3fx, y3fx, 0u);
}

static fgfx_status_t nemap_command_stream_draw_line(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t x0,
                               int32_t y0,
                               int32_t x1,
                               int32_t y1)
{
  fgfx_status_t status;

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_STARTXY, fgfx_nemap_pack_xy(x0, y0));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_ENDXY, fgfx_nemap_pack_xy(x1, y1));
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_write_hold(
    stream, FGFX_NEMAP_REG_DRAW_CMD_NOHOLD, FGFX_NEMAP_DRAW_LINE);
}

static int32_t nemap_min_i32(int32_t a, int32_t b)
{
  return a < b ? a : b;
}

static int32_t nemap_max_i32(int32_t a, int32_t b)
{
  return a > b ? a : b;
}

static fgfx_rect_t nemap_inset_rect(fgfx_rect_t rect, int32_t inset)
{
  rect = nemap_normalize_rect(rect);
  return (fgfx_rect_t)
  {
    rect.x + inset,
    rect.y + inset,
    rect.w - (inset * 2),
    rect.h - (inset * 2)
  };
}

static int32_t nemap_clamped_radius(fgfx_rect_t rect, int32_t radius)
{
  int32_t limit;

  rect = nemap_normalize_rect(rect);
  if (radius < 0)
    {
      radius = 0;
    }

  limit = nemap_min_i32(rect.w, rect.h) / 2;
  return nemap_min_i32(radius, limit);
}

static fgfx_corner_radii_t nemap_clamped_corner_radii(
                               fgfx_rect_t rect,
                               fgfx_corner_radii_t radii)
{
  radii.top_left = nemap_clamped_radius(rect, radii.top_left);
  radii.top_right = nemap_clamped_radius(rect, radii.top_right);
  radii.bottom_right = nemap_clamped_radius(rect, radii.bottom_right);
  radii.bottom_left = nemap_clamped_radius(rect, radii.bottom_left);
  return radii;
}

static fgfx_status_t nemap_command_stream_set_draw_color_blend(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  uint32_t nemap_blend;
  fgfx_status_t status;

  status = fgfx_nemap_blend_from_fgfx(blend, &nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_COLOR, fgfx_nemap_pack_rgba(color));
}

static fgfx_status_t nemap_command_stream_draw_span(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t y,
                               int32_t x0,
                               int32_t x1)
{
  if (x1 < x0)
    {
      return FGFX_OK;
    }

  return nemap_command_stream_draw_line(stream, x0, y, x1, y);
}

static int32_t nemap_corner_inset(int32_t radius,
                                  int32_t distance_from_edge)
{
  float center;
  float dy;
  float rr;
  float arc;
  float dx;

  if (radius <= 0 || distance_from_edge >= radius)
    {
      return 0;
    }

  if (distance_from_edge < 0)
    {
      return 0;
    }

  center = (float)radius - 0.5f;
  dy = center - ((float)distance_from_edge + 0.5f);
  rr = ((float)radius - 0.5f) * ((float)radius - 0.5f);
  arc = rr - (dy * dy);
  if (arc < 0.0f)
    {
      arc = 0.0f;
    }

  dx = sqrtf(arc);
  return nemap_min_i32(radius, nemap_max_i32(0,
    (int32_t)ceilf(((float)radius - 0.5f) - dx)));
}

static int32_t nemap_rounded_rect_inset(int32_t radius,
                                        int32_t row,
                                        int32_t height)
{
  if (row < radius)
    {
      return nemap_corner_inset(radius, row);
    }

  if (row >= height - radius)
    {
      return nemap_corner_inset(radius, height - 1 - row);
    }

  return 0;
}

static bool nemap_rounded_rect_span(fgfx_rect_t rect,
                                    int32_t radius,
                                    int32_t row,
                                    int32_t *x0,
                                    int32_t *x1)
{
  int32_t inset;

  if (x0 == NULL || x1 == NULL || row < 0 || row >= rect.h)
    {
      return false;
    }

  inset = nemap_rounded_rect_inset(radius, row, rect.h);
  *x0 = rect.x + inset;
  *x1 = rect.x + rect.w - 1 - inset;
  return *x0 <= *x1;
}

static bool nemap_rounded_rect_radii_span(fgfx_rect_t rect,
                                          fgfx_corner_radii_t radii,
                                          int32_t row,
                                          int32_t *x0,
                                          int32_t *x1)
{
  int32_t left_inset = 0;
  int32_t right_inset = 0;

  if (x0 == NULL || x1 == NULL || row < 0 || row >= rect.h)
    {
      return false;
    }

  if (row < radii.top_left)
    {
      left_inset = nemap_corner_inset(radii.top_left, row);
    }
  else if (row >= rect.h - radii.bottom_left)
    {
      left_inset = nemap_corner_inset(radii.bottom_left,
                                      rect.h - 1 - row);
    }

  if (row < radii.top_right)
    {
      right_inset = nemap_corner_inset(radii.top_right, row);
    }
  else if (row >= rect.h - radii.bottom_right)
    {
      right_inset = nemap_corner_inset(radii.bottom_right,
                                       rect.h - 1 - row);
    }

  *x0 = rect.x + left_inset;
  *x1 = rect.x + rect.w - 1 - right_inset;
  return *x0 <= *x1;
}

static bool nemap_ellipse_span(fgfx_rect_t rect,
                               int32_t abs_y,
                               int32_t *x0,
                               int32_t *x1)
{
  float rx;
  float ry;
  float cx;
  float cy;
  float py;
  float norm_y;
  float inside;
  float dx;

  rect = nemap_normalize_rect(rect);
  if (x0 == NULL || x1 == NULL || rect.w <= 0 || rect.h <= 0 ||
      abs_y < rect.y || abs_y >= rect.y + rect.h)
    {
      return false;
    }

  rx = (float)rect.w * 0.5f;
  ry = (float)rect.h * 0.5f;
  cx = (float)rect.x + rx;
  cy = (float)rect.y + ry;
  py = (float)abs_y + 0.5f;
  norm_y = (py - cy) / ry;
  inside = 1.0f - (norm_y * norm_y);
  if (inside < 0.0f)
    {
      return false;
    }

  dx = rx * sqrtf(inside);
  *x0 = (int32_t)ceilf(cx - dx - 0.5f);
  *x1 = (int32_t)floorf(cx + dx - 0.5f);
  return *x0 <= *x1;
}

fgfx_status_t fgfx_nemap_command_stream_fill_rect_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  uint32_t nemap_blend;
  fgfx_status_t status;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  status = fgfx_nemap_blend_from_fgfx(blend, &nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_COLOR, fgfx_nemap_pack_rgba(color));
  if (status != FGFX_OK)
    {
      return status;
    }

  return nemap_command_stream_draw_box(stream, rect);
}

fgfx_status_t fgfx_nemap_command_stream_fill_rect_transformed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_transform2d_t transform,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  uint32_t nemap_blend;
  int64_t x0;
  int64_t y0;
  int64_t x1;
  int64_t y1;
  int32_t p0x;
  int32_t p0y;
  int32_t p1x;
  int32_t p1y;
  int32_t p2x;
  int32_t p2y;
  int32_t p3x;
  int32_t p3y;
  fgfx_status_t status;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  status = fgfx_nemap_blend_from_fgfx(blend, &nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  x0 = ((int64_t)rect.x) << 16;
  y0 = ((int64_t)rect.y) << 16;
  x1 = ((int64_t)rect.x + (int64_t)rect.w) << 16;
  y1 = ((int64_t)rect.y + (int64_t)rect.h) << 16;

  p0x = nemap_transform_apply_x(transform, x0, y0);
  p0y = nemap_transform_apply_y(transform, x0, y0);
  p1x = nemap_transform_apply_x(transform, x1, y0);
  p1y = nemap_transform_apply_y(transform, x1, y0);
  p2x = nemap_transform_apply_x(transform, x1, y1);
  p2y = nemap_transform_apply_y(transform, x1, y1);
  p3x = nemap_transform_apply_x(transform, x0, y1);
  p3y = nemap_transform_apply_y(transform, x0, y1);

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_COLOR, fgfx_nemap_pack_rgba(color));
  if (status != FGFX_OK)
    {
      return status;
    }

  return nemap_command_stream_draw_quad(
    stream, p0x, p0y, p1x, p1y, p2x, p2y, p3x, p3y);
}

static fgfx_status_t nemap_command_stream_write_gradient(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t r_init,
                               int32_t g_init,
                               int32_t b_init,
                               int32_t a_init,
                               int32_t r_dx,
                               int32_t r_dy,
                               int32_t g_dx,
                               int32_t g_dy,
                               int32_t b_dx,
                               int32_t b_dy,
                               int32_t a_dx,
                               int32_t a_dy)
{
  fgfx_status_t status;

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_RED_INIT, (uint32_t)r_init);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_GRE_INIT, (uint32_t)g_init);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_BLU_INIT, (uint32_t)b_init);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ALF_INIT, (uint32_t)a_init);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_RED_DX, (uint32_t)r_dx);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_RED_DY, (uint32_t)r_dy);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_GRE_DX, (uint32_t)g_dx);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_GRE_DY, (uint32_t)g_dy);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_BLU_DX, (uint32_t)b_dx);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_BLU_DY, (uint32_t)b_dy);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ALF_DX, (uint32_t)a_dx);
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ALF_DY, (uint32_t)a_dy);
}

fgfx_status_t fgfx_nemap_command_stream_gradient_rect_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_color_t c0,
                               fgfx_color_t c1,
                               bool vertical,
                               fgfx_blend_t blend)
{
  uint32_t nemap_blend;
  int32_t den;
  float r_step;
  float g_step;
  float b_step;
  float a_step;
  int32_t r_delta;
  int32_t g_delta;
  int32_t b_delta;
  int32_t a_delta;
  fgfx_status_t status;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  den = vertical ? rect.h - 1 : rect.w - 1;
  if (den <= 0)
    {
      return fgfx_nemap_command_stream_fill_rect_basic(stream, rect, c0,
                                                       blend);
    }

  status = fgfx_nemap_blend_from_fgfx(blend, &nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  r_step = ((float)c1.r - (float)c0.r) / (float)den;
  g_step = ((float)c1.g - (float)c0.g) / (float)den;
  b_step = ((float)c1.b - (float)c0.b) / (float)den;
  a_step = ((float)c1.a - (float)c0.a) / (float)den;
  r_delta = nemap_f2fx_i32(r_step);
  g_delta = nemap_f2fx_i32(g_step);
  b_delta = nemap_f2fx_i32(b_step);
  a_delta = nemap_f2fx_i32(a_step);

  status = nemap_command_stream_write_gradient(
    stream, (int32_t)((uint32_t)c0.r << 16),
    (int32_t)((uint32_t)c0.g << 16),
    (int32_t)((uint32_t)c0.b << 16),
    (int32_t)((uint32_t)c0.a << 16),
    vertical ? 0 : r_delta, vertical ? r_delta : 0,
    vertical ? 0 : g_delta, vertical ? g_delta : 0,
    vertical ? 0 : b_delta, vertical ? b_delta : 0,
    vertical ? 0 : a_delta, vertical ? a_delta : 0);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  return nemap_command_stream_draw_box_flags(stream, rect,
                                            FGFX_NEMAP_DRAW_FLAG_GRADIENT);
}

static void nemap_command_stream_quad_start(int32_t p0x,
                                            int32_t p0y,
                                            int32_t p1x,
                                            int32_t p1y,
                                            int32_t p2x,
                                            int32_t p2y,
                                            int32_t p3x,
                                            int32_t p3y,
                                            int32_t *start_x,
                                            int32_t *start_y)
{
  int32_t xs[4];
  int32_t ys[4];
  int32_t best_x;
  int32_t best_y;
  size_t i;

  xs[0] = nemap_fixed_round_to_i32(p0x);
  ys[0] = nemap_fixed_round_to_i32(p0y);
  xs[1] = nemap_fixed_round_to_i32(p1x);
  ys[1] = nemap_fixed_round_to_i32(p1y);
  xs[2] = nemap_fixed_round_to_i32(p2x);
  ys[2] = nemap_fixed_round_to_i32(p2y);
  xs[3] = nemap_fixed_round_to_i32(p3x);
  ys[3] = nemap_fixed_round_to_i32(p3y);

  best_x = xs[0];
  best_y = ys[0];
  for (i = 1; i < 4; i++)
    {
      if (ys[i] < best_y || (ys[i] == best_y && xs[i] < best_x))
        {
          best_x = xs[i];
          best_y = ys[i];
        }
    }

  if (best_x < 0)
    {
      best_x = 0;
    }
  if (best_y < 0)
    {
      best_y = 0;
    }

  if (start_x != NULL)
    {
      *start_x = best_x;
    }
  if (start_y != NULL)
    {
      *start_y = best_y;
    }
}

static int32_t nemap_gradient_channel_init(uint8_t c0,
                                           uint8_t c1,
                                           float local_offset,
                                           int32_t den)
{
  float span = (float)c1 - (float)c0;
  return nemap_f2fx_i32((float)c0 + span * local_offset / (float)den);
}

static int32_t nemap_gradient_channel_delta(uint8_t c0,
                                            uint8_t c1,
                                            int32_t axis_step,
                                            int32_t den)
{
  float span = (float)c1 - (float)c0;
  float local_step = nemap_fixed16_to_float(axis_step);
  return nemap_f2fx_i32(span * local_step / (float)den);
}

fgfx_status_t fgfx_nemap_command_stream_gradient_rect_transformed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_transform2d_t transform,
                               fgfx_color_t c0,
                               fgfx_color_t c1,
                               bool vertical,
                               fgfx_blend_t blend)
{
  fgfx_transform2d_t inverse;
  uint32_t nemap_blend;
  int32_t den;
  int64_t x0;
  int64_t y0;
  int64_t x1;
  int64_t y1;
  int32_t p0x;
  int32_t p0y;
  int32_t p1x;
  int32_t p1y;
  int32_t p2x;
  int32_t p2y;
  int32_t p3x;
  int32_t p3y;
  int32_t start_x;
  int32_t start_y;
  int64_t start_fx;
  int64_t start_fy;
  int32_t local_axis;
  int64_t rect_axis;
  float local_offset;
  int32_t axis_dx;
  int32_t axis_dy;
  fgfx_status_t status;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  den = vertical ? rect.h - 1 : rect.w - 1;
  if (den <= 0)
    {
      return fgfx_nemap_command_stream_fill_rect_transformed_basic(
        stream, rect, transform, c0, blend);
    }

  if (!fgfx_transform2d_invert(transform, &inverse))
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  status = fgfx_nemap_blend_from_fgfx(blend, &nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  x0 = ((int64_t)rect.x) << 16;
  y0 = ((int64_t)rect.y) << 16;
  x1 = ((int64_t)rect.x + (int64_t)rect.w) << 16;
  y1 = ((int64_t)rect.y + (int64_t)rect.h) << 16;

  p0x = nemap_transform_apply_x(transform, x0, y0);
  p0y = nemap_transform_apply_y(transform, x0, y0);
  p1x = nemap_transform_apply_x(transform, x1, y0);
  p1y = nemap_transform_apply_y(transform, x1, y0);
  p2x = nemap_transform_apply_x(transform, x1, y1);
  p2y = nemap_transform_apply_y(transform, x1, y1);
  p3x = nemap_transform_apply_x(transform, x0, y1);
  p3y = nemap_transform_apply_y(transform, x0, y1);

  nemap_command_stream_quad_start(p0x, p0y, p1x, p1y, p2x, p2y,
                                  p3x, p3y, &start_x, &start_y);

  start_fx = ((int64_t)start_x) << 16;
  start_fy = ((int64_t)start_y) << 16;
  local_axis = vertical ?
               nemap_transform_apply_y(inverse, start_fx, start_fy) :
               nemap_transform_apply_x(inverse, start_fx, start_fy);
  rect_axis = ((int64_t)(vertical ? rect.y : rect.x)) << 16;
  local_offset = (float)((int64_t)local_axis - rect_axis) / 65536.0f;
  axis_dx = vertical ? inverse.m10 : inverse.m00;
  axis_dy = vertical ? inverse.m11 : inverse.m01;

  status = nemap_command_stream_write_gradient(
    stream,
    nemap_gradient_channel_init(c0.r, c1.r, local_offset, den),
    nemap_gradient_channel_init(c0.g, c1.g, local_offset, den),
    nemap_gradient_channel_init(c0.b, c1.b, local_offset, den),
    nemap_gradient_channel_init(c0.a, c1.a, local_offset, den),
    nemap_gradient_channel_delta(c0.r, c1.r, axis_dx, den),
    nemap_gradient_channel_delta(c0.r, c1.r, axis_dy, den),
    nemap_gradient_channel_delta(c0.g, c1.g, axis_dx, den),
    nemap_gradient_channel_delta(c0.g, c1.g, axis_dy, den),
    nemap_gradient_channel_delta(c0.b, c1.b, axis_dx, den),
    nemap_gradient_channel_delta(c0.b, c1.b, axis_dy, den),
    nemap_gradient_channel_delta(c0.a, c1.a, axis_dx, den),
    nemap_gradient_channel_delta(c0.a, c1.a, axis_dy, den));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  return nemap_command_stream_draw_quad_flags(
    stream, p0x, p0y, p1x, p1y, p2x, p2y, p3x, p3y,
    FGFX_NEMAP_DRAW_FLAG_GRADIENT);
}

fgfx_status_t fgfx_nemap_command_stream_stroke_rect_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               int32_t thickness,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  fgfx_status_t status;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0 || thickness <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (thickness >= rect.w - thickness ||
      thickness >= rect.h - thickness)
    {
      return fgfx_nemap_command_stream_fill_rect_basic(stream, rect, color,
                                                       blend);
    }

  status = fgfx_nemap_command_stream_fill_rect_basic(
    stream, (fgfx_rect_t){rect.x, rect.y, rect.w, thickness}, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_fill_rect_basic(
    stream,
    (fgfx_rect_t){rect.x, rect.y + rect.h - thickness, rect.w, thickness},
    color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_fill_rect_basic(
    stream,
    (fgfx_rect_t){rect.x, rect.y + thickness, thickness,
                  rect.h - (thickness * 2)}, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_fill_rect_basic(
    stream,
    (fgfx_rect_t){rect.x + rect.w - thickness, rect.y + thickness,
                  thickness, rect.h - (thickness * 2)}, color, blend);
}

fgfx_status_t fgfx_nemap_command_stream_stroke_rect_transformed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               int32_t thickness,
                               fgfx_transform2d_t transform,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  fgfx_status_t status;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0 || thickness <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (thickness >= rect.w - thickness ||
      thickness >= rect.h - thickness)
    {
      return fgfx_nemap_command_stream_fill_rect_transformed_basic(
        stream, rect, transform, color, blend);
    }

  status = fgfx_nemap_command_stream_fill_rect_transformed_basic(
    stream, (fgfx_rect_t){rect.x, rect.y, rect.w, thickness},
    transform, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_fill_rect_transformed_basic(
    stream,
    (fgfx_rect_t){rect.x, rect.y + rect.h - thickness, rect.w, thickness},
    transform, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_fill_rect_transformed_basic(
    stream,
    (fgfx_rect_t){rect.x, rect.y + thickness, thickness,
                  rect.h - (thickness * 2)}, transform, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_fill_rect_transformed_basic(
    stream,
    (fgfx_rect_t){rect.x + rect.w - thickness, rect.y + thickness,
                  thickness, rect.h - (thickness * 2)},
    transform, color, blend);
}

fgfx_status_t fgfx_nemap_command_stream_fill_rounded_rect_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               int32_t radius,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  fgfx_status_t status;
  int32_t row;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  radius = nemap_clamped_radius(rect, radius);
  if (radius <= 0)
    {
      return fgfx_nemap_command_stream_fill_rect_basic(stream, rect, color,
                                                       blend);
    }

  status = nemap_command_stream_set_draw_color_blend(stream, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  for (row = 0; row < rect.h; row++)
    {
      int32_t x0;
      int32_t x1;

      if (!nemap_rounded_rect_span(rect, radius, row, &x0, &x1))
        {
          continue;
        }

      status = nemap_command_stream_draw_span(stream, rect.y + row, x0, x1);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_nemap_command_stream_fill_rounded_rect_radii_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_corner_radii_t radii,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  fgfx_status_t status;
  int32_t row;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  radii = nemap_clamped_corner_radii(rect, radii);
  if (radii.top_left == radii.top_right &&
      radii.top_left == radii.bottom_right &&
      radii.top_left == radii.bottom_left)
    {
      return fgfx_nemap_command_stream_fill_rounded_rect_basic(
        stream, rect, radii.top_left, color, blend);
    }

  status = nemap_command_stream_set_draw_color_blend(stream, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  for (row = 0; row < rect.h; row++)
    {
      int32_t x0;
      int32_t x1;

      if (!nemap_rounded_rect_radii_span(rect, radii, row, &x0, &x1))
        {
          continue;
        }

      status = nemap_command_stream_draw_span(stream, rect.y + row, x0, x1);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_nemap_command_stream_stroke_rounded_rect_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               int32_t radius,
                               int32_t thickness,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  fgfx_rect_t inner;
  int32_t inner_radius;
  fgfx_status_t status;
  int32_t row;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0 || thickness <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  radius = nemap_clamped_radius(rect, radius);
  inner = nemap_inset_rect(rect, thickness);
  if (inner.w <= 0 || inner.h <= 0)
    {
      return fgfx_nemap_command_stream_fill_rounded_rect_basic(
        stream, rect, radius, color, blend);
    }

  inner_radius = nemap_clamped_radius(inner, radius - thickness);
  status = nemap_command_stream_set_draw_color_blend(stream, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  for (row = 0; row < rect.h; row++)
    {
      int32_t y = rect.y + row;
      int32_t outer_x0;
      int32_t outer_x1;
      int32_t inner_x0;
      int32_t inner_x1;
      bool has_inner;

      if (!nemap_rounded_rect_span(rect, radius, row, &outer_x0, &outer_x1))
        {
          continue;
        }

      has_inner = y >= inner.y && y < inner.y + inner.h &&
        nemap_rounded_rect_span(inner, inner_radius, y - inner.y,
                                &inner_x0, &inner_x1);
      if (!has_inner)
        {
          status = nemap_command_stream_draw_span(stream, y,
                                                  outer_x0, outer_x1);
        }
      else
        {
          status = nemap_command_stream_draw_span(stream, y, outer_x0,
                                                  inner_x0 - 1);
          if (status == FGFX_OK)
            {
              status = nemap_command_stream_draw_span(stream, y,
                                                      inner_x1 + 1,
                                                      outer_x1);
            }
        }

      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return FGFX_OK;
}

static size_t nemap_rounded_rect_radii_styled_points(fgfx_rect_t rect,
                                          fgfx_corner_radii_t radii,
                                          int32_t *px,
                                          int32_t *py,
                                          size_t capacity);
static fgfx_status_t nemap_command_stream_polyline_styled_dashed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               const int32_t *px,
                               const int32_t *py,
                               size_t count,
                               bool closed,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend);

fgfx_status_t fgfx_nemap_command_stream_stroke_rounded_rect_radii_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_corner_radii_t radii,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  fgfx_rect_t inner;
  fgfx_corner_radii_t inner_radii;
  fgfx_status_t status;
  int32_t row;

  if (style == NULL || style->thickness <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (style->cap != FGFX_STROKE_CAP_BUTT ||
      style->join != FGFX_STROKE_JOIN_BEVEL)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return style->dash_count > 0 ? FGFX_OK : FGFX_ERR_INVALID;
    }

  radii = nemap_clamped_corner_radii(rect, radii);
  if (style->dash_count > 0)
    {
      int32_t px[64];
      int32_t py[64];
      size_t count = nemap_rounded_rect_radii_styled_points(
        rect, radii, px, py, sizeof(px) / sizeof(px[0]));

      return nemap_command_stream_polyline_styled_dashed_basic(
        stream, px, py, count, true, style, color, blend);
    }

  if (radii.top_left == radii.top_right &&
      radii.top_left == radii.bottom_right &&
      radii.top_left == radii.bottom_left)
    {
      return fgfx_nemap_command_stream_stroke_rounded_rect_basic(
        stream, rect, radii.top_left, style->thickness, color, blend);
    }

  inner = nemap_inset_rect(rect, style->thickness);
  if (inner.w <= 0 || inner.h <= 0)
    {
      return fgfx_nemap_command_stream_fill_rounded_rect_radii_basic(
        stream, rect, radii, color, blend);
    }

  inner_radii = (fgfx_corner_radii_t)
  {
    radii.top_left - style->thickness,
    radii.top_right - style->thickness,
    radii.bottom_right - style->thickness,
    radii.bottom_left - style->thickness
  };
  inner_radii = nemap_clamped_corner_radii(inner, inner_radii);

  status = nemap_command_stream_set_draw_color_blend(stream, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  for (row = 0; row < rect.h; row++)
    {
      int32_t y = rect.y + row;
      int32_t outer_x0;
      int32_t outer_x1;
      int32_t inner_x0;
      int32_t inner_x1;
      bool has_inner;

      if (!nemap_rounded_rect_radii_span(rect, radii, row,
                                         &outer_x0, &outer_x1))
        {
          continue;
        }

      has_inner = y >= inner.y && y < inner.y + inner.h &&
        nemap_rounded_rect_radii_span(inner, inner_radii, y - inner.y,
                                      &inner_x0, &inner_x1);
      if (!has_inner)
        {
          status = nemap_command_stream_draw_span(stream, y,
                                                  outer_x0, outer_x1);
        }
      else
        {
          status = nemap_command_stream_draw_span(stream, y, outer_x0,
                                                  inner_x0 - 1);
          if (status == FGFX_OK)
            {
              status = nemap_command_stream_draw_span(stream, y,
                                                      inner_x1 + 1,
                                                      outer_x1);
            }
        }

      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_nemap_command_stream_fill_ellipse_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  fgfx_status_t status;
  int32_t y;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  status = nemap_command_stream_set_draw_color_blend(stream, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  for (y = rect.y; y < rect.y + rect.h; y++)
    {
      int32_t x0;
      int32_t x1;

      if (!nemap_ellipse_span(rect, y, &x0, &x1))
        {
          continue;
        }

      status = nemap_command_stream_draw_span(stream, y, x0, x1);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_nemap_command_stream_stroke_ellipse_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               int32_t thickness,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  fgfx_rect_t inner;
  fgfx_status_t status;
  int32_t y;

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0 || thickness <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  inner = nemap_inset_rect(rect, thickness);
  if (inner.w <= 0 || inner.h <= 0)
    {
      return fgfx_nemap_command_stream_fill_ellipse_basic(stream, rect,
                                                          color, blend);
    }

  status = nemap_command_stream_set_draw_color_blend(stream, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  for (y = rect.y; y < rect.y + rect.h; y++)
    {
      int32_t outer_x0;
      int32_t outer_x1;
      int32_t inner_x0;
      int32_t inner_x1;
      bool has_inner;

      if (!nemap_ellipse_span(rect, y, &outer_x0, &outer_x1))
        {
          continue;
        }

      has_inner = nemap_ellipse_span(inner, y, &inner_x0, &inner_x1);
      if (!has_inner)
        {
          status = nemap_command_stream_draw_span(stream, y,
                                                  outer_x0, outer_x1);
        }
      else
        {
          status = nemap_command_stream_draw_span(stream, y, outer_x0,
                                                  inner_x0 - 1);
          if (status == FGFX_OK)
            {
              status = nemap_command_stream_draw_span(stream, y,
                                                      inner_x1 + 1,
                                                      outer_x1);
            }
        }

      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return FGFX_OK;
}

static size_t nemap_ellipse_styled_points(fgfx_rect_t rect,
                                          int32_t *px,
                                          int32_t *py,
                                          size_t capacity);
static fgfx_status_t nemap_command_stream_polyline_styled_dashed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               const int32_t *px,
                               const int32_t *py,
                               size_t count,
                               bool closed,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend);

fgfx_status_t fgfx_nemap_command_stream_stroke_ellipse_styled_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  if (style == NULL || style->thickness <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (style->cap != FGFX_STROKE_CAP_BUTT ||
      style->join != FGFX_STROKE_JOIN_BEVEL)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  if (style->dash_count > 0)
    {
      int32_t px[64];
      int32_t py[64];
      size_t count;

      rect = nemap_normalize_rect(rect);
      if (rect.w <= 0 || rect.h <= 0)
        {
          return FGFX_OK;
        }

      count = nemap_ellipse_styled_points(rect, px, py,
                                          sizeof(px) / sizeof(px[0]));
      return nemap_command_stream_polyline_styled_dashed_basic(
        stream, px, py, count, true, style, color, blend);
    }

  return fgfx_nemap_command_stream_stroke_ellipse_basic(
      stream, rect, style->thickness, color, blend);
}

fgfx_status_t fgfx_nemap_command_stream_line_basic(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t x0,
                               int32_t y0,
                               int32_t x1,
                               int32_t y1,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  uint32_t nemap_blend;
  fgfx_status_t status;

  status = fgfx_nemap_blend_from_fgfx(blend, &nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_DRAW_COLOR, fgfx_nemap_pack_rgba(color));
  if (status != FGFX_OK)
    {
      return status;
    }

  return nemap_command_stream_draw_line(stream, x0, y0, x1, y1);
}

static fgfx_status_t nemap_command_stream_line_styled_solid_basic(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t x0,
                               int32_t y0,
                               int32_t x1,
                               int32_t y1,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  double dx;
  double dy;
  double len;
  double half;
  double nx;
  double ny;
  double ex = 0.0;
  double ey = 0.0;
  double sx;
  double sy;
  double tx;
  double ty;
  fgfx_status_t status;

  if (style == NULL || style->thickness <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (style->dash_count > 0)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  dx = (double)x1 - (double)x0;
  dy = (double)y1 - (double)y0;
  len = sqrt(dx * dx + dy * dy);
  if (len <= 0.0)
    {
      if (style->cap == FGFX_STROKE_CAP_ROUND)
        {
          int32_t r = style->thickness / 2;
          return fgfx_nemap_command_stream_fill_ellipse_basic(
            stream, (fgfx_rect_t){x0 - r, y0 - r, style->thickness,
                                  style->thickness}, color, blend);
        }

      return FGFX_OK;
    }

  half = (double)style->thickness * 0.5;
  nx = -dy * half / len;
  ny = dx * half / len;
  if (style->cap == FGFX_STROKE_CAP_SQUARE)
    {
      ex = dx * half / len;
      ey = dy * half / len;
    }

  sx = (double)x0 - ex;
  sy = (double)y0 - ey;
  tx = (double)x1 + ex;
  ty = (double)y1 + ey;

  status = nemap_command_stream_set_draw_color_blend(stream, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = nemap_command_stream_draw_quad(
    stream,
    nemap_round_double_to_i32((sx + nx) * 65536.0),
    nemap_round_double_to_i32((sy + ny) * 65536.0),
    nemap_round_double_to_i32((tx + nx) * 65536.0),
    nemap_round_double_to_i32((ty + ny) * 65536.0),
    nemap_round_double_to_i32((tx - nx) * 65536.0),
    nemap_round_double_to_i32((ty - ny) * 65536.0),
    nemap_round_double_to_i32((sx - nx) * 65536.0),
    nemap_round_double_to_i32((sy - ny) * 65536.0));
  if (status != FGFX_OK || style->cap != FGFX_STROKE_CAP_ROUND)
    {
      return status;
    }

  {
    int32_t r = style->thickness / 2;
    fgfx_rect_t start_cap = {x0 - r, y0 - r, style->thickness,
                             style->thickness};
    fgfx_rect_t end_cap = {x1 - r, y1 - r, style->thickness,
                           style->thickness};

    status = fgfx_nemap_command_stream_fill_ellipse_basic(
      stream, start_cap, color, blend);
    if (status != FGFX_OK)
      {
        return status;
      }

    return fgfx_nemap_command_stream_fill_ellipse_basic(
      stream, end_cap, color, blend);
  }
}

static double nemap_dash_pattern_length(const fgfx_stroke_style_t *style)
{
  double total = 0.0;
  size_t i;

  if (style == NULL || style->dash_count == 0 ||
      style->dash_count > FGFX_STROKE_DASH_MAX)
    {
      return 0.0;
    }

  for (i = 0; i < style->dash_count; i++)
    {
      if (style->dash[i] <= 0)
        {
          return 0.0;
        }

      total += (double)style->dash[i];
    }

  return total;
}

static double nemap_point_distance(int32_t x0, int32_t y0,
                                   int32_t x1, int32_t y1)
{
  double dx = (double)x1 - (double)x0;
  double dy = (double)y1 - (double)y0;

  return sqrt(dx * dx + dy * dy);
}

static size_t nemap_append_point_unique(int32_t *px, int32_t *py,
                                        size_t count, size_t capacity,
                                        int32_t x, int32_t y)
{
  if (count > 0 && px[count - 1u] == x && py[count - 1u] == y)
    {
      return count;
    }

  if (count < capacity)
    {
      px[count] = x;
      py[count] = y;
      count++;
    }

  return count;
}

static size_t nemap_append_arc_points(int32_t *px,
                                      int32_t *py,
                                      size_t count,
                                      size_t capacity,
                                      double cx,
                                      double cy,
                                      double radius,
                                      double start,
                                      double end,
                                      int steps)
{
  int i;

  if (radius <= 0.0)
    {
      return count;
    }

  for (i = 0; i <= steps; i++)
    {
      double t = start + (end - start) * ((double)i / (double)steps);
      count = nemap_append_point_unique(
        px, py, count, capacity,
        nemap_round_double_to_i32(cx + cos(t) * radius),
        nemap_round_double_to_i32(cy + sin(t) * radius));
    }

  return count;
}

static size_t nemap_rounded_rect_radii_styled_points(fgfx_rect_t rect,
                                          fgfx_corner_radii_t radii,
                                          int32_t *px,
                                          int32_t *py,
                                          size_t capacity)
{
  const double pi = 3.14159265358979323846;
  const int steps = 5;
  size_t count = 0;

  rect = nemap_normalize_rect(rect);
  radii = nemap_clamped_corner_radii(rect, radii);

  count = nemap_append_point_unique(px, py, count, capacity,
                                    rect.x + radii.top_left, rect.y);
  count = nemap_append_point_unique(px, py, count, capacity,
                                    rect.x + rect.w - radii.top_right,
                                    rect.y);
  count = nemap_append_arc_points(px, py, count, capacity,
                                  (double)(rect.x + rect.w -
                                           radii.top_right),
                                  (double)(rect.y + radii.top_right),
                                  (double)radii.top_right,
                                  -pi * 0.5, 0.0, steps);
  count = nemap_append_point_unique(px, py, count, capacity,
                                    rect.x + rect.w,
                                    rect.y + rect.h -
                                    radii.bottom_right);
  count = nemap_append_arc_points(px, py, count, capacity,
                                  (double)(rect.x + rect.w -
                                           radii.bottom_right),
                                  (double)(rect.y + rect.h -
                                           radii.bottom_right),
                                  (double)radii.bottom_right,
                                  0.0, pi * 0.5, steps);
  count = nemap_append_point_unique(px, py, count, capacity,
                                    rect.x + radii.bottom_left,
                                    rect.y + rect.h);
  count = nemap_append_arc_points(px, py, count, capacity,
                                  (double)(rect.x + radii.bottom_left),
                                  (double)(rect.y + rect.h -
                                           radii.bottom_left),
                                  (double)radii.bottom_left,
                                  pi * 0.5, pi, steps);
  count = nemap_append_point_unique(px, py, count, capacity,
                                    rect.x, rect.y + radii.top_left);
  count = nemap_append_arc_points(px, py, count, capacity,
                                  (double)(rect.x + radii.top_left),
                                  (double)(rect.y + radii.top_left),
                                  (double)radii.top_left,
                                  pi, pi * 1.5, steps);

  return count;
}

static size_t nemap_ellipse_styled_points(fgfx_rect_t rect,
                                          int32_t *px,
                                          int32_t *py,
                                          size_t capacity)
{
  const double pi = 3.14159265358979323846;
  const int steps = 40;
  double cx = (double)rect.x + (double)rect.w * 0.5;
  double cy = (double)rect.y + (double)rect.h * 0.5;
  double rx = (double)rect.w * 0.5;
  double ry = (double)rect.h * 0.5;
  size_t count = 0;
  int i;

  for (i = 0; i < steps; i++)
    {
      double t = ((double)i / (double)steps) * 2.0 * pi;
      count = nemap_append_point_unique(
        px, py, count, capacity,
        nemap_round_double_to_i32(cx + cos(t) * rx),
        nemap_round_double_to_i32(cy + sin(t) * ry));
    }

  return count;
}

static fgfx_status_t nemap_command_stream_polyline_styled_dashed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               const int32_t *px,
                               const int32_t *py,
                               size_t count,
                               bool closed,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend);

static fgfx_status_t nemap_command_stream_line_styled_dashed_phase_basic(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t x0,
                               int32_t y0,
                               int32_t x1,
                               int32_t y1,
                               const fgfx_stroke_style_t *style,
                               double dash_phase,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  fgfx_stroke_style_t solid_style;
  double dx;
  double dy;
  double len;
  double total;
  double pos = 0.0;
  double pattern_pos;
  double remaining;
  size_t index = 0;
  fgfx_status_t status = FGFX_OK;

  if (style == NULL || style->thickness <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (style->cap != FGFX_STROKE_CAP_BUTT ||
      style->dash_count == 0 ||
      style->dash_count > FGFX_STROKE_DASH_MAX ||
      (style->dash_count & 1u) != 0u)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  total = nemap_dash_pattern_length(style);
  if (total <= 0.0)
    {
      return FGFX_ERR_INVALID;
    }

  dx = (double)x1 - (double)x0;
  dy = (double)y1 - (double)y0;
  len = sqrt(dx * dx + dy * dy);
  if (len <= 0.0)
    {
      return FGFX_OK;
    }

  pattern_pos = fmod(dash_phase, total);
  if (pattern_pos < 0.0)
    {
      pattern_pos += total;
    }

  while (pattern_pos >= (double)style->dash[index])
    {
      pattern_pos -= (double)style->dash[index];
      index = (index + 1u) % style->dash_count;
    }

  remaining = (double)style->dash[index] - pattern_pos;
  solid_style = *style;
  solid_style.dash_count = 0;

  while (pos < len)
    {
      double next = pos + remaining;

      if (next > len)
        {
          next = len;
        }

      if ((index & 1u) == 0u && next > pos)
        {
          double t0 = pos / len;
          double t1 = next / len;

          status = nemap_command_stream_line_styled_solid_basic(
            stream,
            nemap_round_double_to_i32((double)x0 + dx * t0),
            nemap_round_double_to_i32((double)y0 + dy * t0),
            nemap_round_double_to_i32((double)x0 + dx * t1),
            nemap_round_double_to_i32((double)y0 + dy * t1),
            &solid_style, color, blend);
          if (status != FGFX_OK)
            {
              return status;
            }
        }

      pos = next;
      if (pos >= len)
        {
          break;
        }

      index = (index + 1u) % style->dash_count;
      remaining = (double)style->dash[index];
    }

  return FGFX_OK;
}

static fgfx_status_t nemap_command_stream_line_styled_dashed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t x0,
                               int32_t y0,
                               int32_t x1,
                               int32_t y1,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  return nemap_command_stream_line_styled_dashed_phase_basic(
    stream, x0, y0, x1, y1, style, (double)style->dash_phase, color, blend);
}

static fgfx_status_t nemap_command_stream_polyline_styled_dashed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               const int32_t *px,
                               const int32_t *py,
                               size_t count,
                               bool closed,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  size_t segment_count;
  double phase;
  size_t i;

  if (px == NULL || py == NULL || style == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (count < 2)
    {
      return FGFX_OK;
    }

  if (style->cap != FGFX_STROKE_CAP_BUTT ||
      style->dash_count == 0 ||
      style->join != FGFX_STROKE_JOIN_BEVEL)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  segment_count = closed ? count : count - 1u;
  phase = (double)style->dash_phase;
  for (i = 0; i < segment_count; i++)
    {
      size_t next = (i + 1u) % count;
      fgfx_status_t status =
        nemap_command_stream_line_styled_dashed_phase_basic(
          stream, px[i], py[i], px[next], py[next], style, phase,
          color, blend);
      if (status != FGFX_OK)
        {
          return status;
        }

      phase += nemap_point_distance(px[i], py[i], px[next], py[next]);
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_nemap_command_stream_line_styled_basic(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t x0,
                               int32_t y0,
                               int32_t x1,
                               int32_t y1,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  if (style == NULL || style->thickness <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (style->dash_count > 0)
    {
      return nemap_command_stream_line_styled_dashed_basic(
        stream, x0, y0, x1, y1, style, color, blend);
    }

  return nemap_command_stream_line_styled_solid_basic(
    stream, x0, y0, x1, y1, style, color, blend);
}

fgfx_status_t fgfx_nemap_command_stream_stroke_rect_styled_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_transform2d_t transform,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  int64_t x0;
  int64_t y0;
  int64_t x1;
  int64_t y1;
  int32_t px[4];
  int32_t py[4];
  fgfx_status_t status;

  if (style == NULL || style->thickness <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (style->join != FGFX_STROKE_JOIN_BEVEL ||
      (style->dash_count > 0 && style->cap != FGFX_STROKE_CAP_BUTT) ||
      (style->dash_count == 0 && style->cap == FGFX_STROKE_CAP_ROUND))
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  rect = nemap_normalize_rect(rect);
  if (rect.w <= 0 || rect.h <= 0)
    {
      return FGFX_OK;
    }

  x0 = rect.x;
  y0 = rect.y;
  x1 = (int64_t)rect.x + (int64_t)rect.w;
  y1 = (int64_t)rect.y + (int64_t)rect.h;
  nemap_transform_rect_corner(transform, x0, y0, &px[0], &py[0]);
  nemap_transform_rect_corner(transform, x1, y0, &px[1], &py[1]);
  nemap_transform_rect_corner(transform, x1, y1, &px[2], &py[2]);
  nemap_transform_rect_corner(transform, x0, y1, &px[3], &py[3]);

  if (style->dash_count > 0)
    {
      double phase = (double)style->dash_phase;

      status = nemap_command_stream_line_styled_dashed_phase_basic(
        stream, px[0], py[0], px[1], py[1], style, phase, color, blend);
      if (status != FGFX_OK)
        {
          return status;
        }

      phase += nemap_point_distance(px[0], py[0], px[1], py[1]);
      status = nemap_command_stream_line_styled_dashed_phase_basic(
        stream, px[1], py[1], px[2], py[2], style, phase, color, blend);
      if (status != FGFX_OK)
        {
          return status;
        }

      phase += nemap_point_distance(px[1], py[1], px[2], py[2]);
      status = nemap_command_stream_line_styled_dashed_phase_basic(
        stream, px[2], py[2], px[3], py[3], style, phase, color, blend);
      if (status != FGFX_OK)
        {
          return status;
        }

      phase += nemap_point_distance(px[2], py[2], px[3], py[3]);
      return nemap_command_stream_line_styled_dashed_phase_basic(
        stream, px[3], py[3], px[0], py[0], style, phase, color, blend);
    }

  status = fgfx_nemap_command_stream_line_styled_basic(
    stream, px[0], py[0], px[1], py[1], style, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_line_styled_basic(
    stream, px[1], py[1], px[2], py[2], style, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_line_styled_basic(
    stream, px[2], py[2], px[3], py[3], style, color, blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_line_styled_basic(
    stream, px[3], py[3], px[0], py[0], style, color, blend);
}

static fgfx_status_t nemap_command_stream_matrix2x3(
                               fgfx_nemap_command_stream_t *stream,
                               float m00,
                               float m01,
                               float m02,
                               float m10,
                               float m11,
                               float m12)
{
  fgfx_status_t status;

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_MM12, nemap_float_bits(m12));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_MM02, nemap_float_bits(m02));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_MM00, nemap_float_bits(m00));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_MM01, nemap_float_bits(m01));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_MM10, nemap_float_bits(m10));
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_MM11, nemap_float_bits(m11));
}

static fgfx_status_t nemap_command_stream_texture_opacity_blend(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_blend_t blend,
                               fgfx_alpha_mode_t alpha_mode,
                               uint8_t opacity)
{
  static const uint32_t modulate_cmd_base_low = 0x080c0000u;
  static const uint32_t modulate_cmd_base_high = 0x00002004u;
  const uint32_t p_pixout = 2u;
  const uint32_t r1_c1rgb = 17u;
  const uint32_t r1_111 = 29u;
  const uint32_t a1_c1a = 12u;
  const uint32_t a_mul = 3u;
  const uint32_t prefetch_tex1_low = 0x00008000u;
  const uint32_t target0_preload_high = 0x0000141fu;
  uint32_t shader[2];
  uint32_t nemap_blend;
  fgfx_status_t status;

  status = fgfx_nemap_blend_from_fgfx(blend, &nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  if (opacity == 255u)
    {
      return fgfx_nemap_command_stream_write(
        stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, nemap_blend);
    }

  status = fgfx_nemap_command_stream_set_const_color(
    stream, 1u, nemap_opacity_const_color(opacity));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_matmul_bypass(stream, false);
  if (status != FGFX_OK)
    {
      return status;
    }

  shader[0] = modulate_cmd_base_low | p_pixout;
  shader[1] = modulate_cmd_base_high | 0x80000000u |
              (((blend == FGFX_BLEND_ADD ||
                 alpha_mode == FGFX_ALPHA_PREMULTIPLIED) ?
                r1_c1rgb : r1_111) << 14) |
              (a1_c1a << 5) | a_mul;
  status = fgfx_nemap_command_stream_load_frag_shader(stream, shader, 1u, 0u);
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_set_frag_ptr(
    stream, prefetch_tex1_low | (target0_preload_high << 16));
}

fgfx_status_t fgfx_nemap_command_stream_blit_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t src_rect,
                               fgfx_rect_t dst_rect,
                               fgfx_blend_t blend,
                               fgfx_alpha_mode_t alpha_mode,
                               uint8_t opacity)
{
  float scale_x;
  float scale_y;
  float translate_x;
  float translate_y;
  fgfx_status_t status;

  src_rect = nemap_normalize_rect(src_rect);
  dst_rect = nemap_normalize_rect(dst_rect);
  if (src_rect.w <= 0 || src_rect.h <= 0 ||
      dst_rect.w <= 0 || dst_rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  scale_x = (float)src_rect.w / (float)dst_rect.w;
  scale_y = (float)src_rect.h / (float)dst_rect.h;
  translate_x = -((float)dst_rect.x * scale_x) + (float)src_rect.x;
  translate_y = -((float)dst_rect.y * scale_y) + (float)src_rect.y;

  status = nemap_command_stream_matrix2x3(stream, scale_x, 0.0f,
                                          translate_x, 0.0f, scale_y,
                                          translate_y);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = nemap_command_stream_texture_opacity_blend(stream, blend,
                                                      alpha_mode, opacity);
  if (status != FGFX_OK)
    {
      return status;
    }

  return nemap_command_stream_draw_box(stream, dst_rect);
}

fgfx_status_t fgfx_nemap_command_stream_blit_affine_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_transform2d_t dst_to_src,
                               fgfx_rect_t dst_rect,
                               fgfx_blend_t blend,
                               fgfx_alpha_mode_t alpha_mode,
                               uint8_t opacity)
{
  fgfx_status_t status;

  dst_rect = nemap_normalize_rect(dst_rect);
  if (dst_rect.w <= 0 || dst_rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  status = nemap_command_stream_matrix2x3(
    stream,
    nemap_fixed16_to_float(dst_to_src.m00),
    nemap_fixed16_to_float(dst_to_src.m01),
    nemap_fixed16_to_float(dst_to_src.m02),
    nemap_fixed16_to_float(dst_to_src.m10),
    nemap_fixed16_to_float(dst_to_src.m11),
    nemap_fixed16_to_float(dst_to_src.m12));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = nemap_command_stream_texture_opacity_blend(stream, blend,
                                                      alpha_mode, opacity);
  if (status != FGFX_OK)
    {
      return status;
    }

  return nemap_command_stream_draw_box(stream, dst_rect);
}

fgfx_status_t fgfx_nemap_command_stream_mask_blend_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t mask_rect,
                               fgfx_rect_t dst_rect,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  float scale_x;
  float scale_y;
  float translate_x;
  float translate_y;
  uint32_t nemap_blend;
  fgfx_status_t status;

  mask_rect = nemap_normalize_rect(mask_rect);
  dst_rect = nemap_normalize_rect(dst_rect);
  if (mask_rect.w <= 0 || mask_rect.h <= 0 ||
      dst_rect.w <= 0 || dst_rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  scale_x = (float)mask_rect.w / (float)dst_rect.w;
  scale_y = (float)mask_rect.h / (float)dst_rect.h;
  translate_x = -((float)dst_rect.x * scale_x) + (float)mask_rect.x;
  translate_y = -((float)dst_rect.y * scale_y) + (float)mask_rect.y;

  status = nemap_command_stream_matrix2x3(stream, scale_x, 0.0f,
                                          translate_x, 0.0f, scale_y,
                                          translate_y);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_mask_blend_from_fgfx(blend, &nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_set_tex_color(stream, color);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  return nemap_command_stream_draw_box(stream, dst_rect);
}

fgfx_status_t fgfx_nemap_command_stream_mask_blend_transformed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_transform2d_t target_to_mask,
                               fgfx_rect_t dst_rect,
                               fgfx_color_t color,
                               fgfx_blend_t blend)
{
  uint32_t nemap_blend;
  fgfx_status_t status;

  dst_rect = nemap_normalize_rect(dst_rect);
  if (dst_rect.w <= 0 || dst_rect.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  status = nemap_command_stream_matrix2x3(
    stream,
    nemap_fixed16_to_float(target_to_mask.m00),
    nemap_fixed16_to_float(target_to_mask.m01),
    nemap_fixed16_to_float(target_to_mask.m02),
    nemap_fixed16_to_float(target_to_mask.m10),
    nemap_fixed16_to_float(target_to_mask.m11),
    nemap_fixed16_to_float(target_to_mask.m12));
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_mask_blend_from_fgfx(blend, &nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_set_tex_color(stream, color);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_write(
    stream, FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE, nemap_blend);
  if (status != FGFX_OK)
    {
      return status;
    }

  return nemap_command_stream_draw_box(stream, dst_rect);
}

static bool nemap_command_stream_transform_is_identity(
                               fgfx_transform2d_t transform)
{
  return transform.m00 == (1 << 16) && transform.m01 == 0 &&
         transform.m02 == 0 && transform.m10 == 0 &&
         transform.m11 == (1 << 16) && transform.m12 == 0;
}

static fgfx_status_t nemap_surface_bus(
                               const fgfx_nemap_platform_ops_t *platform,
                               const fgfx_surface_t *surface,
                               uintptr_t *bus)
{
  if (platform == NULL || surface == NULL || bus == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (surface->pixels == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (platform->addr_to_bus == NULL)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  return platform->addr_to_bus(platform->userdata, surface->pixels, bus);
}

fgfx_status_t fgfx_nemap_command_stream_encode_buffer(
                               const fgfx_nemap_platform_ops_t *platform,
                               const fgfx_nemap_cmd_buffer_t *commands,
                               const fgfx_surface_t *target,
                               fgfx_nemap_command_stream_t *stream)
{
  fgfx_status_t status;
  uintptr_t bus;
  size_t i;

  if (platform == NULL || commands == NULL || stream == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (commands->overflow)
    {
      return FGFX_ERR_OVERFLOW;
    }

  if (commands->count > commands->capacity)
    {
      return FGFX_ERR_OVERFLOW;
    }

  if (commands->count > 0u && commands->commands == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  for (i = 0; i < commands->count; i++)
    {
      const fgfx_nemap_cmd_t *cmd = &commands->commands[i];

      switch (cmd->kind)
        {
        case FGFX_NEMAP_CMD_SET_TARGET:
          status = nemap_surface_bus(platform, target, &bus);
          if (status != FGFX_OK)
            {
              return status;
            }

          status = fgfx_nemap_command_stream_bind_target(stream, bus, target);
          break;

        case FGFX_NEMAP_CMD_SET_CLIP:
          status = fgfx_nemap_command_stream_set_clip(stream, cmd->rect);
          break;

        case FGFX_NEMAP_CMD_FILL:
          status = fgfx_nemap_command_stream_fill_rect_basic(
            stream, cmd->dst_rect, cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_FILL_QUAD:
          status = fgfx_nemap_command_stream_fill_rect_transformed_basic(
            stream, cmd->dst_rect, cmd->transform, cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_GRADIENT:
          status = fgfx_nemap_command_stream_gradient_rect_basic(
            stream, cmd->dst_rect, cmd->c0, cmd->c1, cmd->vertical,
            cmd->blend);
          break;

        case FGFX_NEMAP_CMD_GRADIENT_QUAD:
          status = fgfx_nemap_command_stream_gradient_rect_transformed_basic(
            stream, cmd->dst_rect, cmd->transform, cmd->c0, cmd->c1,
            cmd->vertical, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_STROKE_RECT:
          status = fgfx_nemap_command_stream_stroke_rect_basic(
            stream, cmd->rect, cmd->thickness, cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_STROKE_RECT_TRANSFORMED:
          status = fgfx_nemap_command_stream_stroke_rect_transformed_basic(
            stream, cmd->rect, cmd->thickness, cmd->transform,
            cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_STROKE_RECT_STYLED:
          status = fgfx_nemap_command_stream_stroke_rect_styled_basic(
            stream, cmd->rect, cmd->transform, &cmd->style,
            cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_FILL_ROUNDED_RECT:
          status = fgfx_nemap_command_stream_fill_rounded_rect_basic(
            stream, cmd->rect, cmd->radius, cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_FILL_ROUNDED_RECT_RADII:
          status = fgfx_nemap_command_stream_fill_rounded_rect_radii_basic(
            stream, cmd->rect, cmd->radii, cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT:
          status = fgfx_nemap_command_stream_stroke_rounded_rect_basic(
            stream, cmd->rect, cmd->radius, cmd->thickness,
            cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT_RADII:
          status = fgfx_nemap_command_stream_stroke_rounded_rect_radii_basic(
            stream, cmd->rect, cmd->radii, &cmd->style,
            cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_FILL_ELLIPSE:
          status = fgfx_nemap_command_stream_fill_ellipse_basic(
            stream, cmd->rect, cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_STROKE_ELLIPSE:
          status = fgfx_nemap_command_stream_stroke_ellipse_basic(
            stream, cmd->rect, cmd->thickness, cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_STROKE_ELLIPSE_STYLED:
          status = fgfx_nemap_command_stream_stroke_ellipse_styled_basic(
            stream, cmd->rect, &cmd->style, cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_LINE:
          status = fgfx_nemap_command_stream_line_basic(
            stream, cmd->x0, cmd->y0, cmd->x1, cmd->y1,
            cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_LINE_STYLED:
          status = fgfx_nemap_command_stream_line_styled_basic(
            stream, cmd->x0, cmd->y0, cmd->x1, cmd->y1,
            &cmd->style, cmd->color, cmd->blend);
          break;

        case FGFX_NEMAP_CMD_BLIT:
          if (cmd->alpha_mode != FGFX_ALPHA_STRAIGHT &&
              cmd->alpha_mode != FGFX_ALPHA_PREMULTIPLIED)
            {
              return FGFX_ERR_UNSUPPORTED;
            }

          status = nemap_surface_bus(platform, cmd->src, &bus);
          if (status != FGFX_OK)
            {
              return status;
            }

          status = fgfx_nemap_command_stream_bind_surface(
            stream, 1u, bus, cmd->src, cmd->filter);
          if (status != FGFX_OK)
            {
              return status;
            }

          status = fgfx_nemap_command_stream_blit_basic(
            stream, cmd->src_rect, cmd->dst_rect, cmd->blend,
            cmd->alpha_mode, cmd->opacity);
          break;

        case FGFX_NEMAP_CMD_BLIT_AFFINE:
          if (cmd->alpha_mode != FGFX_ALPHA_STRAIGHT &&
              cmd->alpha_mode != FGFX_ALPHA_PREMULTIPLIED)
            {
              return FGFX_ERR_UNSUPPORTED;
            }

          status = nemap_surface_bus(platform, cmd->src, &bus);
          if (status != FGFX_OK)
            {
              return status;
            }

          status = fgfx_nemap_command_stream_bind_surface(
            stream, 1u, bus, cmd->src, cmd->filter);
          if (status != FGFX_OK)
            {
              return status;
            }

          status = fgfx_nemap_command_stream_blit_affine_basic(
            stream, cmd->transform, cmd->dst_rect, cmd->blend,
            cmd->alpha_mode, cmd->opacity);
          break;

        case FGFX_NEMAP_CMD_MASK_BLEND:
          if (cmd->mask == NULL || cmd->mask->format != FGFX_FORMAT_A8)
            {
              return FGFX_ERR_UNSUPPORTED;
            }

          status = nemap_surface_bus(platform, cmd->mask, &bus);
          if (status != FGFX_OK)
            {
              return status;
            }

          status = fgfx_nemap_command_stream_bind_surface(
            stream, 1u, bus, cmd->mask, FGFX_FILTER_NEAREST);
          if (status != FGFX_OK)
            {
              return status;
            }

          if (nemap_command_stream_transform_is_identity(cmd->transform))
            {
              status = fgfx_nemap_command_stream_mask_blend_basic(
                stream, cmd->src_rect, cmd->dst_rect, cmd->color,
                cmd->blend);
            }
          else
            {
              status = fgfx_nemap_command_stream_mask_blend_transformed_basic(
                stream, cmd->transform, cmd->dst_rect, cmd->color,
                cmd->blend);
            }
          break;

        case FGFX_NEMAP_CMD_BARRIER:
          status = FGFX_OK;
          break;

        case FGFX_NEMAP_CMD_OVERFLOW:
          return FGFX_ERR_OVERFLOW;

        default:
          return FGFX_ERR_UNSUPPORTED;
        }

      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return stream->overflow ? FGFX_ERR_OVERFLOW : FGFX_OK;
}

fgfx_status_t fgfx_nemap_command_stream_submit(
                               const fgfx_nemap_platform_ops_t *platform,
                               const fgfx_nemap_command_stream_t *stream,
                               bool wait_completion,
                               uint32_t timeout_ms)
{
  fgfx_status_t status;
  uint32_t *words;
  void *cpu = NULL;
  uintptr_t bus = 0;
  size_t bytes;
  size_t i;

  if (platform == NULL || stream == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (stream->overflow)
    {
      return FGFX_ERR_OVERFLOW;
    }

  if (stream->count == 0)
    {
      return FGFX_OK;
    }

  if (stream->entries == NULL ||
      stream->count > (SIZE_MAX / (2u * sizeof(uint32_t))))
    {
      return FGFX_ERR_INVALID;
    }

  if (!fgfx_nemap_platform_can_submit(platform))
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  bytes = stream->count * 2u * sizeof(uint32_t);
  status = platform->cmd_alloc(platform->userdata, bytes, &cpu, &bus);
  if (status != FGFX_OK)
    {
      return status;
    }

  if (cpu == NULL)
    {
      platform->cmd_free(platform->userdata, cpu, bytes);
      return FGFX_ERR_INVALID;
    }

  words = (uint32_t *)cpu;
  for (i = 0; i < stream->count; i++)
    {
      words[i * 2u] = stream->entries[i].reg;
      words[i * 2u + 1u] = stream->entries[i].value;
    }

  if (platform->cache_clean != NULL)
    {
      status = platform->cache_clean(platform->userdata, cpu, bytes);
      if (status != FGFX_OK)
        {
          platform->cmd_free(platform->userdata, cpu, bytes);
          return status;
        }
    }

  status = platform->submit(platform->userdata, bus, bytes);
  if (status == FGFX_OK && wait_completion && platform->wait != NULL)
    {
      status = platform->wait(platform->userdata, timeout_ms);
    }

  platform->cmd_free(platform->userdata, cpu, bytes);
  return status;
}
