/*
 * FGFX source note / FGFX 源码说明:
 * Private NEMAP backend contract. This is intentionally outside the public
 * fgfx.h ABI while the backend remains a frozen validation scaffold.
 * NEMAP 后端私有契约。后端仍是冻结验证 scaffold 时，不进入公共 fgfx.h ABI。
 */

#ifndef FGFX_NEMAP_INTERNAL_H
#define FGFX_NEMAP_INTERNAL_H

#include <fgfx/fgfx.h>

typedef enum
{
  FGFX_NEMAP_CMD_SET_TARGET = 0,
  FGFX_NEMAP_CMD_SET_CLIP = 1,
  FGFX_NEMAP_CMD_FILL = 2,
  FGFX_NEMAP_CMD_STROKE_RECT = 3,
  FGFX_NEMAP_CMD_LINE = 4,
  FGFX_NEMAP_CMD_BLIT = 5,
  FGFX_NEMAP_CMD_BLIT_AFFINE = 6,
  FGFX_NEMAP_CMD_GRADIENT = 7,
  FGFX_NEMAP_CMD_MASK_BLEND = 8,
  FGFX_NEMAP_CMD_BARRIER = 9,
  FGFX_NEMAP_CMD_SOFTWARE_HANDOFF = 10,
  FGFX_NEMAP_CMD_FALLBACK_SURFACE = 11,
  FGFX_NEMAP_CMD_COMPOSITE = 12,
  FGFX_NEMAP_CMD_FILL_ROUNDED_RECT = 13,
  FGFX_NEMAP_CMD_FILL_ROUNDED_RECT_RADII = 14,
  FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT = 15,
  FGFX_NEMAP_CMD_FILL_ELLIPSE = 16,
  FGFX_NEMAP_CMD_STROKE_ELLIPSE = 17,
  FGFX_NEMAP_CMD_UNSUPPORTED = 18,
  FGFX_NEMAP_CMD_OVERFLOW = 19,
  FGFX_NEMAP_CMD_FILL_QUAD = 20,
  FGFX_NEMAP_CMD_GRADIENT_QUAD = 21,
  FGFX_NEMAP_CMD_LINE_STYLED = 22,
  FGFX_NEMAP_CMD_STROKE_RECT_STYLED = 23,
  FGFX_NEMAP_CMD_STROKE_RECT_TRANSFORMED = 24,
  FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT_RADII = 25,
  FGFX_NEMAP_CMD_STROKE_ELLIPSE_STYLED = 26
} fgfx_nemap_cmd_kind_t;

typedef struct
{
  fgfx_nemap_cmd_kind_t kind;
  uint32_t op_index;
  uint32_t op_count;
  fgfx_rect_t rect;
  fgfx_rect_t src_rect;
  fgfx_rect_t dst_rect;
  fgfx_transform2d_t transform;
  const fgfx_surface_t *src;
  const fgfx_surface_t *mask;
  fgfx_color_t color;
  fgfx_color_t c0;
  fgfx_color_t c1;
  fgfx_blend_t blend;
  fgfx_filter_t filter;
  fgfx_alpha_mode_t alpha_mode;
  uint8_t opacity;
  fgfx_barrier_op_t barrier;
  int32_t thickness;
  int32_t radius;
  fgfx_corner_radii_t radii;
  fgfx_stroke_style_t style;
  int32_t x0;
  int32_t y0;
  int32_t x1;
  int32_t y1;
  bool vertical;
  uint32_t surface_id;
  fgfx_format_t format;
  uint32_t stride;
  uint32_t estimated_bytes;
  uint32_t backend_kind;
} fgfx_nemap_cmd_t;

typedef struct
{
  fgfx_nemap_cmd_t *commands;
  size_t count;
  size_t capacity;
  bool overflow;
} fgfx_nemap_cmd_buffer_t;

#define FGFX_NEMAP_REG_OFFSET_MASK 0x00000fffu
#define FGFX_NEMAP_HOLDCMD 0xff000000u
#define FGFX_NEMAP_REG_TEX0_BASE 0x000u
#define FGFX_NEMAP_REG_TEX0_FSTRIDE 0x004u
#define FGFX_NEMAP_REG_TEX0_RESXY 0x008u
#define FGFX_NEMAP_REG_TEX0_COLOR 0x00cu
#define FGFX_NEMAP_REG_TEX1_BASE 0x010u
#define FGFX_NEMAP_REG_TEX1_FSTRIDE 0x014u
#define FGFX_NEMAP_REG_TEX1_RESXY 0x018u
#define FGFX_NEMAP_REG_TEX1_COLOR 0x01cu
#define FGFX_NEMAP_REG_TEX2_BASE 0x020u
#define FGFX_NEMAP_REG_TEX2_FSTRIDE 0x024u
#define FGFX_NEMAP_REG_TEX2_RESXY 0x028u
#define FGFX_NEMAP_REG_TEX2_COLOR 0x02cu
#define FGFX_NEMAP_REG_TEX3_BASE 0x030u
#define FGFX_NEMAP_REG_TEX3_FSTRIDE 0x034u
#define FGFX_NEMAP_REG_TEX3_RESXY 0x038u
#define FGFX_NEMAP_REG_TEX3_COLOR 0x03cu
#define FGFX_NEMAP_REG_CMDSTATUS 0x0e8u
#define FGFX_NEMAP_REG_CMDRINGSTOP 0x0ecu
#define FGFX_NEMAP_REG_CMDADDR 0x0f0u
#define FGFX_NEMAP_REG_CMDSIZE 0x0f4u
#define FGFX_NEMAP_REG_INTERRUPT 0x0f8u
#define FGFX_NEMAP_REG_STATUS 0x0fcu
#define FGFX_NEMAP_REG_IMEM_ADDR 0x0c4u
#define FGFX_NEMAP_REG_IMEM_DATA_LOW 0x0c8u
#define FGFX_NEMAP_REG_IMEM_DATA_HIGH 0x0ccu
#define FGFX_NEMAP_REG_DRAW_CMD_NOHOLD 0x100u
#define FGFX_NEMAP_REG_DRAW_STARTXY 0x104u
#define FGFX_NEMAP_REG_DRAW_ENDXY 0x108u
#define FGFX_NEMAP_REG_DRAW_PT0_X 0x120u
#define FGFX_NEMAP_REG_DRAW_PT0_Y 0x124u
#define FGFX_NEMAP_REG_DRAW_PT1_X 0x130u
#define FGFX_NEMAP_REG_DRAW_PT1_Y 0x134u
#define FGFX_NEMAP_REG_DRAW_PT2_X 0x140u
#define FGFX_NEMAP_REG_DRAW_PT2_Y 0x144u
#define FGFX_NEMAP_REG_DRAW_PT3_X 0x150u
#define FGFX_NEMAP_REG_DRAW_PT3_Y 0x154u
#define FGFX_NEMAP_REG_CLIPMIN 0x110u
#define FGFX_NEMAP_REG_CLIPMAX 0x114u
#define FGFX_NEMAP_REG_MATMULT 0x118u
#define FGFX_NEMAP_REG_CODEPTR 0x11cu
#define FGFX_NEMAP_REG_DRAW_COLOR 0x12cu
#define FGFX_NEMAP_REG_CLID 0x148u
#define FGFX_NEMAP_REG_CLIPMIN1 0x158u
#define FGFX_NEMAP_REG_CLIPMAX1 0x15cu
#define FGFX_NEMAP_REG_MM00 0x160u
#define FGFX_NEMAP_REG_MM01 0x164u
#define FGFX_NEMAP_REG_MM02 0x168u
#define FGFX_NEMAP_REG_MM10 0x16cu
#define FGFX_NEMAP_REG_MM11 0x170u
#define FGFX_NEMAP_REG_MM12 0x174u
#define FGFX_NEMAP_REG_MM20 0x178u
#define FGFX_NEMAP_REG_MM21 0x17cu
#define FGFX_NEMAP_REG_MM22 0x180u
#define FGFX_NEMAP_REG_RED_DX 0x1a0u
#define FGFX_NEMAP_REG_RED_DY 0x1a4u
#define FGFX_NEMAP_REG_GRE_DX 0x1a8u
#define FGFX_NEMAP_REG_GRE_DY 0x1acu
#define FGFX_NEMAP_REG_BLU_DX 0x1b0u
#define FGFX_NEMAP_REG_BLU_DY 0x1b4u
#define FGFX_NEMAP_REG_ALF_DX 0x1b8u
#define FGFX_NEMAP_REG_ALF_DY 0x1bcu
#define FGFX_NEMAP_REG_RED_INIT 0x1c0u
#define FGFX_NEMAP_REG_GRE_INIT 0x1c4u
#define FGFX_NEMAP_REG_BLU_INIT 0x1c8u
#define FGFX_NEMAP_REG_ALF_INIT 0x1ccu
#define FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE 0x1d0u
#define FGFX_NEMAP_REG_ROPBLENDER_DST_CKEY 0x1d4u
#define FGFX_NEMAP_REG_ROPBLENDER_CONST_COLOR 0x1d8u
#define FGFX_NEMAP_REG_ZFUNC 0x1e0u
#define FGFX_NEMAP_REG_IDREG 0x1ecu
#define FGFX_NEMAP_REG_CONFIG 0x1f0u
#define FGFX_NEMAP_REG_CONFIGH 0x1f4u
#define FGFX_NEMAP_CONFIGH_GP_FLAGS 0x00000080u
#define FGFX_NEMAP_REG_C0 0x200u
#define FGFX_NEMAP_REG_C1 0x204u
#define FGFX_NEMAP_REG_C2 0x208u
#define FGFX_NEMAP_REG_C3 0x20cu
#define FGFX_NEMAP_REG_TEX0_BASE_L 0x800u
#define FGFX_NEMAP_REG_TEX0_BASE_H 0x804u
#define FGFX_NEMAP_REG_TEX1_BASE_L 0x808u
#define FGFX_NEMAP_REG_TEX1_BASE_H 0x80cu
#define FGFX_NEMAP_REG_TEX2_BASE_L 0x810u
#define FGFX_NEMAP_REG_TEX2_BASE_H 0x814u
#define FGFX_NEMAP_REG_TEX3_BASE_L 0x818u
#define FGFX_NEMAP_REG_TEX3_BASE_H 0x81cu
#define FGFX_NEMAP_REG_CMDRINGSTOP_L 0x840u
#define FGFX_NEMAP_REG_CMDRINGSTOP_H 0x844u
#define FGFX_NEMAP_REG_CMDADDR_L 0x848u
#define FGFX_NEMAP_REG_CMDADDR_H 0x84cu
#define FGFX_NEMAP_REG_GP_FLAGS 0xff4u
#define FGFX_NEMAP_REG_SYS_INTERRUPT 0xff8u
#define FGFX_NEMAP_REG_BUSERROR_MASK 0xffcu
#define FGFX_NEMAP_BUSERROR_MASK_ALL 0x0000007eu
#define FGFX_NEMAP_INTERRUPT_CL_COMPLETE 0x00000001u
#define FGFX_NEMAP_RINGSTOP_NOTRIGGER 0x00000002u
#define FGFX_NEMAP_RINGSTOP_ENABLE 0x00000004u
#define FGFX_NEMAP_CL_NOP 0x00010000u
#define FGFX_NEMAP_CL_PUSH 0x00020000u
#define FGFX_NEMAP_SUBMISSION_ID_MASK 0x00ffffffu
#define FGFX_NEMAP_FORMAT_RGBX8888 0x00u
#define FGFX_NEMAP_FORMAT_RGBA8888 0x01u
#define FGFX_NEMAP_FORMAT_XRGB8888 0x02u
#define FGFX_NEMAP_FORMAT_ARGB8888 0x03u
#define FGFX_NEMAP_FORMAT_RGB565 0x04u
#define FGFX_NEMAP_FORMAT_A8 0x08u
#define FGFX_NEMAP_FORMAT_L8 0x09u
#define FGFX_NEMAP_FORMAT_MASK 0x7fu
#define FGFX_NEMAP_FORMAT_DITHER 0x80u
#define FGFX_NEMAP_FILTER_PS 0x00u
#define FGFX_NEMAP_FILTER_BL 0x01u
#define FGFX_NEMAP_TEX_CLAMP 0x00u
#define FGFX_NEMAP_TEX_REPEAT (0x01u << 2)
#define FGFX_NEMAP_MATMULT_BYPASS 0x10000000u
#define FGFX_NEMAP_BF_ZERO 0x00u
#define FGFX_NEMAP_BF_ONE 0x01u
#define FGFX_NEMAP_BF_SRCALPHA 0x04u
#define FGFX_NEMAP_BF_INVSRCALPHA 0x05u
#define FGFX_NEMAP_BLOP_MODULATE_A 0x08000000u
#define FGFX_NEMAP_BLOP_MODULATE_RGB 0x20000000u
#define FGFX_NEMAP_BL_SIMPLE \
  (FGFX_NEMAP_BF_SRCALPHA | (FGFX_NEMAP_BF_INVSRCALPHA << 8))
#define FGFX_NEMAP_BL_SRC FGFX_NEMAP_BF_ONE
#define FGFX_NEMAP_BL_SRC_OVER \
  (FGFX_NEMAP_BF_ONE | (FGFX_NEMAP_BF_INVSRCALPHA << 8))
#define FGFX_NEMAP_BL_ADD \
  (FGFX_NEMAP_BF_ONE | (FGFX_NEMAP_BF_ONE << 8))
#define FGFX_NEMAP_PRELOAD_ADDR 31u
#define FGFX_NEMAP_DRAW_LINE 0x01u
#define FGFX_NEMAP_DRAW_BOX 0x02u
#define FGFX_NEMAP_DRAW_TRIANGLE 0x04u
#define FGFX_NEMAP_DRAW_QUAD 0x05u
#define FGFX_NEMAP_DRAW_FLAG_GRADIENT 0x08000000u

typedef struct
{
  uint32_t reg;
  uint32_t value;
} fgfx_nemap_reg_write_t;

typedef struct
{
  fgfx_nemap_reg_write_t *entries;
  size_t count;
  size_t capacity;
  bool overflow;
} fgfx_nemap_command_stream_t;

typedef enum
{
  FGFX_NEMAP_FEATURE_COMMAND_RING = 1u << 0,
  FGFX_NEMAP_FEATURE_CLIP2 = 1u << 1,
  FGFX_NEMAP_FEATURE_TEX3 = 1u << 2,
  FGFX_NEMAP_FEATURE_GP_FLAGS = 1u << 3,
  FGFX_NEMAP_FEATURE_BUS_ERROR_MASK = 1u << 4,
  FGFX_NEMAP_FEATURE_IMEM = 1u << 5,
  FGFX_NEMAP_FEATURE_ROP_BLENDER = 1u << 6
} fgfx_nemap_feature_t;

typedef struct
{
  const char *name;
  uint32_t observed_idreg;
  uint32_t config;
  uint32_t configh;
  uint32_t feature_flags;
  uint32_t surface_formats;
  uint32_t texture_formats;
  uint32_t blend_modes;
  uint32_t command_alignment;
  uint32_t cache_line_size;
} fgfx_nemap_ip_profile_t;

typedef struct
{
  void *userdata;
  fgfx_status_t (*reg_read)(void *userdata, uint32_t offset,
                            uint32_t *value);
  fgfx_status_t (*reg_write)(void *userdata, uint32_t offset,
                             uint32_t value);
  fgfx_status_t (*clock_enable)(void *userdata);
  fgfx_status_t (*reset)(void *userdata);
  fgfx_status_t (*cache_clean)(void *userdata, const void *ptr,
                               size_t len);
  fgfx_status_t (*cache_invalidate)(void *userdata, void *ptr,
                                    size_t len);
  fgfx_status_t (*addr_to_bus)(void *userdata, const void *ptr,
                               uintptr_t *bus_addr);
  fgfx_status_t (*cmd_alloc)(void *userdata, size_t bytes, void **cpu,
                             uintptr_t *bus);
  void (*cmd_free)(void *userdata, void *cpu, size_t bytes);
  fgfx_status_t (*submit)(void *userdata, uintptr_t cmd_bus,
                          size_t cmd_bytes);
  fgfx_status_t (*wait)(void *userdata, uint32_t timeout_ms);
} fgfx_nemap_platform_ops_t;

#if defined(FGFX_WITH_NEMAP_STM32) && FGFX_WITH_NEMAP_STM32
typedef struct
{
  const void *cpu_base;
  uintptr_t bus_base;
  size_t bytes;
} fgfx_nemap_memory_range_t;

typedef struct
{
  void *userdata;
  volatile uint32_t *regs;
  const fgfx_nemap_memory_range_t *memory_ranges;
  size_t memory_range_count;
  void *cmd_cpu;
  uintptr_t cmd_bus;
  size_t cmd_bytes;
  void *ring_cpu;
  uintptr_t ring_bus;
  size_t ring_bytes;
  uint32_t command_alignment;
  fgfx_status_t (*clock_enable)(void *userdata);
  fgfx_status_t (*reset)(void *userdata);
  fgfx_status_t (*cache_clean)(void *userdata, const void *ptr,
                               size_t len);
  fgfx_status_t (*cache_invalidate)(void *userdata, void *ptr,
                                    size_t len);
  fgfx_status_t (*wait)(void *userdata, uint32_t timeout_ms);
} fgfx_nemap_stm32_platform_config_t;

typedef struct
{
  fgfx_nemap_platform_ops_t ops;
  fgfx_nemap_stm32_platform_config_t config;
  bool cmd_in_use;
  size_t cmd_alloc_bytes;
  bool ring_ready;
  size_t ring_offset_words;
  size_t ring_limit_words;
  uint32_t last_submission_id;
} fgfx_nemap_stm32_platform_t;
#endif

typedef struct
{
  fgfx_backend_t backend;
  fgfx_caps_t caps;
  const fgfx_nemap_ip_profile_t *profile;
  const fgfx_nemap_platform_ops_t *platform;
  fgfx_nemap_cmd_buffer_t *commands;
} fgfx_nemap_backend_t;

void fgfx_nemap_cmd_buffer_init(fgfx_nemap_cmd_buffer_t *buffer,
                                fgfx_nemap_cmd_t *commands,
                                size_t capacity);
void fgfx_nemap_cmd_buffer_clear(fgfx_nemap_cmd_buffer_t *buffer);
uint32_t fgfx_nemap_pack_xy(int32_t x, int32_t y);
uint32_t fgfx_nemap_pack_rgba(fgfx_color_t color);
uint32_t fgfx_nemap_pack_resxy(uint32_t width, uint32_t height);
uint32_t fgfx_nemap_pack_fstride(uint32_t format, uint32_t mode,
                                 uint32_t stride);
fgfx_status_t fgfx_nemap_format_from_fgfx(fgfx_format_t format,
                                          uint32_t *nemap_format);
uint32_t fgfx_nemap_filter_from_fgfx(fgfx_filter_t filter);
fgfx_status_t fgfx_nemap_blend_from_fgfx(fgfx_blend_t blend,
                                         uint32_t *nemap_blend);
fgfx_status_t fgfx_nemap_mask_blend_from_fgfx(fgfx_blend_t blend,
                                             uint32_t *nemap_blend);
uint32_t fgfx_nemap_command_stream_entry_offset(
                               const fgfx_nemap_reg_write_t *entry);
void fgfx_nemap_command_stream_init(fgfx_nemap_command_stream_t *stream,
                                    fgfx_nemap_reg_write_t *entries,
                                    size_t capacity);
void fgfx_nemap_command_stream_clear(fgfx_nemap_command_stream_t *stream);
fgfx_status_t fgfx_nemap_command_stream_write(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t reg, uint32_t value);
fgfx_status_t fgfx_nemap_command_stream_write_hold(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t reg, uint32_t value);
fgfx_status_t fgfx_nemap_command_stream_set_clip(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect);
fgfx_status_t fgfx_nemap_command_stream_set_clip2(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect);
fgfx_status_t fgfx_nemap_command_stream_set_clid(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t clid);
fgfx_status_t fgfx_nemap_command_stream_request_completion_interrupt(
                               fgfx_nemap_command_stream_t *stream);
fgfx_status_t fgfx_nemap_command_stream_bind_surface_desc(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t slot,
                               uintptr_t bus_addr,
                               uint32_t width,
                               uint32_t height,
                               fgfx_format_t format,
                               uint32_t stride,
                               fgfx_filter_t filter);
fgfx_status_t fgfx_nemap_command_stream_bind_surface(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t slot,
                               uintptr_t bus_addr,
                               const fgfx_surface_t *surface,
                               fgfx_filter_t filter);
fgfx_status_t fgfx_nemap_command_stream_bind_target(
                               fgfx_nemap_command_stream_t *stream,
                               uintptr_t bus_addr,
                               const fgfx_surface_t *target);
fgfx_status_t fgfx_nemap_command_stream_set_tex_color(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_color_t color);
fgfx_status_t fgfx_nemap_command_stream_set_const_color(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t index,
                               fgfx_color_t color);
fgfx_status_t fgfx_nemap_command_stream_matmul_bypass(
                               fgfx_nemap_command_stream_t *stream,
                               bool enable);
fgfx_status_t fgfx_nemap_command_stream_set_frag_ptr(
                               fgfx_nemap_command_stream_t *stream,
                               uint32_t ptr);
fgfx_status_t fgfx_nemap_command_stream_load_frag_shader(
                               fgfx_nemap_command_stream_t *stream,
                               const uint32_t *instruction_words,
                               size_t instruction_count,
                               uint32_t codeptr);
fgfx_status_t fgfx_nemap_command_stream_bootstrap_pipeline(
                               fgfx_nemap_command_stream_t *stream);
fgfx_status_t fgfx_nemap_command_stream_fill_rect_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_fill_rect_transformed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_transform2d_t transform,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_gradient_rect_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_color_t c0,
                               fgfx_color_t c1,
                               bool vertical,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_gradient_rect_transformed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_transform2d_t transform,
                               fgfx_color_t c0,
                               fgfx_color_t c1,
                               bool vertical,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_stroke_rect_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               int32_t thickness,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_stroke_rect_transformed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               int32_t thickness,
                               fgfx_transform2d_t transform,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_fill_rounded_rect_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               int32_t radius,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_fill_rounded_rect_radii_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_corner_radii_t radii,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_stroke_rounded_rect_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               int32_t radius,
                               int32_t thickness,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_stroke_rounded_rect_radii_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_corner_radii_t radii,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_fill_ellipse_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_stroke_ellipse_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               int32_t thickness,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_stroke_ellipse_styled_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_line_basic(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t x0,
                               int32_t y0,
                               int32_t x1,
                               int32_t y1,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_line_styled_basic(
                               fgfx_nemap_command_stream_t *stream,
                               int32_t x0,
                               int32_t y0,
                               int32_t x1,
                               int32_t y1,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_stroke_rect_styled_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t rect,
                               fgfx_transform2d_t transform,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_blit_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t src_rect,
                               fgfx_rect_t dst_rect,
                               fgfx_blend_t blend,
                               fgfx_alpha_mode_t alpha_mode,
                               uint8_t opacity);
fgfx_status_t fgfx_nemap_command_stream_blit_affine_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_transform2d_t dst_to_src,
                               fgfx_rect_t dst_rect,
                               fgfx_blend_t blend,
                               fgfx_alpha_mode_t alpha_mode,
                               uint8_t opacity);
fgfx_status_t fgfx_nemap_command_stream_mask_blend_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_rect_t mask_rect,
                               fgfx_rect_t dst_rect,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_mask_blend_transformed_basic(
                               fgfx_nemap_command_stream_t *stream,
                               fgfx_transform2d_t target_to_mask,
                               fgfx_rect_t dst_rect,
                               fgfx_color_t color,
                               fgfx_blend_t blend);
fgfx_status_t fgfx_nemap_command_stream_encode_buffer(
                               const fgfx_nemap_platform_ops_t *platform,
                               const fgfx_nemap_cmd_buffer_t *commands,
                               const fgfx_surface_t *target,
                               fgfx_nemap_command_stream_t *stream);
fgfx_status_t fgfx_nemap_command_stream_submit(
                               const fgfx_nemap_platform_ops_t *platform,
                               const fgfx_nemap_command_stream_t *stream,
                               bool wait_completion,
                               uint32_t timeout_ms);
fgfx_status_t fgfx_nemap_platform_prepare(
                               const fgfx_nemap_platform_ops_t *platform);
fgfx_status_t fgfx_nemap_platform_submit_preflight(
                               const fgfx_nemap_platform_ops_t *platform,
                               const fgfx_nemap_ip_profile_t *profile);
fgfx_status_t fgfx_nemap_platform_clear_status(
                               const fgfx_nemap_platform_ops_t *platform);
fgfx_status_t fgfx_nemap_platform_disable_interrupts(
                               const fgfx_nemap_platform_ops_t *platform);
fgfx_status_t fgfx_nemap_platform_configure_bus_error_mask(
                               const fgfx_nemap_platform_ops_t *platform,
                               uint32_t mask);
fgfx_status_t fgfx_nemap_platform_read_system_interrupt(
                               const fgfx_nemap_platform_ops_t *platform,
                               uint32_t *status);
fgfx_status_t fgfx_nemap_platform_ack_system_interrupt(
                               const fgfx_nemap_platform_ops_t *platform,
                               uint32_t *status);
void fgfx_nemap_backend_init(fgfx_nemap_backend_t *backend,
                             fgfx_nemap_cmd_buffer_t *commands,
                             fgfx_caps_t caps);
void fgfx_nemap_backend_init_profile(fgfx_nemap_backend_t *backend,
                             fgfx_nemap_cmd_buffer_t *commands,
                             const fgfx_nemap_ip_profile_t *profile,
                             const fgfx_nemap_platform_ops_t *platform);
const fgfx_backend_t *fgfx_nemap_backend_as_backend(
                             const fgfx_nemap_backend_t *backend);
fgfx_status_t fgfx_nemap_encode_plan(fgfx_nemap_backend_t *backend,
                                     const fgfx_display_list_t *list,
                                     const fgfx_surface_t *target,
                                     const fgfx_frame_plan_t *plan);
fgfx_status_t fgfx_nemap_submit_plan(
                             fgfx_nemap_backend_t *backend,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan,
                             fgfx_nemap_reg_write_t *stream_entries,
                             size_t stream_capacity,
                             bool wait_completion,
                             uint32_t timeout_ms);
fgfx_caps_t fgfx_nemap_caps_from_profile(
                             const fgfx_nemap_ip_profile_t *profile);
const fgfx_nemap_platform_ops_t *fgfx_nemap_platform_null(void);
#if defined(FGFX_WITH_NEMAP_STM32) && FGFX_WITH_NEMAP_STM32
const fgfx_nemap_ip_profile_t *fgfx_nemap_profile_stm32h7rs(void);
const fgfx_nemap_ip_profile_t *fgfx_nemap_profile_stm32u5(void);
const fgfx_nemap_ip_profile_t *fgfx_nemap_profile_stm32n6(void);
fgfx_status_t fgfx_nemap_stm32_platform_init(
                             fgfx_nemap_stm32_platform_t *platform,
                             const fgfx_nemap_stm32_platform_config_t *config);
const fgfx_nemap_platform_ops_t *fgfx_nemap_stm32_platform_ops(
                             fgfx_nemap_stm32_platform_t *platform);
fgfx_status_t fgfx_nemap_stm32_platform_probe(
                             fgfx_nemap_stm32_platform_t *platform,
                             const fgfx_nemap_ip_profile_t *base_profile,
                             fgfx_nemap_ip_profile_t *out_profile);
#endif

#endif
