/*
 * FGFX source note / FGFX 源码说明:
 * C regression coverage for public semantics and planning invariants.
 * C 回归测试，覆盖公共语义和计划层不变量。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include <assert.h>
#include <string.h>

#include <fgfx/fgfx.h>

#include "../src/backends/nemap/fgfx_nemap_internal.h"

static fgfx_color_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
  fgfx_color_t color = {r, g, b, a};
  return color;
}

static fgfx_surface_t surface(uint32_t width, uint32_t height,
                              fgfx_format_t format)
{
  fgfx_surface_t out;
  uint32_t bpp = format == FGFX_FORMAT_RGB565 ? 2u :
                 format == FGFX_FORMAT_A8 ? 1u : 4u;

  memset(&out, 0, sizeof(out));
  out.width = width;
  out.height = height;
  out.stride = width * bpp;
  out.format = format;
  return out;
}

static fgfx_transform2d_t translation_transform(int32_t x, int32_t y)
{
  fgfx_transform2d_t transform = fgfx_transform2d_identity();

  transform.m02 = x << 16;
  transform.m12 = y << 16;
  return transform;
}

static fgfx_caps_t nemap_caps(void)
{
  fgfx_caps_t caps;

  memset(&caps, 0, sizeof(caps));
  caps.profile_2d = true;
  caps.surface_formats = (1u << FGFX_FORMAT_RGBA8888) |
                         (1u << FGFX_FORMAT_RGB565);
  caps.texture_formats = caps.surface_formats | (1u << FGFX_FORMAT_A8);
  caps.blend_modes = (1u << FGFX_BLEND_REPLACE) |
                     (1u << FGFX_BLEND_SRC_OVER) |
                     (1u << FGFX_BLEND_ADD);
  caps.clip = true;
  caps.clear = true;
  caps.fill_rect = true;
  caps.fill_rect_transform = true;
  caps.stroke_rect = true;
  caps.stroke_rect_transform = true;
  caps.line_stroke_style = true;
  caps.line_dash_stroke = true;
  caps.rect_stroke_style = true;
  caps.rect_dash_stroke = true;
  caps.rounded_rect = true;
  caps.corner_radii = true;
  caps.rounded_rect_radii_stroke = true;
  caps.rounded_rect_radii_dash_stroke = true;
  caps.ellipse = true;
  caps.ellipse_stroke_style = true;
  caps.ellipse_dash_stroke = true;
  caps.line = true;
  caps.line_transform = true;
  caps.blit = true;
  caps.blit_scale = true;
  caps.blit_affine = true;
  caps.blit_transform = true;
  caps.filter_nearest = true;
  caps.filter_bilinear = true;
  caps.mask = true;
  caps.mask_transform = true;
  caps.gradient = true;
  caps.gradient_transform = true;
  caps.opacity = true;
  caps.texture_opacity = true;
  caps.command_list = true;
  return caps;
}

static const fgfx_nemap_ip_profile_t *test_nemap_profile(void)
{
  static const fgfx_nemap_ip_profile_t profile =
  {
    "fgfx-nemap-test",
    0,
    0,
    0,
    FGFX_NEMAP_FEATURE_COMMAND_RING |
      FGFX_NEMAP_FEATURE_CLIP2 |
      FGFX_NEMAP_FEATURE_TEX3 |
      FGFX_NEMAP_FEATURE_BUS_ERROR_MASK |
      FGFX_NEMAP_FEATURE_IMEM |
      FGFX_NEMAP_FEATURE_ROP_BLENDER,
    (1u << FGFX_FORMAT_RGBA8888) | (1u << FGFX_FORMAT_RGB565),
    (1u << FGFX_FORMAT_RGBA8888) |
      (1u << FGFX_FORMAT_RGB565) |
      (1u << FGFX_FORMAT_A8),
    (1u << FGFX_BLEND_REPLACE) |
      (1u << FGFX_BLEND_SRC_OVER) |
      (1u << FGFX_BLEND_ADD),
    16,
    32
  };

  return &profile;
}

static void init_plan(fgfx_frame_plan_t *plan,
                      fgfx_region_t *dirty,
                      fgfx_region_t *tiles,
                      fgfx_barrier_plan_t *barriers,
                      fgfx_render_pass_plan_t *passes,
                      fgfx_fallback_surface_plan_t *surfaces,
                      fgfx_composite_plan_t *composites)
{
  static fgfx_rect_t dirty_storage[16];
  static fgfx_rect_t tile_storage[32];
  static fgfx_barrier_op_t barrier_storage[16];
  static fgfx_render_pass_t pass_storage[16];
  static fgfx_fallback_surface_t surface_storage[8];
  static fgfx_composite_t composite_storage[8];

  fgfx_region_init(dirty, dirty_storage,
                   sizeof(dirty_storage) / sizeof(dirty_storage[0]));
  fgfx_region_init(tiles, tile_storage,
                   sizeof(tile_storage) / sizeof(tile_storage[0]));
  fgfx_barrier_plan_init(barriers, barrier_storage,
                         sizeof(barrier_storage) /
                         sizeof(barrier_storage[0]));
  fgfx_render_pass_plan_init(passes, pass_storage,
                             sizeof(pass_storage) / sizeof(pass_storage[0]));
  fgfx_fallback_surface_plan_init(surfaces, surface_storage,
                                  sizeof(surface_storage) /
                                  sizeof(surface_storage[0]));
  fgfx_composite_plan_init(composites, composite_storage,
                           sizeof(composite_storage) /
                           sizeof(composite_storage[0]));
  fgfx_frame_plan_init(plan, dirty, tiles, barriers);
  fgfx_frame_plan_set_pass_plan(plan, passes);
  fgfx_frame_plan_set_fallback_plans(plan, surfaces, composites);
}

static void build_plan(const fgfx_display_list_t *list,
                       const fgfx_surface_t *target,
                       fgfx_nemap_backend_t *backend,
                       fgfx_frame_plan_t *plan)
{
  static fgfx_region_t dirty;
  static fgfx_region_t tiles;
  static fgfx_barrier_plan_t barriers;
  static fgfx_render_pass_plan_t passes;
  static fgfx_fallback_surface_plan_t surfaces;
  static fgfx_composite_plan_t composites;

  init_plan(plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites);
  assert(fgfx_frame_plan_build(plan, list, target,
                               fgfx_nemap_backend_as_backend(backend),
                               NULL) == FGFX_OK);
}

static bool has_cmd(const fgfx_nemap_cmd_buffer_t *buffer,
                    fgfx_nemap_cmd_kind_t kind)
{
  size_t i;

  for (i = 0; i < buffer->count; i++)
    {
      if (buffer->commands[i].kind == kind)
        {
          return true;
        }
    }

  return false;
}

static const fgfx_nemap_cmd_t *find_cmd(const fgfx_nemap_cmd_buffer_t *buffer,
                                       fgfx_nemap_cmd_kind_t kind,
                                       uint32_t op_index)
{
  size_t i;

  for (i = 0; i < buffer->count; i++)
    {
      if (buffer->commands[i].kind == kind &&
          buffer->commands[i].op_index == op_index)
        {
          return &buffer->commands[i];
        }
    }

  return NULL;
}

static void test_caps_and_native_encoding(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_surface_t src = surface(8, 8, FGFX_FORMAT_RGBA8888);
  uint8_t src_pixels[8 * 8 * 4];
  fgfx_nemap_cmd_t storage[32];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  const fgfx_nemap_cmd_t *cmd;

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  memset(src_pixels, 0, sizeof(src_pixels));
  src.pixels = src_pixels;
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 9) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(1, 2, 3, 255)) == FGFX_OK);
  assert(fgfx_dl_stroke_rect(&list, (fgfx_rect_t){1, 2, 10, 12},
                             2, rgba(4, 5, 6, 255),
                             FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_rounded_rect(&list, (fgfx_rect_t){3, 4, 12, 10},
                                   3, rgba(6, 7, 8, 255),
                                   FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_rounded_rect_radii(
           &list, (fgfx_rect_t){5, 6, 16, 10},
           (fgfx_corner_radii_t){3, 1, 2, 0},
           rgba(7, 8, 9, 255), FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect(&list, (fgfx_rect_t){4, 5, 14, 12},
                                     4, 2, rgba(8, 9, 10, 255),
                                     FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_fill_ellipse(&list, (fgfx_rect_t){8, 9, 10, 8},
                              rgba(9, 10, 11, 255),
                              FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse(&list, (fgfx_rect_t){10, 11, 12, 10},
                                2, rgba(10, 11, 12, 255),
                                FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_line(&list, 0, 0, 15, 7, rgba(7, 8, 9, 255),
                      FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &src, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){16, 16, 20, 20},
                      FGFX_FILTER_BILINEAR, FGFX_BLEND_SRC_OVER,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 9);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(commands.commands[0].kind == FGFX_NEMAP_CMD_SET_TARGET);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SET_CLIP));
  assert(find_cmd(&commands, FGFX_NEMAP_CMD_FILL, 0) != NULL);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT, 1);
  assert(cmd != NULL && cmd->thickness == 2);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_FILL_ROUNDED_RECT, 2);
  assert(cmd != NULL && cmd->radius == 3);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_FILL_ROUNDED_RECT_RADII, 3);
  assert(cmd != NULL && cmd->radii.top_left == 3 &&
         cmd->radii.top_right == 1 && cmd->radii.bottom_right == 2 &&
         cmd->radii.bottom_left == 0);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT, 4);
  assert(cmd != NULL && cmd->radius == 4 && cmd->thickness == 2);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_FILL_ELLIPSE, 5);
  assert(cmd != NULL && cmd->rect.w == 10);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_ELLIPSE, 6);
  assert(cmd != NULL && cmd->thickness == 2);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_LINE, 7);
  assert(cmd != NULL && cmd->x1 == 15 && cmd->blend == FGFX_BLEND_ADD);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_BLIT, 8);
  assert(cmd != NULL && cmd->src == &src &&
         cmd->filter == FGFX_FILTER_BILINEAR);

  fgfx_display_list_deinit(&list);
}

static void test_transformed_fill_rect_and_line_subsets(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_nemap_cmd_t storage[16];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_transform2d_t transform = translation_transform(10, 20);
  fgfx_transform2d_t line_transform =
  {
    65536, 32768, 10 << 16,
    -32768, 65536, 20 << 16
  };
  fgfx_stroke_style_t style =
  {
    1, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_MITER, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t round_style =
  {
    2, FGFX_STROKE_CAP_ROUND, FGFX_STROKE_JOIN_MITER, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t dash_style =
  {
    2, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_MITER, 4,
    {2, 2}, 2, 0
  };
  const fgfx_nemap_cmd_t *cmd;

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){2, 3, 4, 5},
                           rgba(1, 2, 3, 200),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_FILL_QUAD, 1);
  assert(cmd != NULL);
  assert(cmd->dst_rect.x == 2 && cmd->dst_rect.y == 3);
  assert(cmd->transform.m02 == transform.m02);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, line_transform) == FGFX_OK);
  assert(fgfx_dl_line(&list, 2, 5, 9, 6, rgba(7, 8, 9, 255),
                      FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_LINE, 1);
  assert(cmd != NULL);
  assert(cmd->x0 == 15 && cmd->y0 == 24);
  assert(cmd->x1 == 22 && cmd->y1 == 22);
  assert(cmd->blend == FGFX_BLEND_ADD);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, line_transform) == FGFX_OK);
  assert(fgfx_dl_line_styled(&list, 2, 5, 9, 6, &style,
                             rgba(7, 8, 9, 255),
                             FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_LINE_STYLED, 1);
  assert(cmd != NULL);
  assert(cmd->x0 == 15 && cmd->y0 == 24);
  assert(cmd->x1 == 22 && cmd->y1 == 22);
  assert(cmd->style.thickness == 1);
  assert(cmd->style.cap == FGFX_STROKE_CAP_BUTT);
  assert(cmd->blend == FGFX_BLEND_ADD);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, line_transform) == FGFX_OK);
  assert(fgfx_dl_line_styled(&list, 2, 5, 9, 6, &round_style,
                             rgba(7, 8, 9, 255),
                             FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_LINE_STYLED, 1);
  assert(cmd != NULL);
  assert(cmd->x0 == 15 && cmd->y0 == 24);
  assert(cmd->x1 == 22 && cmd->y1 == 22);
  assert(cmd->style.thickness == 2);
  assert(cmd->style.cap == FGFX_STROKE_CAP_ROUND);
  assert(cmd->blend == FGFX_BLEND_ADD);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, line_transform) == FGFX_OK);
  assert(fgfx_dl_line_styled(&list, 2, 5, 9, 6, &dash_style,
                             rgba(7, 8, 9, 255),
                             FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_LINE_STYLED, 1);
  assert(cmd != NULL);
  assert(cmd->x0 == 15 && cmd->y0 == 24);
  assert(cmd->x1 == 22 && cmd->y1 == 22);
  assert(cmd->style.thickness == 2);
  assert(cmd->style.cap == FGFX_STROKE_CAP_BUTT);
  assert(cmd->style.dash_count == 2);
  assert(cmd->blend == FGFX_BLEND_ADD);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_stroke_rect(&list, (fgfx_rect_t){2, 3, 10, 12}, 2,
                             rgba(1, 2, 3, 200),
                             FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT_TRANSFORMED, 1);
  assert(cmd != NULL);
  assert(cmd->rect.x == 2 && cmd->rect.y == 3);
  assert(cmd->thickness == 2);
  assert(cmd->transform.m02 == transform.m02);
  assert(cmd->transform.m12 == transform.m12);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect(&list, (fgfx_rect_t){2, 3, 10, 12},
                                     3, 2, rgba(1, 2, 3, 200),
                                     FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.soft_ops == 1);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT));

  fgfx_display_list_deinit(&list);
}

static void test_line_styled_solid_subset(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_nemap_cmd_t storage[16];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_stroke_style_t square_style =
  {
    4, FGFX_STROKE_CAP_SQUARE, FGFX_STROKE_JOIN_MITER, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t round_style =
  {
    4, FGFX_STROKE_CAP_ROUND, FGFX_STROKE_JOIN_MITER, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t dash_style =
  {
    4, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_MITER, 4,
    {2, 2}, 2, 0
  };
  fgfx_stroke_style_t dash_square_style =
  {
    4, FGFX_STROKE_CAP_SQUARE, FGFX_STROKE_JOIN_MITER, 4,
    {2, 2}, 2, 0
  };
  fgfx_stroke_style_t dash_round_style =
  {
    4, FGFX_STROKE_CAP_ROUND, FGFX_STROKE_JOIN_MITER, 4,
    {2, 2}, 2, 0
  };
  const fgfx_nemap_cmd_t *cmd;

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                             sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_line_styled(&list, 2, 3, 10, 3, &square_style,
                             rgba(20, 30, 40, 200),
                             FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_LINE_STYLED, 0);
  assert(cmd != NULL);
  assert(cmd->style.thickness == 4);
  assert(cmd->style.cap == FGFX_STROKE_CAP_SQUARE);
  assert(cmd->color.a == 200);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_line_styled(&list, 2, 3, 10, 3, &round_style,
                             rgba(20, 30, 40, 200),
                             FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_LINE_STYLED, 0);
  assert(cmd != NULL);
  assert(cmd->style.thickness == 4);
  assert(cmd->style.cap == FGFX_STROKE_CAP_ROUND);
  assert(cmd->color.a == 200);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_line_styled(&list, 2, 3, 10, 3, &dash_style,
                             rgba(20, 30, 40, 200),
                             FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_LINE_STYLED, 0);
  assert(cmd != NULL);
  assert(cmd->style.dash_count == 2);
  assert(cmd->style.cap == FGFX_STROKE_CAP_BUTT);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_line_styled(&list, 2, 3, 10, 3, &dash_square_style,
                             rgba(20, 30, 40, 200),
                             FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.soft_ops == 1);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_LINE_STYLED));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_line_styled(&list, 2, 3, 10, 3, &dash_round_style,
                             rgba(20, 30, 40, 200),
                             FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.soft_ops == 1);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_LINE_STYLED));

  fgfx_display_list_deinit(&list);
}

static void test_stroke_rect_styled_solid_subset(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_nemap_cmd_t storage[16];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_transform2d_t transform = translation_transform(10, 20);
  fgfx_stroke_style_t square_bevel =
  {
    4, FGFX_STROKE_CAP_SQUARE, FGFX_STROKE_JOIN_BEVEL, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t butt_bevel =
  {
    2, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_BEVEL, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t round_bevel =
  {
    4, FGFX_STROKE_CAP_ROUND, FGFX_STROKE_JOIN_BEVEL, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t butt_miter =
  {
    4, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_MITER, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t dash_bevel =
  {
    4, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_BEVEL, 4,
    {2, 2}, 2, 0
  };
  fgfx_stroke_style_t dash_square_bevel =
  {
    4, FGFX_STROKE_CAP_SQUARE, FGFX_STROKE_JOIN_BEVEL, 4,
    {2, 2}, 2, 0
  };
  fgfx_stroke_style_t dash_round_bevel =
  {
    4, FGFX_STROKE_CAP_ROUND, FGFX_STROKE_JOIN_BEVEL, 4,
    {2, 2}, 2, 0
  };
  const fgfx_nemap_cmd_t *cmd;

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                             sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){2, 3, 10, 12},
                                    &square_bevel,
                                    rgba(20, 30, 40, 200),
                                    FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT_STYLED, 0);
  assert(cmd != NULL);
  assert(cmd->rect.x == 2 && cmd->rect.y == 3);
  assert(cmd->style.thickness == 4);
  assert(cmd->style.cap == FGFX_STROKE_CAP_SQUARE);
  assert(cmd->style.join == FGFX_STROKE_JOIN_BEVEL);
  assert(cmd->color.a == 200);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){2, 3, 10, 12},
                                    &butt_bevel,
                                    rgba(20, 30, 40, 200),
                                    FGFX_BLEND_ADD) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT_STYLED, 1);
  assert(cmd != NULL);
  assert(cmd->transform.m02 == transform.m02);
  assert(cmd->transform.m12 == transform.m12);
  assert(cmd->blend == FGFX_BLEND_ADD);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){2, 3, 10, 12},
                                    &round_bevel,
                                    rgba(20, 30, 40, 200),
                                    FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.soft_ops == 1);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT_STYLED));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){2, 3, 10, 12},
                                    &butt_miter,
                                    rgba(20, 30, 40, 200),
                                    FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.soft_ops == 1);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT_STYLED));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){2, 3, 10, 12},
                                    &dash_bevel,
                                    rgba(20, 30, 40, 200),
                                    FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT_STYLED, 0);
  assert(cmd != NULL);
  assert(cmd->style.dash_count == 2);
  assert(cmd->style.cap == FGFX_STROKE_CAP_BUTT);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){2, 3, 10, 12},
                                    &dash_bevel,
                                    rgba(20, 30, 40, 200),
                                    FGFX_BLEND_ADD) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT_STYLED, 1);
  assert(cmd != NULL);
  assert(cmd->style.dash_count == 2);
  assert(cmd->transform.m02 == transform.m02);
  assert(cmd->transform.m12 == transform.m12);
  assert(cmd->blend == FGFX_BLEND_ADD);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){2, 3, 10, 12},
                                    &dash_square_bevel,
                                    rgba(20, 30, 40, 200),
                                    FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.soft_ops == 1);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT_STYLED));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){2, 3, 10, 12},
                                    &dash_round_bevel,
                                    rgba(20, 30, 40, 200),
                                    FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.soft_ops == 1);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_STROKE_RECT_STYLED));

  fgfx_display_list_deinit(&list);
}

static void test_transformed_blit_uses_affine_path(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_surface_t src = surface(16, 16, FGFX_FORMAT_RGBA8888);
  uint8_t src_pixels[16 * 16 * 4];
  fgfx_nemap_cmd_t storage[16];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_transform2d_t transform = translation_transform(10, 20);
  fgfx_transform2d_t singular = {0, 0, 0, 0, 0, 0};
  const fgfx_nemap_cmd_t *cmd;

  memset(src_pixels, 0, sizeof(src_pixels));
  src.pixels = src_pixels;
  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &src, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){2, 3, 4, 4},
                      FGFX_FILTER_NEAREST, FGFX_BLEND_SRC_OVER,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_BLIT_AFFINE, 1);
  assert(cmd != NULL);
  assert(cmd->dst_rect.x == 12 && cmd->dst_rect.y == 23);
  assert(cmd->dst_rect.w == 4 && cmd->dst_rect.h == 4);
  assert(cmd->src_rect.x == 0 && cmd->src_rect.y == 0);
  assert(cmd->transform.m00 == (2 << 16));
  assert(cmd->transform.m11 == (2 << 16));
  assert(cmd->transform.m02 == -(24 << 16));
  assert(cmd->transform.m12 == -(46 << 16));
  assert(cmd->opacity == 255u);
  assert(cmd->alpha_mode == FGFX_ALPHA_STRAIGHT);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_BLIT));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, singular) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &src, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){2, 3, 4, 4},
                      FGFX_FILTER_NEAREST, FGFX_BLEND_SRC_OVER,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_BLIT_AFFINE));

  fgfx_display_list_deinit(&list);
}

static void test_transformed_mask_blend_subset(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_surface_t mask = surface(8, 8, FGFX_FORMAT_A8);
  fgfx_surface_t rgba_mask = surface(8, 8, FGFX_FORMAT_RGBA8888);
  uint8_t mask_pixels[8 * 8];
  uint8_t rgba_mask_pixels[8 * 8 * 4];
  fgfx_nemap_cmd_t storage[24];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_transform2d_t transform = translation_transform(10, 20);
  fgfx_transform2d_t singular = {0, 0, 0, 0, 0, 0};
  const fgfx_nemap_cmd_t *cmd;

  memset(mask_pixels, 0xff, sizeof(mask_pixels));
  memset(rgba_mask_pixels, 0xff, sizeof(rgba_mask_pixels));
  mask.pixels = mask_pixels;
  rgba_mask.pixels = rgba_mask_pixels;
  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());

  assert(fgfx_display_list_init(&list, 5) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_set_opacity(&list, 128) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list, &mask, (fgfx_rect_t){0, 0, 4, 4},
                            (fgfx_rect_t){2, 3, 4, 4},
                            rgba(20, 40, 60, 220),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_MASK_BLEND, 2);
  assert(cmd != NULL);
  assert(cmd->dst_rect.x == 12 && cmd->dst_rect.y == 23);
  assert(cmd->dst_rect.w == 4 && cmd->dst_rect.h == 4);
  assert(cmd->src_rect.x == 0 && cmd->src_rect.y == 0);
  assert(cmd->transform.m00 == (1 << 16));
  assert(cmd->transform.m11 == (1 << 16));
  assert(cmd->transform.m02 == -(12 << 16));
  assert(cmd->transform.m12 == -(23 << 16));
  assert(cmd->color.a == 110);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, singular) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list, &mask, (fgfx_rect_t){0, 0, 4, 4},
                            (fgfx_rect_t){2, 3, 4, 4},
                            rgba(20, 40, 60, 220),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_MASK_BLEND));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list, &rgba_mask, (fgfx_rect_t){0, 0, 4, 4},
                            (fgfx_rect_t){2, 3, 4, 4},
                            rgba(20, 40, 60, 220),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_MASK_BLEND));

  fgfx_display_list_deinit(&list);
}

static void test_transformed_gradient_subset(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_nemap_cmd_t storage[24];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_transform2d_t transform = translation_transform(10, 20);
  fgfx_transform2d_t singular = {0, 0, 0, 0, 0, 0};
  const fgfx_nemap_cmd_t *cmd;

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_set_opacity(&list, 128) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){2, 3, 6, 4},
                               rgba(10, 20, 30, 200),
                               rgba(40, 50, 60, 100),
                               false, FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_GRADIENT_QUAD, 2);
  assert(cmd != NULL);
  assert(cmd->dst_rect.x == 2 && cmd->dst_rect.y == 3);
  assert(cmd->transform.m02 == transform.m02);
  assert(cmd->c0.r == 10 && cmd->c0.g == 20 && cmd->c0.b == 30 &&
         cmd->c0.a == 100);
  assert(cmd->c1.r == 40 && cmd->c1.g == 50 && cmd->c1.b == 60 &&
         cmd->c1.a == 50);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_GRADIENT));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){2, 3, 6, 4},
                               rgba(10, 20, 30, 40),
                               rgba(20, 30, 40, 50),
                               false, FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(find_cmd(&commands, FGFX_NEMAP_CMD_GRADIENT, 0) != NULL);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_GRADIENT_QUAD));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, singular) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){2, 3, 6, 4},
                               rgba(10, 20, 30, 40),
                               rgba(20, 30, 40, 50),
                               false, FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_GRADIENT_QUAD));

  fgfx_display_list_deinit(&list);
}

static void test_path_and_3d_fallback(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_nemap_cmd_t storage[32];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_point_t points[3] = {{0, 0}, {8, 0}, {4, 8}};
  fgfx_vertex_t vertices[3];
  float mvp[16];
  size_t i;

  memset(vertices, 0, sizeof(vertices));
  memset(mvp, 0, sizeof(mvp));
  for (i = 0; i < 16; i += 5)
    {
      mvp[i] = 1.0f;
    }

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_path(&list, points, 3, rgba(0, 255, 0, 255),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_draw_vertices(&list, FGFX_PRIMITIVE_TRIANGLES,
                               vertices, 3, NULL, 0, NULL, mvp,
                               FGFX_CULL_NONE, FGFX_DEPTH_ALWAYS,
                               false, FGFX_BLEND_REPLACE) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 3);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.passes->passes[1].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(plan.passes->passes[2].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(plan.stats.soft_ops == 2);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_FILL));
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
}

static void test_per_corner_rounded_stroke_fallback(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_nemap_cmd_t storage[8];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_stroke_style_t style =
  {
    2, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_MITER, 4,
    {0}, 0, 0
  };

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect_radii(
           &list, (fgfx_rect_t){4, 5, 14, 12},
           (fgfx_corner_radii_t){3, 1, 2, 0}, &style,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(plan.stats.soft_ops == 1);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT));

  fgfx_display_list_deinit(&list);
}

static void test_per_corner_rounded_stroke_solid_subset(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_nemap_cmd_t storage[16];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_stroke_style_t style =
  {
    2, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_BEVEL, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t round_join =
  {
    2, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_ROUND, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t round_cap =
  {
    2, FGFX_STROKE_CAP_ROUND, FGFX_STROKE_JOIN_BEVEL, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t dashed =
  {
    2, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_BEVEL, 4,
    {3, 2}, 2, 0
  };
  fgfx_stroke_style_t dashed_square =
  {
    2, FGFX_STROKE_CAP_SQUARE, FGFX_STROKE_JOIN_BEVEL, 4,
    {3, 2}, 2, 0
  };
  const fgfx_nemap_cmd_t *cmd;

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect_radii(
           &list, (fgfx_rect_t){4, 5, 14, 12},
           (fgfx_corner_radii_t){3, 1, 2, 0}, &style,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT_RADII, 0);
  assert(cmd != NULL);
  assert(cmd->radii.top_left == 3 && cmd->radii.top_right == 1);
  assert(cmd->style.thickness == 2);
  assert(cmd->style.cap == FGFX_STROKE_CAP_BUTT);
  assert(cmd->style.join == FGFX_STROKE_JOIN_BEVEL);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect_radii(
           &list, (fgfx_rect_t){4, 5, 14, 12},
           (fgfx_corner_radii_t){3, 1, 2, 0}, &dashed,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT_RADII, 0);
  assert(cmd != NULL);
  assert(cmd->style.dash_count == 2);
  assert(cmd->style.dash[0] == 3 && cmd->style.dash[1] == 2);
  assert(cmd->style.cap == FGFX_STROKE_CAP_BUTT);
  assert(cmd->style.join == FGFX_STROKE_JOIN_BEVEL);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 5) == FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect_radii(
           &list, (fgfx_rect_t){4, 5, 14, 12},
           (fgfx_corner_radii_t){3, 1, 2, 0}, &round_join,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect_radii(
           &list, (fgfx_rect_t){4, 5, 14, 12},
           (fgfx_corner_radii_t){3, 1, 2, 0}, &round_cap,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect_radii(
           &list, (fgfx_rect_t){4, 5, 14, 12},
           (fgfx_corner_radii_t){3, 1, 2, 0}, &dashed_square,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, translation_transform(2, 3)) ==
         FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect_radii(
           &list, (fgfx_rect_t){4, 5, 14, 12},
           (fgfx_corner_radii_t){3, 1, 2, 0}, &dashed,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.soft_ops == 4);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT_RADII));

  fgfx_display_list_deinit(&list);
}

static void test_stroke_ellipse_styled_solid_subset(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_nemap_cmd_t storage[16];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_stroke_style_t style =
  {
    3, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_BEVEL, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t round_join =
  {
    3, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_ROUND, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t square_cap =
  {
    3, FGFX_STROKE_CAP_SQUARE, FGFX_STROKE_JOIN_BEVEL, 4,
    {0}, 0, 0
  };
  fgfx_stroke_style_t dashed =
  {
    3, FGFX_STROKE_CAP_BUTT, FGFX_STROKE_JOIN_BEVEL, 4,
    {3, 2}, 2, 0
  };
  fgfx_stroke_style_t dashed_square =
  {
    3, FGFX_STROKE_CAP_SQUARE, FGFX_STROKE_JOIN_BEVEL, 4,
    {3, 2}, 2, 0
  };
  const fgfx_nemap_cmd_t *cmd;

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse_styled(
           &list, (fgfx_rect_t){4, 5, 18, 12}, &style,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_ELLIPSE_STYLED, 0);
  assert(cmd != NULL);
  assert(cmd->style.thickness == 3);
  assert(cmd->style.cap == FGFX_STROKE_CAP_BUTT);
  assert(cmd->style.join == FGFX_STROKE_JOIN_BEVEL);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse_styled(
           &list, (fgfx_rect_t){4, 5, 18, 12}, &dashed,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_STROKE_ELLIPSE_STYLED, 0);
  assert(cmd != NULL);
  assert(cmd->style.dash_count == 2);
  assert(cmd->style.cap == FGFX_STROKE_CAP_BUTT);
  assert(cmd->style.join == FGFX_STROKE_JOIN_BEVEL);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
  fgfx_nemap_cmd_buffer_clear(&commands);

  assert(fgfx_display_list_init(&list, 6) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse_styled(
           &list, (fgfx_rect_t){4, 5, 18, 12}, &round_join,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse_styled(
           &list, (fgfx_rect_t){4, 5, 18, 12}, &square_cap,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse_styled(
           &list, (fgfx_rect_t){4, 5, 18, 12}, &dashed_square,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, translation_transform(2, 3)) ==
         FGFX_OK);
  assert(fgfx_dl_stroke_ellipse_styled(
           &list, (fgfx_rect_t){4, 5, 18, 12}, &style,
           rgba(8, 9, 10, 255), FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.soft_ops == 4);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_STROKE_ELLIPSE_STYLED));

  fgfx_display_list_deinit(&list);
}

static void test_opacity_state_for_color_paths(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_surface_t mask = surface(8, 8, FGFX_FORMAT_A8);
  uint8_t mask_pixels[8 * 8];
  fgfx_nemap_cmd_t storage[32];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  const fgfx_nemap_cmd_t *cmd;

  memset(mask_pixels, 0xff, sizeof(mask_pixels));
  mask.pixels = mask_pixels;
  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 9) == FGFX_OK);
  assert(fgfx_dl_set_opacity(&list, 128) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(10, 20, 30, 200),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                               rgba(10, 20, 30, 200),
                               rgba(40, 50, 60, 100),
                               true, FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list, &mask, (fgfx_rect_t){0, 0, 4, 4},
                            (fgfx_rect_t){8, 0, 4, 4},
                            rgba(20, 40, 60, 220),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 3);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);

  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_FILL, 1);
  assert(cmd != NULL);
  assert(cmd->color.r == 10 && cmd->color.g == 20 && cmd->color.b == 30);
  assert(cmd->color.a == 100);

  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_GRADIENT, 2);
  assert(cmd != NULL);
  assert(cmd->c0.r == 5 && cmd->c0.g == 10 && cmd->c0.b == 15 &&
         cmd->c0.a == 100);
  assert(cmd->c1.r == 20 && cmd->c1.g == 25 && cmd->c1.b == 30 &&
         cmd->c1.a == 50);

  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_MASK_BLEND, 3);
  assert(cmd != NULL);
  assert(cmd->color.r == 20 && cmd->color.g == 40 && cmd->color.b == 60);
  assert(cmd->color.a == 110);

  fgfx_display_list_deinit(&list);
}

static void test_opacity_push_pop_and_texture_opacity(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_surface_t src = surface(8, 8, FGFX_FORMAT_RGBA8888);
  uint8_t src_pixels[8 * 8 * 4];
  fgfx_nemap_cmd_t storage[32];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  const fgfx_nemap_cmd_t *cmd;

  memset(src_pixels, 0, sizeof(src_pixels));
  src.pixels = src_pixels;
  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
  assert(fgfx_dl_set_opacity(&list, 128) == FGFX_OK);
  assert(fgfx_dl_push_state(&list) == FGFX_OK);
  assert(fgfx_dl_set_opacity(&list, 64) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(1, 2, 3, 200),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                           rgba(1, 2, 3, 200),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &src, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){8, 0, 4, 4},
                      FGFX_FILTER_NEAREST, FGFX_BLEND_SRC_OVER,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 3);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);

  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_FILL, 3);
  assert(cmd != NULL && cmd->color.a == 50);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_FILL, 5);
  assert(cmd != NULL && cmd->color.a == 100);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_BLIT, 6);
  assert(cmd != NULL && cmd->opacity == 128);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
}

static void test_texture_opacity_affine_and_premultiplied_native(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_surface_t src = surface(8, 8, FGFX_FORMAT_RGBA8888);
  uint8_t src_pixels[8 * 8 * 4];
  fgfx_transform2d_t transform =
    {65536, 0, 0, 0, 65536, 0};
  fgfx_nemap_cmd_t storage[32];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  const fgfx_nemap_cmd_t *cmd;

  memset(src_pixels, 0, sizeof(src_pixels));
  src.pixels = src_pixels;
  fgfx_nemap_cmd_buffer_init(&commands, storage,
                             sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
  assert(fgfx_dl_set_opacity(&list, 96) == FGFX_OK);
  assert(fgfx_dl_blit_affine(&list, &src, (fgfx_rect_t){0, 0, 4, 4},
                             (fgfx_rect_t){0, 0, 8, 8}, transform,
                             FGFX_FILTER_BILINEAR, FGFX_BLEND_ADD,
                             FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &src, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){8, 0, 4, 4},
                      FGFX_FILTER_NEAREST, FGFX_BLEND_SRC_OVER,
                      FGFX_ALPHA_PREMULTIPLIED) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.stats.native_ops == 2);
  assert(plan.stats.soft_ops == 0);
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);

  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_BLIT_AFFINE, 1);
  assert(cmd != NULL && cmd->opacity == 96 &&
         cmd->alpha_mode == FGFX_ALPHA_STRAIGHT);
  cmd = find_cmd(&commands, FGFX_NEMAP_CMD_BLIT, 2);
  assert(cmd != NULL && cmd->opacity == 96 &&
         cmd->alpha_mode == FGFX_ALPHA_PREMULTIPLIED);
  assert(!has_cmd(&commands, FGFX_NEMAP_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
}

static void test_fallback_surface_composite_and_overflow(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(32, 32, FGFX_FORMAT_RGBA8888);
  fgfx_nemap_cmd_t storage[8];
  fgfx_nemap_cmd_t tiny_storage[1];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_op_t barrier_storage[1];
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_render_pass_t pass_storage[1];
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_fallback_surface_t surface_storage[1];
  fgfx_composite_plan_t composites;
  fgfx_composite_t composite_storage[1];

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(1, 1, 1, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_region_init(&dirty, NULL, 0);
  fgfx_region_init(&tiles, NULL, 0);
  fgfx_barrier_plan_init(&barriers, barrier_storage, 1);
  fgfx_render_pass_plan_init(&passes, pass_storage, 1);
  fgfx_fallback_surface_plan_init(&surfaces, surface_storage, 1);
  fgfx_composite_plan_init(&composites, composite_storage, 1);
  fgfx_frame_plan_init(&plan, &dirty, &tiles, &barriers);
  fgfx_frame_plan_set_pass_plan(&plan, &passes);
  fgfx_frame_plan_set_fallback_plans(&plan, &surfaces, &composites);
  assert(fgfx_barrier_plan_add(&barriers, FGFX_BARRIER_WAIT_GPU) == FGFX_OK);
  pass_storage[0] = (fgfx_render_pass_t)
  {
    FGFX_RENDER_PASS_UNSUPPORTED,
    FGFX_PLAN_OUTCOME_UNSUPPORTED,
    0, 1, {0, 0, 32, 32}, {0}, 0, 1, FGFX_FALLBACK_NONE
  };
  passes.count = 1;
  surface_storage[0] = (fgfx_fallback_surface_t)
  {
    42, {2, 2, 8, 8}, FGFX_FORMAT_RGBA8888, 32, 256, 0, 0,
    FGFX_FALLBACK_CACHE_STATIC_COMMAND, 0, true, 0
  };
  surfaces.count = 1;
  composite_storage[0] = (fgfx_composite_t)
  {
    42, {2, 2, 8, 8}, FGFX_BLEND_SRC_OVER, 0, FGFX_PLAN_BACKEND_NATIVE
  };
  composites.count = 1;

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_BARRIER));
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_UNSUPPORTED));
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_FALLBACK_SURFACE));
  assert(has_cmd(&commands, FGFX_NEMAP_CMD_COMPOSITE));

  fgfx_nemap_cmd_buffer_init(&commands, tiny_storage,
                            sizeof(tiny_storage) / sizeof(tiny_storage[0]));
  fgfx_nemap_backend_init(&backend, &commands, nemap_caps());
  assert(fgfx_nemap_encode_plan(&backend, &list, &target, &plan) ==
         FGFX_ERR_OVERFLOW);
  assert(commands.overflow);
  assert(commands.commands[0].kind == FGFX_NEMAP_CMD_OVERFLOW);

  fgfx_display_list_deinit(&list);
}

static void test_profiles_and_null_platform(void)
{
  const fgfx_nemap_ip_profile_t *profile = test_nemap_profile();
  const fgfx_nemap_platform_ops_t *platform = fgfx_nemap_platform_null();
  fgfx_nemap_cmd_t storage[4];
  fgfx_nemap_cmd_buffer_t commands;
  fgfx_nemap_backend_t backend;
  fgfx_caps_t caps;
  uint32_t value = 0xffffffffu;
  uintptr_t bus = 0;

  assert(profile != NULL);
  assert(strcmp(profile->name, "fgfx-nemap-test") == 0);
  assert((profile->feature_flags & FGFX_NEMAP_FEATURE_BUS_ERROR_MASK) != 0u);
  assert(profile->command_alignment == 16u);
  assert(profile->cache_line_size == 32u);

  caps = fgfx_nemap_caps_from_profile(profile);
  assert(caps.profile_2d);
  assert(caps.command_list);
  assert(caps.fill_rect);
  assert(caps.fill_rect_transform);
  assert(!caps.transform_2d);
  assert(caps.stroke_rect);
  assert(caps.stroke_rect_transform);
  assert(caps.rounded_rect);
  assert(caps.corner_radii);
  assert(caps.rounded_rect_radii_stroke);
  assert(caps.rounded_rect_radii_dash_stroke);
  assert(caps.line_stroke_style);
  assert(caps.line_dash_stroke);
  assert(caps.rect_stroke_style);
  assert(caps.rect_dash_stroke);
  assert(!caps.stroke_style);
  assert(!caps.dash_stroke);
  assert(caps.ellipse);
  assert(caps.ellipse_stroke_style);
  assert(caps.ellipse_dash_stroke);
  assert(caps.line);
  assert(caps.line_transform);
  assert(caps.blit);
  assert(caps.blit_scale);
  assert(caps.blit_affine);
  assert(caps.blit_transform);
  assert(caps.mask);
  assert(caps.mask_transform);
  assert(caps.gradient);
  assert(caps.gradient_transform);
  assert(caps.opacity);
  assert(caps.texture_opacity);
  assert((caps.surface_formats & (1u << FGFX_FORMAT_RGB565)) != 0u);
  assert((caps.texture_formats & (1u << FGFX_FORMAT_A8)) != 0u);

  fgfx_nemap_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nemap_backend_init_profile(&backend, &commands, profile, platform);
  assert(backend.profile == profile);
  assert(backend.platform == platform);
  assert(strcmp(fgfx_nemap_backend_as_backend(&backend)->name,
                "fgfx-nemap-test") == 0);

  assert(platform != NULL);
  assert(platform->reg_read(platform->userdata, 0x1ecu, &value) == FGFX_OK);
  assert(value == 0u);
  assert(platform->reg_write(platform->userdata, 0x0f0u, 0x12345678u) ==
         FGFX_OK);
  assert(platform->addr_to_bus(platform->userdata, &backend, &bus) ==
         FGFX_OK);
  assert(bus == (uintptr_t)&backend);
}

#if defined(FGFX_WITH_NEMAP_STM32) && FGFX_WITH_NEMAP_STM32
static void test_stm32_profiles(void)
{
  const fgfx_nemap_ip_profile_t *h7rs = fgfx_nemap_profile_stm32h7rs();
  const fgfx_nemap_ip_profile_t *u5 = fgfx_nemap_profile_stm32u5();
  const fgfx_nemap_ip_profile_t *n6 = fgfx_nemap_profile_stm32n6();

  assert(h7rs != NULL);
  assert(u5 != NULL);
  assert(n6 != NULL);
  assert(strcmp(h7rs->name, "fgfx-nemap-stm32h7rs") == 0);
  assert(strcmp(u5->name, "fgfx-nemap-stm32u5") == 0);
  assert(strcmp(n6->name, "fgfx-nemap-stm32n6") == 0);
  assert((h7rs->feature_flags & FGFX_NEMAP_FEATURE_GP_FLAGS) != 0u);
  assert((u5->feature_flags & FGFX_NEMAP_FEATURE_GP_FLAGS) == 0u);
  assert((n6->feature_flags & FGFX_NEMAP_FEATURE_GP_FLAGS) != 0u);
}
#endif

#if defined(FGFX_WITH_NEMAP_STM32) && FGFX_WITH_NEMAP_STM32
static fgfx_status_t stm32_test_wait(void *userdata, uint32_t timeout_ms)
{
  uint32_t *seen = (uint32_t *)userdata;

  assert(seen != NULL);
  *seen = timeout_ms;
  return FGFX_OK;
}
#endif

typedef struct
{
  uint32_t regs[1024];
  uint32_t clock_enable_count;
  uint32_t reset_count;
  uint32_t last_write_offset;
  uint32_t last_write_value;
  uint32_t write_count;
} nemap_control_capture_t;

static fgfx_status_t control_reg_read(void *userdata, uint32_t offset,
                                      uint32_t *value)
{
  nemap_control_capture_t *capture =
    (nemap_control_capture_t *)userdata;

  assert(capture != NULL);
  assert(value != NULL);
  assert((offset & 3u) == 0u);
  assert(offset / 4u < sizeof(capture->regs) / sizeof(capture->regs[0]));
  *value = capture->regs[offset / 4u];
  return FGFX_OK;
}

static fgfx_status_t control_reg_write(void *userdata, uint32_t offset,
                                       uint32_t value)
{
  nemap_control_capture_t *capture =
    (nemap_control_capture_t *)userdata;

  assert(capture != NULL);
  assert((offset & 3u) == 0u);
  assert(offset / 4u < sizeof(capture->regs) / sizeof(capture->regs[0]));
  capture->regs[offset / 4u] = value;
  capture->last_write_offset = offset;
  capture->last_write_value = value;
  capture->write_count++;
  return FGFX_OK;
}

static fgfx_status_t control_clock_enable(void *userdata)
{
  nemap_control_capture_t *capture =
    (nemap_control_capture_t *)userdata;

  assert(capture != NULL);
  capture->clock_enable_count++;
  return FGFX_OK;
}

static fgfx_status_t control_reset(void *userdata)
{
  nemap_control_capture_t *capture =
    (nemap_control_capture_t *)userdata;

  assert(capture != NULL);
  capture->reset_count++;
  return FGFX_OK;
}

static void test_platform_control_helpers(void)
{
  nemap_control_capture_t capture;
  fgfx_nemap_platform_ops_t ops;
  uint32_t status = 0u;

  memset(&capture, 0, sizeof(capture));
  memset(&ops, 0, sizeof(ops));
  ops.userdata = &capture;
  ops.reg_read = control_reg_read;
  ops.reg_write = control_reg_write;
  ops.clock_enable = control_clock_enable;
  ops.reset = control_reset;

  capture.regs[FGFX_NEMAP_REG_CMDSTATUS / 4u] = 0xffffffffu;
  capture.regs[FGFX_NEMAP_REG_STATUS / 4u] = 0xffffffffu;
  capture.regs[FGFX_NEMAP_REG_INTERRUPT / 4u] = 0xffffffffu;
  assert(fgfx_nemap_platform_prepare(&ops) == FGFX_OK);
  assert(capture.clock_enable_count == 1u);
  assert(capture.reset_count == 1u);
  assert(capture.regs[FGFX_NEMAP_REG_CMDSTATUS / 4u] == 0u);
  assert(capture.regs[FGFX_NEMAP_REG_STATUS / 4u] == 0u);
  assert(capture.regs[FGFX_NEMAP_REG_INTERRUPT / 4u] == 0u);

  assert(fgfx_nemap_platform_configure_bus_error_mask(
           &ops, FGFX_NEMAP_BUSERROR_MASK_ALL) == FGFX_OK);
  assert(capture.regs[FGFX_NEMAP_REG_BUSERROR_MASK / 4u] ==
         FGFX_NEMAP_BUSERROR_MASK_ALL);
  assert(fgfx_nemap_platform_configure_bus_error_mask(&ops, 0x80u) ==
         FGFX_ERR_INVALID);

  capture.regs[FGFX_NEMAP_REG_SYS_INTERRUPT / 4u] = 0x24u;
  assert(fgfx_nemap_platform_read_system_interrupt(&ops, &status) ==
         FGFX_OK);
  assert(status == 0x24u);
  assert(fgfx_nemap_platform_ack_system_interrupt(&ops, &status) ==
         FGFX_OK);
  assert(status == 0x24u);
  assert(capture.last_write_offset == FGFX_NEMAP_REG_SYS_INTERRUPT);
  assert(capture.last_write_value == 0x24u);

  capture.clock_enable_count = 0u;
  capture.reset_count = 0u;
  capture.regs[FGFX_NEMAP_REG_CMDSTATUS / 4u] = 0xffffffffu;
  capture.regs[FGFX_NEMAP_REG_STATUS / 4u] = 0xffffffffu;
  capture.regs[FGFX_NEMAP_REG_INTERRUPT / 4u] = 0xffffffffu;
  capture.regs[FGFX_NEMAP_REG_BUSERROR_MASK / 4u] = 0u;
  assert(fgfx_nemap_platform_submit_preflight(
           &ops, test_nemap_profile()) == FGFX_OK);
  assert(capture.clock_enable_count == 0u);
  assert(capture.reset_count == 0u);
  assert(capture.regs[FGFX_NEMAP_REG_CMDSTATUS / 4u] == 0u);
  assert(capture.regs[FGFX_NEMAP_REG_STATUS / 4u] == 0u);
  assert(capture.regs[FGFX_NEMAP_REG_INTERRUPT / 4u] == 0u);
  assert(capture.regs[FGFX_NEMAP_REG_BUSERROR_MASK / 4u] ==
         FGFX_NEMAP_BUSERROR_MASK_ALL);
}

#if defined(FGFX_WITH_NEMAP_STM32) && FGFX_WITH_NEMAP_STM32
static void test_stm32_platform_glue(void)
{
  static uint32_t regs[1024];
  static uint8_t pixels[64];
  static uint32_t cmd_words[32];
  fgfx_nemap_memory_range_t ranges[1];
  fgfx_nemap_stm32_platform_config_t config;
  fgfx_nemap_stm32_platform_t stm32;
  fgfx_nemap_ip_profile_t observed;
  const fgfx_nemap_platform_ops_t *ops;
  fgfx_nemap_reg_write_t entries[2];
  fgfx_nemap_command_stream_t stream;
  uintptr_t bus = 0u;
  uint32_t value = 0u;
  uint32_t wait_seen = 0u;

  memset(regs, 0, sizeof(regs));
  memset(cmd_words, 0, sizeof(cmd_words));
  ranges[0].cpu_base = pixels;
  ranges[0].bus_base = 0x24000000u;
  ranges[0].bytes = sizeof(pixels);

  memset(&config, 0, sizeof(config));
  config.userdata = &wait_seen;
  config.regs = regs;
  config.memory_ranges = ranges;
  config.memory_range_count = 1u;
  config.cmd_cpu = cmd_words;
  config.cmd_bus = 0x34000000u;
  config.cmd_bytes = sizeof(cmd_words);
  config.command_alignment = 16u;
  config.wait = stm32_test_wait;

  assert(fgfx_nemap_stm32_platform_init(&stm32, &config) == FGFX_OK);
  ops = fgfx_nemap_stm32_platform_ops(&stm32);
  assert(ops != NULL);
  assert(ops->reg_write(ops->userdata, FGFX_NEMAP_REG_CMDADDR,
                        0x12345678u) == FGFX_OK);
  assert(regs[FGFX_NEMAP_REG_CMDADDR / 4u] == 0x12345678u);
  assert(ops->reg_read(ops->userdata, FGFX_NEMAP_REG_CMDADDR,
                       &value) == FGFX_OK);
  assert(value == 0x12345678u);
  assert(ops->addr_to_bus(ops->userdata, &pixels[4], &bus) == FGFX_OK);
  assert(bus == 0x24000004u);

  regs[FGFX_NEMAP_REG_IDREG / 4u] = 0x4e454d41u;
  regs[FGFX_NEMAP_REG_CONFIG / 4u] = 0x01020304u;
  regs[FGFX_NEMAP_REG_CONFIGH / 4u] = 0x05060708u;
  assert(fgfx_nemap_stm32_platform_probe(&stm32,
           fgfx_nemap_profile_stm32h7rs(), &observed) == FGFX_OK);
  assert(observed.observed_idreg == 0x4e454d41u);
  assert(observed.config == 0x01020304u);
  assert(observed.configh == 0x05060708u);
  assert((observed.feature_flags & FGFX_NEMAP_FEATURE_GP_FLAGS) == 0u);
  assert(strcmp(observed.name, "fgfx-nemap-stm32h7rs") == 0);
  regs[FGFX_NEMAP_REG_CONFIGH / 4u] = FGFX_NEMAP_CONFIGH_GP_FLAGS;
  assert(fgfx_nemap_stm32_platform_probe(&stm32,
           fgfx_nemap_profile_stm32u5(), &observed) == FGFX_OK);
  assert((observed.feature_flags & FGFX_NEMAP_FEATURE_GP_FLAGS) != 0u);
  assert(strcmp(observed.name, "fgfx-nemap-stm32u5") == 0);

  fgfx_nemap_command_stream_init(&stream, entries,
                                 sizeof(entries) / sizeof(entries[0]));
  assert(fgfx_nemap_command_stream_write(
           &stream, FGFX_NEMAP_REG_CLID, 7u) == FGFX_OK);
  assert(fgfx_nemap_command_stream_write(
           &stream, FGFX_NEMAP_REG_INTERRUPT,
           FGFX_NEMAP_INTERRUPT_CL_COMPLETE) == FGFX_OK);
  assert(fgfx_nemap_command_stream_submit(ops, &stream, true, 55u) ==
         FGFX_OK);
  assert(cmd_words[0] == FGFX_NEMAP_REG_CLID);
  assert(cmd_words[1] == 7u);
  assert(cmd_words[2] == FGFX_NEMAP_REG_INTERRUPT);
  assert(cmd_words[3] == FGFX_NEMAP_INTERRUPT_CL_COMPLETE);
  assert(regs[FGFX_NEMAP_REG_CMDADDR / 4u] == 0x34000000u);
  assert(regs[FGFX_NEMAP_REG_CMDSIZE / 4u] == 4u);
  assert(wait_seen == 55u);
}

static void test_stm32_platform_ring_submit(void)
{
  static uint32_t regs[1024];
  static uint32_t ring_words[32];
  fgfx_nemap_stm32_platform_config_t config;
  fgfx_nemap_stm32_platform_t stm32;
  const fgfx_nemap_platform_ops_t *ops;

  memset(regs, 0, sizeof(regs));
  memset(ring_words, 0xa5, sizeof(ring_words));
  memset(&config, 0, sizeof(config));
  config.regs = regs;
  config.ring_cpu = ring_words;
  config.ring_bus = 0x38000000u;
  config.ring_bytes = sizeof(ring_words);

  assert(fgfx_nemap_stm32_platform_init(&stm32, &config) == FGFX_OK);
  ops = fgfx_nemap_stm32_platform_ops(&stm32);
  assert(ops != NULL);
  assert(stm32.ring_ready);
  assert(stm32.ring_limit_words == 28u);
  assert(ring_words[28] == (FGFX_NEMAP_HOLDCMD |
                            FGFX_NEMAP_REG_CMDADDR));
  assert(ring_words[29] == 0x38000000u);
  assert(ring_words[30] == (FGFX_NEMAP_HOLDCMD |
                            FGFX_NEMAP_REG_CMDSIZE));
  assert(ring_words[31] == sizeof(ring_words));
  assert(regs[FGFX_NEMAP_REG_CLID / 4u] == 0u);
  assert(regs[FGFX_NEMAP_REG_CMDRINGSTOP / 4u] ==
         (0x38000000u | FGFX_NEMAP_RINGSTOP_NOTRIGGER |
          FGFX_NEMAP_RINGSTOP_ENABLE));
  assert(regs[FGFX_NEMAP_REG_CMDADDR / 4u] == 0x38000000u);
  assert(regs[FGFX_NEMAP_REG_CMDSIZE / 4u] == sizeof(ring_words));

  assert(ops->submit(ops->userdata, 0x34000000u, 16u) == FGFX_OK);
  assert(ring_words[0] == FGFX_NEMAP_REG_CMDADDR);
  assert(ring_words[1] == 0x34000000u);
  assert(ring_words[2] == (FGFX_NEMAP_REG_CMDSIZE |
                           FGFX_NEMAP_CL_PUSH));
  assert(ring_words[3] == 16u);
  assert(regs[FGFX_NEMAP_REG_CMDRINGSTOP / 4u] ==
         (0x38000010u | FGFX_NEMAP_RINGSTOP_ENABLE));
  assert(stm32.ring_offset_words == 4u);
  assert(stm32.last_submission_id == 1u);
  assert(regs[FGFX_NEMAP_REG_CMDADDR / 4u] == 0x38000000u);
}
#endif

typedef struct
{
  uint32_t words[128];
  uint32_t regs[1024];
  size_t alloc_bytes;
  size_t clean_bytes;
  size_t submit_bytes;
  size_t free_bytes;
  uintptr_t submit_bus;
  uint32_t wait_timeout;
  bool freed;
} nemap_submit_capture_t;

static fgfx_status_t capture_cache_clean(void *userdata, const void *ptr,
                                         size_t len)
{
  nemap_submit_capture_t *capture = (nemap_submit_capture_t *)userdata;

  assert(capture != NULL);
  assert(ptr == capture->words);
  capture->clean_bytes = len;
  return FGFX_OK;
}

static fgfx_status_t capture_submit_reg_write(void *userdata,
                                              uint32_t offset,
                                              uint32_t value)
{
  nemap_submit_capture_t *capture = (nemap_submit_capture_t *)userdata;

  assert(capture != NULL);
  assert((offset & 3u) == 0u);
  assert(offset / 4u < sizeof(capture->regs) / sizeof(capture->regs[0]));
  capture->regs[offset / 4u] = value;
  return FGFX_OK;
}

static fgfx_status_t capture_cmd_alloc(void *userdata, size_t bytes,
                                       void **cpu, uintptr_t *bus)
{
  nemap_submit_capture_t *capture = (nemap_submit_capture_t *)userdata;

  assert(capture != NULL);
  assert(cpu != NULL);
  assert(bus != NULL);
  assert(bytes <= sizeof(capture->words));
  capture->alloc_bytes = bytes;
  *cpu = capture->words;
  *bus = 0x12340000u;
  return FGFX_OK;
}

static fgfx_status_t capture_addr_to_bus(void *userdata, const void *ptr,
                                         uintptr_t *bus)
{
  (void)userdata;
  assert(ptr != NULL);
  assert(bus != NULL);
  *bus = 0x55660000u;
  return FGFX_OK;
}

static void capture_cmd_free(void *userdata, void *cpu, size_t bytes)
{
  nemap_submit_capture_t *capture = (nemap_submit_capture_t *)userdata;

  assert(capture != NULL);
  assert(cpu == capture->words);
  capture->freed = true;
  capture->free_bytes = bytes;
}

static fgfx_status_t capture_submit(void *userdata, uintptr_t cmd_bus,
                                    size_t cmd_bytes)
{
  nemap_submit_capture_t *capture = (nemap_submit_capture_t *)userdata;

  assert(capture != NULL);
  capture->submit_bus = cmd_bus;
  capture->submit_bytes = cmd_bytes;
  return FGFX_OK;
}

static fgfx_status_t capture_wait(void *userdata, uint32_t timeout_ms)
{
  nemap_submit_capture_t *capture = (nemap_submit_capture_t *)userdata;

  assert(capture != NULL);
  capture->wait_timeout = timeout_ms;
  return FGFX_OK;
}

static void test_register_command_stream(void)
{
  fgfx_nemap_reg_write_t entries[512];
  fgfx_nemap_cmd_t command_storage[3];
  fgfx_nemap_cmd_buffer_t command_buffer;
  fgfx_nemap_command_stream_t stream;
  fgfx_color_t color = rgba(1, 2, 3, 4);
  fgfx_surface_t target = surface(320, 240, FGFX_FORMAT_RGBA8888);
  fgfx_surface_t src = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_surface_t mask = surface(16, 16, FGFX_FORMAT_A8);
  static uint8_t target_pixels[320u * 240u * 4u];
  static uint8_t src_pixels[64u * 64u * 4u];
  static uint8_t mask_pixels[16u * 16u];
  uint32_t shader_words[4] =
  {
    0x11111111u, 0x22222222u, 0x33333333u, 0x44444444u
  };
  uint32_t mapped;
  nemap_submit_capture_t capture;
  fgfx_nemap_platform_ops_t ops;

  fgfx_nemap_command_stream_init(&stream, entries,
                                 sizeof(entries) / sizeof(entries[0]));
  assert(fgfx_nemap_pack_xy(3, 4) == 0x00040003u);
  assert(fgfx_nemap_pack_rgba(color) == 0x04030201u);
  assert(fgfx_nemap_pack_resxy(320u, 240u) == 0x00f00140u);
  assert(fgfx_nemap_pack_fstride(FGFX_NEMAP_FORMAT_RGBA8888,
                                 FGFX_NEMAP_FILTER_PS, 1280u) ==
         0x01000500u);
  assert(fgfx_nemap_format_from_fgfx(FGFX_FORMAT_RGBA8888, &mapped) ==
         FGFX_OK);
  assert(mapped == FGFX_NEMAP_FORMAT_RGBA8888);
  assert(fgfx_nemap_format_from_fgfx(FGFX_FORMAT_ARGB8888, &mapped) ==
         FGFX_OK);
  assert(mapped == FGFX_NEMAP_FORMAT_ARGB8888);
  assert(fgfx_nemap_format_from_fgfx(FGFX_FORMAT_RGB565, &mapped) ==
         FGFX_OK);
  assert(mapped == FGFX_NEMAP_FORMAT_RGB565);
  assert(fgfx_nemap_format_from_fgfx(FGFX_FORMAT_A8, &mapped) == FGFX_OK);
  assert(mapped == FGFX_NEMAP_FORMAT_A8);
  assert(fgfx_nemap_filter_from_fgfx(FGFX_FILTER_NEAREST) ==
         FGFX_NEMAP_FILTER_PS);
  assert(fgfx_nemap_filter_from_fgfx(FGFX_FILTER_BILINEAR) ==
         FGFX_NEMAP_FILTER_BL);
  assert(fgfx_nemap_blend_from_fgfx(FGFX_BLEND_REPLACE, &mapped) ==
         FGFX_OK);
  assert(mapped == FGFX_NEMAP_BL_SRC);
  assert(fgfx_nemap_blend_from_fgfx(FGFX_BLEND_SRC_OVER, &mapped) ==
         FGFX_OK);
  assert(mapped == FGFX_NEMAP_BL_SRC_OVER);
  assert(fgfx_nemap_blend_from_fgfx(FGFX_BLEND_ADD, &mapped) == FGFX_OK);
  assert(mapped == FGFX_NEMAP_BL_ADD);
  assert(fgfx_nemap_mask_blend_from_fgfx(FGFX_BLEND_SRC_OVER, &mapped) ==
         FGFX_OK);
  assert(mapped == FGFX_NEMAP_BL_SIMPLE);

  assert(fgfx_nemap_command_stream_write_hold(
           &stream, FGFX_NEMAP_REG_DRAW_CMD_NOHOLD, 0x55u) == FGFX_OK);
  assert(stream.count == 1);
  assert(entries[0].reg == (FGFX_NEMAP_HOLDCMD |
                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(fgfx_nemap_command_stream_entry_offset(&entries[0]) ==
         FGFX_NEMAP_REG_DRAW_CMD_NOHOLD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_set_clip(
           &stream, (fgfx_rect_t){2, 3, 4, 5}) == FGFX_OK);
  assert(stream.count == 2);
  assert(entries[0].reg == FGFX_NEMAP_REG_CLIPMIN);
  assert(entries[0].value == 0x00030002u);
  assert(entries[1].reg == FGFX_NEMAP_REG_CLIPMAX);
  assert(entries[1].value == 0x00080006u);

  assert(fgfx_nemap_command_stream_set_clip2(
           &stream, (fgfx_rect_t){10, 11, 2, 3}) == FGFX_OK);
  assert(entries[2].reg == FGFX_NEMAP_REG_CLIPMIN1);
  assert(entries[2].value == 0x000b000au);
  assert(entries[3].reg == FGFX_NEMAP_REG_CLIPMAX1);
  assert(entries[3].value == 0x000e000cu);

  assert(fgfx_nemap_command_stream_set_clid(&stream, 42u) == FGFX_OK);
  assert(entries[4].reg == FGFX_NEMAP_REG_CLID);
  assert(entries[4].value == 42u);
  assert(fgfx_nemap_command_stream_request_completion_interrupt(&stream) ==
         FGFX_OK);
  assert(entries[5].reg == FGFX_NEMAP_REG_INTERRUPT);
  assert(entries[5].value == FGFX_NEMAP_INTERRUPT_CL_COMPLETE);

  memset(&capture, 0, sizeof(capture));
  memset(&ops, 0, sizeof(ops));
  ops.userdata = &capture;
  ops.cache_clean = capture_cache_clean;
  ops.cmd_alloc = capture_cmd_alloc;
  ops.cmd_free = capture_cmd_free;
  ops.submit = capture_submit;
  ops.wait = capture_wait;
  assert(fgfx_nemap_command_stream_submit(&ops, &stream, true, 77u) ==
         FGFX_OK);
  assert(capture.alloc_bytes == stream.count * 2u * sizeof(uint32_t));
  assert(capture.clean_bytes == capture.alloc_bytes);
  assert(capture.submit_bus == 0x12340000u);
  assert(capture.submit_bytes == capture.alloc_bytes);
  assert(capture.free_bytes == capture.alloc_bytes);
  assert(capture.freed);
  assert(capture.wait_timeout == 77u);
  assert(capture.words[0] == entries[0].reg);
  assert(capture.words[1] == entries[0].value);
  assert(capture.words[10] == entries[5].reg);
  assert(capture.words[11] == entries[5].value);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_bind_target(
           &stream, (uintptr_t)0x0000000112345678ull, &target) == FGFX_OK);
  assert(stream.count == 4);
  assert(entries[0].reg == FGFX_NEMAP_REG_TEX0_BASE);
  assert(entries[0].value == 0x12345678u);
  assert(entries[1].reg == FGFX_NEMAP_REG_TEX0_FSTRIDE);
  assert(entries[1].value == 0x01000500u);
  assert(entries[2].reg == FGFX_NEMAP_REG_TEX0_RESXY);
  assert(entries[2].value == 0x00f00140u);
  assert(entries[3].reg == FGFX_NEMAP_REG_TEX0_BASE_H);
  assert(entries[3].value == 0x00000001u);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_set_tex_color(
           &stream, rgba(5, 6, 7, 8)) == FGFX_OK);
  assert(fgfx_nemap_command_stream_set_const_color(
           &stream, 2u, rgba(9, 10, 11, 12)) == FGFX_OK);
  assert(fgfx_nemap_command_stream_matmul_bypass(&stream, true) == FGFX_OK);
  assert(fgfx_nemap_command_stream_set_frag_ptr(&stream, 0x12345678u) ==
         FGFX_OK);
  assert(stream.count == 4);
  assert(entries[0].reg == FGFX_NEMAP_REG_TEX1_COLOR);
  assert(entries[0].value == 0x08070605u);
  assert(entries[1].reg == FGFX_NEMAP_REG_C2);
  assert(entries[1].value == 0x0c0b0a09u);
  assert(entries[2].reg == FGFX_NEMAP_REG_MATMULT);
  assert(entries[2].value == FGFX_NEMAP_MATMULT_BYPASS);
  assert(entries[3].reg == FGFX_NEMAP_REG_CODEPTR);
  assert(entries[3].value == 0x12345678u);
  assert(fgfx_nemap_command_stream_set_const_color(
           &stream, 4u, rgba(1, 1, 1, 1)) == FGFX_ERR_INVALID);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_load_frag_shader(
           &stream, shader_words, 2u, 7u) == FGFX_OK);
  assert(stream.count == 5);
  assert(entries[0].reg == FGFX_NEMAP_REG_IMEM_ADDR);
  assert(entries[0].value == 7u);
  assert(entries[1].reg == FGFX_NEMAP_REG_IMEM_DATA_LOW);
  assert(entries[1].value == 0x11111111u);
  assert(entries[2].reg == FGFX_NEMAP_REG_IMEM_DATA_HIGH);
  assert(entries[2].value == 0x22222222u);
  assert(entries[3].reg == FGFX_NEMAP_REG_IMEM_DATA_LOW);
  assert(entries[3].value == 0x33333333u);
  assert(entries[4].reg == FGFX_NEMAP_REG_IMEM_DATA_HIGH);
  assert(entries[4].value == 0x44444444u);
  assert(fgfx_nemap_command_stream_load_frag_shader(
           &stream, NULL, 1u, 0u) == FGFX_ERR_INVALID);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_bootstrap_pipeline(&stream) == FGFX_OK);
  assert(stream.count == 25u);
  assert(entries[0].reg == FGFX_NEMAP_REG_IMEM_ADDR);
  assert(entries[0].value == FGFX_NEMAP_PRELOAD_ADDR - 7u);
  assert(entries[1].reg == FGFX_NEMAP_REG_IMEM_DATA_LOW);
  assert(entries[1].value == 0u);
  assert(entries[2].reg == FGFX_NEMAP_REG_IMEM_DATA_HIGH);
  assert(entries[2].value == 0u);
  assert(entries[18].reg == FGFX_NEMAP_REG_IMEM_ADDR);
  assert(entries[18].value == FGFX_NEMAP_PRELOAD_ADDR - 1u);
  assert(entries[21].reg == FGFX_NEMAP_REG_IMEM_ADDR);
  assert(entries[21].value == FGFX_NEMAP_PRELOAD_ADDR);
  assert(entries[22].reg == FGFX_NEMAP_REG_IMEM_DATA_LOW);
  assert(entries[22].value == 0x08000002u);
  assert(entries[23].reg == FGFX_NEMAP_REG_IMEM_DATA_HIGH);
  assert(entries[23].value == 0x80000009u);
  assert(entries[24].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[24].value == FGFX_NEMAP_BL_SRC);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_fill_rect_basic(
           &stream, (fgfx_rect_t){2, 3, 4, 5}, color,
           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 5);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[0].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[1].value == 0x04030201u);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[2].value == 0x00030002u);
  assert(entries[3].reg == FGFX_NEMAP_REG_DRAW_ENDXY);
  assert(entries[3].value == 0x00080006u);
  assert(entries[4].reg == (FGFX_NEMAP_HOLDCMD |
                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[4].value == FGFX_NEMAP_DRAW_BOX);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_fill_rect_transformed_basic(
           &stream, (fgfx_rect_t){2, 3, 4, 5},
           translation_transform(10, 20), color,
           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 11);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[0].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[1].value == 0x04030201u);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[2].value == 0x000c0000u);
  assert(entries[3].reg == FGFX_NEMAP_REG_DRAW_PT0_Y);
  assert(entries[3].value == 0x00170000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[4].value == 0x00100000u);
  assert(entries[5].reg == FGFX_NEMAP_REG_DRAW_PT1_Y);
  assert(entries[5].value == 0x00170000u);
  assert(entries[6].reg == FGFX_NEMAP_REG_DRAW_PT2_X);
  assert(entries[6].value == 0x00100000u);
  assert(entries[7].reg == FGFX_NEMAP_REG_DRAW_PT2_Y);
  assert(entries[7].value == 0x001c0000u);
  assert(entries[8].reg == FGFX_NEMAP_REG_DRAW_PT3_X);
  assert(entries[8].value == 0x000c0000u);
  assert(entries[9].reg == FGFX_NEMAP_REG_DRAW_PT3_Y);
  assert(entries[9].value == 0x001c0000u);
  assert(entries[10].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[10].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_rect_basic(
           &stream, (fgfx_rect_t){2, 3, 10, 12}, 2, color,
           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 20);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[2].value == 0x00030002u);
  assert(entries[3].reg == FGFX_NEMAP_REG_DRAW_ENDXY);
  assert(entries[3].value == 0x0005000cu);
  assert(entries[7].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[7].value == 0x000d0002u);
  assert(entries[12].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[12].value == 0x00050002u);
  assert(entries[17].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[17].value == 0x0005000au);
  assert(entries[19].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_rect_transformed_basic(
           &stream, (fgfx_rect_t){2, 3, 10, 12}, 2,
           translation_transform(10, 20), color,
           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 44);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[0].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[2].value == 0x000c0000u);
  assert(entries[3].reg == FGFX_NEMAP_REG_DRAW_PT0_Y);
  assert(entries[3].value == 0x00170000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[4].value == 0x00160000u);
  assert(entries[5].reg == FGFX_NEMAP_REG_DRAW_PT1_Y);
  assert(entries[5].value == 0x00170000u);
  assert(entries[10].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[10].value == FGFX_NEMAP_DRAW_QUAD);
  assert(entries[43].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[43].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_fill_rounded_rect_basic(
           &stream, (fgfx_rect_t){2, 3, 6, 4}, 2, color,
           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 14);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[2].value == 0x00030003u);
  assert(entries[13].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[13].value == FGFX_NEMAP_DRAW_LINE);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_fill_rounded_rect_radii_basic(
           &stream, (fgfx_rect_t){2, 3, 8, 6},
           (fgfx_corner_radii_t){3, 1, 2, 0}, color,
           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count > 14);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[2].value == 0x00030003u);
  assert(entries[stream.count - 1u].reg == (FGFX_NEMAP_HOLDCMD |
                                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_LINE);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_rounded_rect_radii_basic(
           &stream, (fgfx_rect_t){2, 3, 8, 6},
           (fgfx_corner_radii_t){3, 1, 2, 0},
           &(fgfx_stroke_style_t){1, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_BEVEL, 4,
                                  {0}, 0, 0},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count > 14);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[2].value == 0x00030003u);
  assert(entries[stream.count - 1u].reg == (FGFX_NEMAP_HOLDCMD |
                                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_LINE);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_rounded_rect_radii_basic(
           &stream, (fgfx_rect_t){2, 3, 12, 8},
           (fgfx_corner_radii_t){3, 1, 2, 0},
           &(fgfx_stroke_style_t){2, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_BEVEL, 4,
                                  {3, 2}, 2, 0},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count > 22);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[10].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[10].value == FGFX_NEMAP_DRAW_QUAD);
  assert(entries[stream.count - 1u].reg == (FGFX_NEMAP_HOLDCMD |
                                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_rounded_rect_radii_basic(
           &stream, (fgfx_rect_t){2, 3, 12, 8},
           (fgfx_corner_radii_t){3, 1, 2, 0},
           &(fgfx_stroke_style_t){2, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_BEVEL, 4,
                                  {3, 2}, 2, 1},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count > 22);
  assert(entries[stream.count - 1u].reg == (FGFX_NEMAP_HOLDCMD |
                                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_ellipse_basic(
           &stream, (fgfx_rect_t){2, 3, 6, 4}, 1, color,
           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count > 14);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[stream.count - 1u].reg == (FGFX_NEMAP_HOLDCMD |
                                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_LINE);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_ellipse_styled_basic(
           &stream, (fgfx_rect_t){2, 3, 6, 4},
           &(fgfx_stroke_style_t){1, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_BEVEL, 4,
                                  {0}, 0, 0},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count > 14);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[stream.count - 1u].reg == (FGFX_NEMAP_HOLDCMD |
                                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_LINE);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_ellipse_styled_basic(
           &stream, (fgfx_rect_t){2, 3, 12, 8},
           &(fgfx_stroke_style_t){2, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_BEVEL, 4,
                                  {3, 2}, 2, 0},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count > 22);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[10].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[10].value == FGFX_NEMAP_DRAW_QUAD);
  assert(entries[stream.count - 1u].reg == (FGFX_NEMAP_HOLDCMD |
                                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_ellipse_styled_basic(
           &stream, (fgfx_rect_t){2, 3, 12, 8},
           &(fgfx_stroke_style_t){2, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_BEVEL, 4,
                                  {3, 2}, 2, 1},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count > 22);
  assert(entries[stream.count - 1u].reg == (FGFX_NEMAP_HOLDCMD |
                                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_line_basic(
           &stream, 1, 2, 9, 10, color, FGFX_BLEND_ADD) == FGFX_OK);
  assert(stream.count == 5);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[0].value == FGFX_NEMAP_BL_ADD);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[1].value == 0x04030201u);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[2].value == 0x00020001u);
  assert(entries[3].reg == FGFX_NEMAP_REG_DRAW_ENDXY);
  assert(entries[3].value == 0x000a0009u);
  assert(entries[4].reg == (FGFX_NEMAP_HOLDCMD |
                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[4].value == FGFX_NEMAP_DRAW_LINE);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_line_styled_basic(
           &stream, 2, 3, 10, 3,
           &(fgfx_stroke_style_t){4, FGFX_STROKE_CAP_SQUARE,
                                  FGFX_STROKE_JOIN_MITER, 4, {0}, 0, 0},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 11);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[0].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[1].value == 0x04030201u);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[2].value == 0x00000000u);
  assert(entries[3].reg == FGFX_NEMAP_REG_DRAW_PT0_Y);
  assert(entries[3].value == 0x00050000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[4].value == 0x000c0000u);
  assert(entries[5].reg == FGFX_NEMAP_REG_DRAW_PT1_Y);
  assert(entries[5].value == 0x00050000u);
  assert(entries[6].reg == FGFX_NEMAP_REG_DRAW_PT2_X);
  assert(entries[6].value == 0x000c0000u);
  assert(entries[7].reg == FGFX_NEMAP_REG_DRAW_PT2_Y);
  assert(entries[7].value == 0x00010000u);
  assert(entries[8].reg == FGFX_NEMAP_REG_DRAW_PT3_X);
  assert(entries[8].value == 0x00000000u);
  assert(entries[9].reg == FGFX_NEMAP_REG_DRAW_PT3_Y);
  assert(entries[9].value == 0x00010000u);
  assert(entries[10].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[10].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_line_styled_basic(
           &stream, 2, 3, 10, 3,
           &(fgfx_stroke_style_t){4, FGFX_STROKE_CAP_ROUND,
                                  FGFX_STROKE_JOIN_MITER, 4, {0}, 0, 0},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 39);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[10].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[10].value == FGFX_NEMAP_DRAW_QUAD);
  assert(entries[11].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[13].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[25].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[stream.count - 1u].reg == (FGFX_NEMAP_HOLDCMD |
                                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_LINE);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_line_styled_basic(
           &stream, 2, 3, 2, 3,
           &(fgfx_stroke_style_t){4, FGFX_STROKE_CAP_ROUND,
                                  FGFX_STROKE_JOIN_MITER, 4, {0}, 0, 0},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 14);
  assert(entries[stream.count - 1u].reg == (FGFX_NEMAP_HOLDCMD |
                                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_LINE);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_line_styled_basic(
           &stream, 2, 3, 12, 3,
           &(fgfx_stroke_style_t){4, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_MITER, 4, {3, 2}, 2, 0},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 22);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[2].value == 0x00020000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[4].value == 0x00050000u);
  assert(entries[10].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[10].value == FGFX_NEMAP_DRAW_QUAD);
  assert(entries[13].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[13].value == 0x00070000u);
  assert(entries[15].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[15].value == 0x000a0000u);
  assert(entries[21].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[21].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_line_styled_basic(
           &stream, 2, 3, 12, 3,
           &(fgfx_stroke_style_t){4, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_MITER, 4, {3, 2}, 2, 1},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 33);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[2].value == 0x00020000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[4].value == 0x00040000u);
  assert(entries[13].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[13].value == 0x00060000u);
  assert(entries[15].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[15].value == 0x00090000u);
  assert(entries[24].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[24].value == 0x000b0000u);
  assert(entries[26].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[26].value == 0x000c0000u);
  assert(entries[32].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[32].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_rect_styled_basic(
           &stream, (fgfx_rect_t){2, 3, 8, 4},
           fgfx_transform2d_identity(),
           &(fgfx_stroke_style_t){2, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_BEVEL, 4, {0}, 0, 0},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 44);
  assert(entries[0].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[0].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[1].reg == FGFX_NEMAP_REG_DRAW_COLOR);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[2].value == 0x00020000u);
  assert(entries[3].reg == FGFX_NEMAP_REG_DRAW_PT0_Y);
  assert(entries[3].value == 0x00040000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[4].value == 0x000a0000u);
  assert(entries[5].reg == FGFX_NEMAP_REG_DRAW_PT1_Y);
  assert(entries[5].value == 0x00040000u);
  assert(entries[10].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[10].value == FGFX_NEMAP_DRAW_QUAD);
  assert(entries[11].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[43].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[43].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_rect_styled_basic(
           &stream, (fgfx_rect_t){2, 3, 8, 4},
           fgfx_transform2d_identity(),
           &(fgfx_stroke_style_t){2, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_BEVEL, 4, {3, 2}, 2, 0},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 66);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[2].value == 0x00020000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[4].value == 0x00050000u);
  assert(entries[10].value == FGFX_NEMAP_DRAW_QUAD);
  assert(entries[13].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[13].value == 0x00070000u);
  assert(entries[15].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[15].value == 0x000a0000u);
  assert(entries[32].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[32].value == FGFX_NEMAP_DRAW_QUAD);
  assert(entries[65].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[65].value == FGFX_NEMAP_DRAW_QUAD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_stroke_rect_styled_basic(
           &stream, (fgfx_rect_t){2, 3, 8, 4},
           fgfx_transform2d_identity(),
           &(fgfx_stroke_style_t){2, FGFX_STROKE_CAP_BUTT,
                                  FGFX_STROKE_JOIN_BEVEL, 4, {3, 2}, 2, 1},
           color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count >= 11);
  assert(entries[2].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[2].value == 0x00020000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_DRAW_PT1_X);
  assert(entries[4].value == 0x00040000u);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_blit_basic(
           &stream, (fgfx_rect_t){1, 2, 4, 5},
           (fgfx_rect_t){7, 11, 4, 5}, FGFX_BLEND_SRC_OVER,
           FGFX_ALPHA_STRAIGHT, 255u) == FGFX_OK);
  assert(stream.count == 10);
  assert(entries[0].reg == FGFX_NEMAP_REG_MM12);
  assert(entries[0].value == 0xc1100000u);
  assert(entries[1].reg == FGFX_NEMAP_REG_MM02);
  assert(entries[1].value == 0xc0c00000u);
  assert(entries[2].reg == FGFX_NEMAP_REG_MM00);
  assert(entries[2].value == 0x3f800000u);
  assert(entries[3].reg == FGFX_NEMAP_REG_MM01);
  assert(entries[3].value == 0x00000000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_MM10);
  assert(entries[4].value == 0x00000000u);
  assert(entries[5].reg == FGFX_NEMAP_REG_MM11);
  assert(entries[5].value == 0x3f800000u);
  assert(entries[6].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[6].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[7].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[7].value == 0x000b0007u);
  assert(entries[8].reg == FGFX_NEMAP_REG_DRAW_ENDXY);
  assert(entries[8].value == 0x0010000bu);
  assert(entries[9].reg == (FGFX_NEMAP_HOLDCMD |
                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[9].value == FGFX_NEMAP_DRAW_BOX);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_blit_basic(
           &stream, (fgfx_rect_t){2, 4, 8, 6},
           (fgfx_rect_t){10, 20, 16, 12}, FGFX_BLEND_REPLACE,
           FGFX_ALPHA_STRAIGHT, 255u) == FGFX_OK);
  assert(stream.count == 10);
  assert(entries[0].reg == FGFX_NEMAP_REG_MM12);
  assert(entries[0].value == 0xc0c00000u);
  assert(entries[1].reg == FGFX_NEMAP_REG_MM02);
  assert(entries[1].value == 0xc0400000u);
  assert(entries[2].reg == FGFX_NEMAP_REG_MM00);
  assert(entries[2].value == 0x3f000000u);
  assert(entries[3].reg == FGFX_NEMAP_REG_MM01);
  assert(entries[3].value == 0x00000000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_MM10);
  assert(entries[4].value == 0x00000000u);
  assert(entries[5].reg == FGFX_NEMAP_REG_MM11);
  assert(entries[5].value == 0x3f000000u);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_blit_affine_basic(
           &stream,
           (fgfx_transform2d_t){65536, 32768, 131072,
                                -32768, 65536, -196608},
           (fgfx_rect_t){3, 4, 9, 10}, FGFX_BLEND_ADD,
           FGFX_ALPHA_STRAIGHT, 255u) == FGFX_OK);
  assert(stream.count == 10);
  assert(entries[0].reg == FGFX_NEMAP_REG_MM12);
  assert(entries[0].value == 0xc0400000u);
  assert(entries[1].reg == FGFX_NEMAP_REG_MM02);
  assert(entries[1].value == 0x40000000u);
  assert(entries[2].reg == FGFX_NEMAP_REG_MM00);
  assert(entries[2].value == 0x3f800000u);
  assert(entries[3].reg == FGFX_NEMAP_REG_MM01);
  assert(entries[3].value == 0x3f000000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_MM10);
  assert(entries[4].value == 0xbf000000u);
  assert(entries[5].reg == FGFX_NEMAP_REG_MM11);
  assert(entries[5].value == 0x3f800000u);
  assert(entries[6].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[6].value == FGFX_NEMAP_BL_ADD);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_blit_basic(
           &stream, (fgfx_rect_t){1, 2, 4, 5},
           (fgfx_rect_t){7, 11, 4, 5}, FGFX_BLEND_SRC_OVER,
           FGFX_ALPHA_STRAIGHT, 128u) == FGFX_OK);
  assert(stream.count == 16);
  assert(entries[6].reg == FGFX_NEMAP_REG_C1);
  assert(entries[6].value == 0x80808080u);
  assert(entries[7].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[7].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[8].reg == FGFX_NEMAP_REG_MATMULT);
  assert(entries[8].value == 0u);
  assert(entries[9].reg == FGFX_NEMAP_REG_IMEM_ADDR);
  assert(entries[9].value == 0u);
  assert(entries[10].reg == FGFX_NEMAP_REG_IMEM_DATA_LOW);
  assert(entries[10].value == 0x080c0002u);
  assert(entries[11].reg == FGFX_NEMAP_REG_IMEM_DATA_HIGH);
  assert(entries[11].value == 0x80076187u);
  assert(entries[12].reg == FGFX_NEMAP_REG_CODEPTR);
  assert(entries[12].value == 0x141f8000u);
  assert(entries[15].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[15].value == FGFX_NEMAP_DRAW_BOX);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_blit_basic(
           &stream, (fgfx_rect_t){1, 2, 4, 5},
           (fgfx_rect_t){7, 11, 4, 5}, FGFX_BLEND_ADD,
           FGFX_ALPHA_STRAIGHT, 64u) == FGFX_OK);
  assert(stream.count == 16);
  assert(entries[6].reg == FGFX_NEMAP_REG_C1);
  assert(entries[6].value == 0x40404040u);
  assert(entries[7].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[7].value == FGFX_NEMAP_BL_ADD);
  assert(entries[11].reg == FGFX_NEMAP_REG_IMEM_DATA_HIGH);
  assert(entries[11].value == 0x80046187u);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_blit_basic(
           &stream, (fgfx_rect_t){1, 2, 4, 5},
           (fgfx_rect_t){7, 11, 4, 5}, FGFX_BLEND_SRC_OVER,
           FGFX_ALPHA_PREMULTIPLIED, 128u) == FGFX_OK);
  assert(stream.count == 16);
  assert(entries[6].reg == FGFX_NEMAP_REG_C1);
  assert(entries[6].value == 0x80808080u);
  assert(entries[7].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[7].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[11].reg == FGFX_NEMAP_REG_IMEM_DATA_HIGH);
  assert(entries[11].value == 0x80046187u);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_mask_blend_basic(
           &stream, (fgfx_rect_t){1, 2, 4, 5},
           (fgfx_rect_t){7, 11, 4, 5}, color,
           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 11);
  assert(entries[0].reg == FGFX_NEMAP_REG_MM12);
  assert(entries[0].value == 0xc1100000u);
  assert(entries[1].reg == FGFX_NEMAP_REG_MM02);
  assert(entries[1].value == 0xc0c00000u);
  assert(entries[2].reg == FGFX_NEMAP_REG_MM00);
  assert(entries[2].value == 0x3f800000u);
  assert(entries[6].reg == FGFX_NEMAP_REG_TEX1_COLOR);
  assert(entries[6].value == 0x04030201u);
  assert(entries[7].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[7].value == FGFX_NEMAP_BL_SIMPLE);
  assert(entries[10].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[10].value == FGFX_NEMAP_DRAW_BOX);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_mask_blend_transformed_basic(
           &stream,
           (fgfx_transform2d_t){65536, 0, -(12 << 16),
                                0, 65536, -(23 << 16)},
           (fgfx_rect_t){12, 23, 4, 5}, color,
           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 11);
  assert(entries[0].reg == FGFX_NEMAP_REG_MM12);
  assert(entries[0].value == 0xc1b80000u);
  assert(entries[1].reg == FGFX_NEMAP_REG_MM02);
  assert(entries[1].value == 0xc1400000u);
  assert(entries[2].reg == FGFX_NEMAP_REG_MM00);
  assert(entries[2].value == 0x3f800000u);
  assert(entries[6].reg == FGFX_NEMAP_REG_TEX1_COLOR);
  assert(entries[6].value == 0x04030201u);
  assert(entries[7].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[7].value == FGFX_NEMAP_BL_SIMPLE);
  assert(entries[8].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[8].value == 0x0017000cu);
  assert(entries[10].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[10].value == FGFX_NEMAP_DRAW_BOX);

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_gradient_rect_basic(
           &stream, (fgfx_rect_t){2, 3, 6, 4},
           rgba(10, 20, 30, 40), rgba(20, 30, 40, 50),
           false, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 16);
  assert(entries[0].reg == FGFX_NEMAP_REG_RED_INIT);
  assert(entries[0].value == 0x000a0000u);
  assert(entries[1].reg == FGFX_NEMAP_REG_GRE_INIT);
  assert(entries[1].value == 0x00140000u);
  assert(entries[2].reg == FGFX_NEMAP_REG_BLU_INIT);
  assert(entries[2].value == 0x001e0000u);
  assert(entries[3].reg == FGFX_NEMAP_REG_ALF_INIT);
  assert(entries[3].value == 0x00280000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_RED_DX);
  assert(entries[4].value == 0x00020000u);
  assert(entries[5].reg == FGFX_NEMAP_REG_RED_DY);
  assert(entries[5].value == 0u);
  assert(entries[6].reg == FGFX_NEMAP_REG_GRE_DX);
  assert(entries[6].value == 0x00020000u);
  assert(entries[7].reg == FGFX_NEMAP_REG_GRE_DY);
  assert(entries[7].value == 0u);
  assert(entries[12].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[12].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[13].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[13].value == 0x00030002u);
  assert(entries[14].reg == FGFX_NEMAP_REG_DRAW_ENDXY);
  assert(entries[14].value == 0x00070008u);
  assert(entries[15].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[15].value == (FGFX_NEMAP_DRAW_FLAG_GRADIENT |
                               FGFX_NEMAP_DRAW_BOX));

  fgfx_nemap_command_stream_clear(&stream);
  assert(fgfx_nemap_command_stream_gradient_rect_transformed_basic(
           &stream, (fgfx_rect_t){2, 3, 6, 4},
           translation_transform(10, 20),
           rgba(10, 20, 30, 40), rgba(20, 30, 40, 50),
           false, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(stream.count == 22);
  assert(entries[0].reg == FGFX_NEMAP_REG_RED_INIT);
  assert(entries[0].value == 0x000a0000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_RED_DX);
  assert(entries[4].value == 0x00020000u);
  assert(entries[5].reg == FGFX_NEMAP_REG_RED_DY);
  assert(entries[5].value == 0u);
  assert(entries[12].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[12].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[13].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[13].value == 0x000c0000u);
  assert(entries[14].reg == FGFX_NEMAP_REG_DRAW_PT0_Y);
  assert(entries[14].value == 0x00170000u);
  assert(entries[19].reg == FGFX_NEMAP_REG_DRAW_PT3_X);
  assert(entries[19].value == 0x000c0000u);
  assert(entries[21].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[21].value == (FGFX_NEMAP_DRAW_FLAG_GRADIENT |
                               FGFX_NEMAP_DRAW_QUAD));

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 3;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_SET_CLIP;
  command_storage[1].rect = (fgfx_rect_t){0, 0, 10, 20};
  command_storage[2].kind = FGFX_NEMAP_CMD_FILL;
  command_storage[2].dst_rect = (fgfx_rect_t){2, 3, 4, 5};
  command_storage[2].color = color;
  command_storage[2].blend = FGFX_BLEND_SRC_OVER;
  target.pixels = target_pixels;
  memset(&ops, 0, sizeof(ops));
  ops.addr_to_bus = capture_addr_to_bus;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count == 10);
  assert(entries[0].reg == FGFX_NEMAP_REG_TEX0_BASE);
  assert(entries[0].value == 0x55660000u);
  assert(entries[1].reg == FGFX_NEMAP_REG_TEX0_FSTRIDE);
  assert(entries[2].reg == FGFX_NEMAP_REG_TEX0_RESXY);
  assert(entries[3].reg == FGFX_NEMAP_REG_CLIPMIN);
  assert(entries[3].value == 0x00000000u);
  assert(entries[4].reg == FGFX_NEMAP_REG_CLIPMAX);
  assert(entries[4].value == 0x0014000au);
  assert(entries[5].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[5].value == FGFX_NEMAP_BL_SRC_OVER);
  assert(entries[9].reg == (FGFX_NEMAP_HOLDCMD |
                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 3;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_SET_CLIP;
  command_storage[1].rect = (fgfx_rect_t){0, 0, 10, 20};
  command_storage[2].kind = FGFX_NEMAP_CMD_GRADIENT;
  command_storage[2].dst_rect = (fgfx_rect_t){2, 3, 6, 4};
  command_storage[2].c0 = rgba(10, 20, 30, 40);
  command_storage[2].c1 = rgba(20, 30, 40, 50);
  command_storage[2].vertical = false;
  command_storage[2].blend = FGFX_BLEND_SRC_OVER;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count == 21);
  assert(entries[5].reg == FGFX_NEMAP_REG_RED_INIT);
  assert(entries[9].reg == FGFX_NEMAP_REG_RED_DX);
  assert(entries[9].value == 0x00020000u);
  assert(entries[17].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[20].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[20].value == (FGFX_NEMAP_DRAW_FLAG_GRADIENT |
                               FGFX_NEMAP_DRAW_BOX));

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 3;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_SET_CLIP;
  command_storage[1].rect = (fgfx_rect_t){0, 0, 10, 20};
  command_storage[2].kind = FGFX_NEMAP_CMD_GRADIENT_QUAD;
  command_storage[2].dst_rect = (fgfx_rect_t){2, 3, 6, 4};
  command_storage[2].transform = translation_transform(10, 20);
  command_storage[2].c0 = rgba(10, 20, 30, 40);
  command_storage[2].c1 = rgba(20, 30, 40, 50);
  command_storage[2].vertical = false;
  command_storage[2].blend = FGFX_BLEND_SRC_OVER;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count == 27);
  assert(entries[5].reg == FGFX_NEMAP_REG_RED_INIT);
  assert(entries[9].reg == FGFX_NEMAP_REG_RED_DX);
  assert(entries[9].value == 0x00020000u);
  assert(entries[17].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[18].reg == FGFX_NEMAP_REG_DRAW_PT0_X);
  assert(entries[26].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[26].value == (FGFX_NEMAP_DRAW_FLAG_GRADIENT |
                               FGFX_NEMAP_DRAW_QUAD));

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 2;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_STROKE_RECT;
  command_storage[1].rect = (fgfx_rect_t){2, 3, 10, 12};
  command_storage[1].thickness = 2;
  command_storage[1].color = color;
  command_storage[1].blend = FGFX_BLEND_SRC_OVER;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count == 23);
  assert(entries[3].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[5].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[5].value == 0x00030002u);

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 2;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_FILL_ROUNDED_RECT;
  command_storage[1].rect = (fgfx_rect_t){2, 3, 6, 4};
  command_storage[1].radius = 2;
  command_storage[1].color = color;
  command_storage[1].blend = FGFX_BLEND_SRC_OVER;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count == 17);
  assert(entries[3].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[5].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[5].value == 0x00030003u);

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 2;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_FILL_ROUNDED_RECT_RADII;
  command_storage[1].rect = (fgfx_rect_t){2, 3, 8, 6};
  command_storage[1].radii = (fgfx_corner_radii_t){3, 1, 2, 0};
  command_storage[1].color = color;
  command_storage[1].blend = FGFX_BLEND_SRC_OVER;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count > 17);
  assert(entries[3].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[5].reg == FGFX_NEMAP_REG_DRAW_STARTXY);
  assert(entries[5].value == 0x00030003u);

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 2;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_STROKE_ELLIPSE;
  command_storage[1].rect = (fgfx_rect_t){2, 3, 6, 4};
  command_storage[1].thickness = 1;
  command_storage[1].color = color;
  command_storage[1].blend = FGFX_BLEND_SRC_OVER;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count > 17);
  assert(entries[3].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[stream.count - 1u].value == FGFX_NEMAP_DRAW_LINE);

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 2;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_LINE;
  command_storage[1].x0 = 1;
  command_storage[1].y0 = 2;
  command_storage[1].x1 = 9;
  command_storage[1].y1 = 10;
  command_storage[1].color = color;
  command_storage[1].blend = FGFX_BLEND_ADD;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count == 8);
  assert(entries[3].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[3].value == FGFX_NEMAP_BL_ADD);
  assert(entries[7].reg == (FGFX_NEMAP_HOLDCMD |
                            FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));
  assert(entries[7].value == FGFX_NEMAP_DRAW_LINE);

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 2;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_BLIT;
  command_storage[1].src = &src;
  command_storage[1].src_rect = (fgfx_rect_t){1, 2, 4, 5};
  command_storage[1].dst_rect = (fgfx_rect_t){7, 11, 4, 5};
  command_storage[1].filter = FGFX_FILTER_NEAREST;
  command_storage[1].blend = FGFX_BLEND_SRC_OVER;
  command_storage[1].alpha_mode = FGFX_ALPHA_STRAIGHT;
  command_storage[1].opacity = 255u;
  target.pixels = target_pixels;
  src.pixels = src_pixels;
  memset(&ops, 0, sizeof(ops));
  ops.addr_to_bus = capture_addr_to_bus;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count == 16);
  assert(entries[0].reg == FGFX_NEMAP_REG_TEX0_BASE);
  assert(entries[3].reg == FGFX_NEMAP_REG_TEX1_BASE);
  assert(entries[6].reg == FGFX_NEMAP_REG_MM12);
  assert(entries[6].value == 0xc1100000u);
  assert(entries[7].reg == FGFX_NEMAP_REG_MM02);
  assert(entries[7].value == 0xc0c00000u);
  assert(entries[8].reg == FGFX_NEMAP_REG_MM00);
  assert(entries[8].value == 0x3f800000u);
  assert(entries[9].reg == FGFX_NEMAP_REG_MM01);
  assert(entries[9].value == 0x00000000u);
  assert(entries[10].reg == FGFX_NEMAP_REG_MM10);
  assert(entries[10].value == 0x00000000u);
  assert(entries[11].reg == FGFX_NEMAP_REG_MM11);
  assert(entries[11].value == 0x3f800000u);
  assert(entries[12].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[15].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 2;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_BLIT_AFFINE;
  command_storage[1].src = &src;
  command_storage[1].dst_rect = (fgfx_rect_t){3, 4, 9, 10};
  command_storage[1].transform =
    (fgfx_transform2d_t){65536, 32768, 131072, -32768, 65536, -196608};
  command_storage[1].filter = FGFX_FILTER_BILINEAR;
  command_storage[1].blend = FGFX_BLEND_ADD;
  command_storage[1].alpha_mode = FGFX_ALPHA_STRAIGHT;
  command_storage[1].opacity = 255u;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count == 16);
  assert(entries[0].reg == FGFX_NEMAP_REG_TEX0_BASE);
  assert(entries[3].reg == FGFX_NEMAP_REG_TEX1_BASE);
  assert(entries[6].reg == FGFX_NEMAP_REG_MM12);
  assert(entries[6].value == 0xc0400000u);
  assert(entries[7].reg == FGFX_NEMAP_REG_MM02);
  assert(entries[7].value == 0x40000000u);
  assert(entries[8].reg == FGFX_NEMAP_REG_MM00);
  assert(entries[8].value == 0x3f800000u);
  assert(entries[9].reg == FGFX_NEMAP_REG_MM01);
  assert(entries[9].value == 0x3f000000u);
  assert(entries[10].reg == FGFX_NEMAP_REG_MM10);
  assert(entries[10].value == 0xbf000000u);
  assert(entries[11].reg == FGFX_NEMAP_REG_MM11);
  assert(entries[11].value == 0x3f800000u);
  assert(entries[12].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[12].value == FGFX_NEMAP_BL_ADD);
  assert(entries[15].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));

  fgfx_nemap_command_stream_clear(&stream);
  memset(&command_storage, 0, sizeof(command_storage));
  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  command_buffer.count = 2;
  command_storage[0].kind = FGFX_NEMAP_CMD_SET_TARGET;
  command_storage[1].kind = FGFX_NEMAP_CMD_MASK_BLEND;
  command_storage[1].mask = &mask;
  command_storage[1].src_rect = (fgfx_rect_t){1, 2, 4, 5};
  command_storage[1].dst_rect = (fgfx_rect_t){7, 11, 4, 5};
  command_storage[1].color = color;
  command_storage[1].blend = FGFX_BLEND_SRC_OVER;
  mask.pixels = mask_pixels;
  assert(fgfx_nemap_command_stream_encode_buffer(
           &ops, &command_buffer, &target, &stream) == FGFX_OK);
  assert(stream.count == 17);
  assert(entries[0].reg == FGFX_NEMAP_REG_TEX0_BASE);
  assert(entries[3].reg == FGFX_NEMAP_REG_TEX1_BASE);
  assert(entries[6].reg == FGFX_NEMAP_REG_MM12);
  assert(entries[12].reg == FGFX_NEMAP_REG_TEX1_COLOR);
  assert(entries[13].reg == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(entries[13].value == FGFX_NEMAP_BL_SIMPLE);
  assert(entries[16].reg == (FGFX_NEMAP_HOLDCMD |
                             FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));

  fgfx_nemap_command_stream_init(&stream, entries, 1);
  assert(fgfx_nemap_command_stream_write(&stream, FGFX_NEMAP_REG_CLID, 1u) ==
         FGFX_OK);
  assert(fgfx_nemap_command_stream_write(&stream, FGFX_NEMAP_REG_CLID, 2u) ==
         FGFX_ERR_OVERFLOW);
  assert(stream.overflow);
  assert(stream.count == 1);
  assert(entries[0].value == 1u);
}

static void test_nemap_submit_plan_bridge(void)
{
  fgfx_display_list_t list;
  fgfx_nemap_cmd_t command_storage[8];
  fgfx_nemap_reg_write_t stream_entries[64];
  fgfx_nemap_cmd_buffer_t command_buffer;
  fgfx_nemap_backend_t backend;
  fgfx_surface_t target = surface(32, 24, FGFX_FORMAT_RGBA8888);
  static uint8_t target_pixels[32u * 24u * 4u];
  fgfx_frame_plan_t plan;
  nemap_submit_capture_t capture;
  fgfx_nemap_platform_ops_t ops;

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){2, 3, 4, 5},
                           rgba(1, 2, 3, 4),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  target.pixels = target_pixels;

  memset(&capture, 0, sizeof(capture));
  memset(&ops, 0, sizeof(ops));
  ops.userdata = &capture;
  ops.cache_clean = capture_cache_clean;
  ops.cmd_alloc = capture_cmd_alloc;
  ops.cmd_free = capture_cmd_free;
  ops.submit = capture_submit;
  ops.wait = capture_wait;
  ops.addr_to_bus = capture_addr_to_bus;
  ops.reg_write = capture_submit_reg_write;

  fgfx_nemap_cmd_buffer_init(&command_buffer, command_storage,
                             sizeof(command_storage) /
                             sizeof(command_storage[0]));
  fgfx_nemap_backend_init_profile(&backend, &command_buffer,
                                  test_nemap_profile(), &ops);
  build_plan(&list, &target, &backend, &plan);
  assert(fgfx_nemap_submit_plan(&backend, &list, &target, &plan,
                                stream_entries,
                                sizeof(stream_entries) /
                                sizeof(stream_entries[0]),
                                true, 88u) == FGFX_OK);

  assert(command_buffer.count == 3u);
  assert(command_storage[0].kind == FGFX_NEMAP_CMD_SET_TARGET);
  assert(command_storage[1].kind == FGFX_NEMAP_CMD_SET_CLIP);
  assert(command_storage[2].kind == FGFX_NEMAP_CMD_FILL);
  assert(capture.submit_bus == 0x12340000u);
  assert(capture.submit_bytes == capture.alloc_bytes);
  assert(capture.wait_timeout == 88u);
  assert(capture.regs[FGFX_NEMAP_REG_CMDSTATUS / 4u] == 0u);
  assert(capture.regs[FGFX_NEMAP_REG_STATUS / 4u] == 0u);
  assert(capture.regs[FGFX_NEMAP_REG_INTERRUPT / 4u] == 0u);
  assert(capture.regs[FGFX_NEMAP_REG_BUSERROR_MASK / 4u] ==
         FGFX_NEMAP_BUSERROR_MASK_ALL);
  assert(capture.words[0] == FGFX_NEMAP_REG_IMEM_ADDR);
  assert(capture.words[1] == FGFX_NEMAP_PRELOAD_ADDR - 7u);
  assert(capture.words[48] == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(capture.words[49] == FGFX_NEMAP_BL_SRC);
  assert(capture.words[50] == FGFX_NEMAP_REG_TEX0_BASE);
  assert(capture.words[51] == 0x55660000u);
  assert(capture.words[56] == FGFX_NEMAP_REG_CLIPMIN);
  assert(capture.words[60] == FGFX_NEMAP_REG_ROPBLENDER_BLEND_MODE);
  assert(capture.words[68] == (FGFX_NEMAP_HOLDCMD |
                               FGFX_NEMAP_REG_DRAW_CMD_NOHOLD));

  fgfx_display_list_deinit(&list);
}

int main(void)
{
  test_caps_and_native_encoding();
  test_transformed_fill_rect_and_line_subsets();
  test_line_styled_solid_subset();
  test_stroke_rect_styled_solid_subset();
  test_transformed_blit_uses_affine_path();
  test_transformed_mask_blend_subset();
  test_transformed_gradient_subset();
  test_path_and_3d_fallback();
  test_per_corner_rounded_stroke_solid_subset();
  test_per_corner_rounded_stroke_fallback();
  test_stroke_ellipse_styled_solid_subset();
  test_opacity_state_for_color_paths();
  test_opacity_push_pop_and_texture_opacity();
  test_texture_opacity_affine_and_premultiplied_native();
  test_fallback_surface_composite_and_overflow();
  test_profiles_and_null_platform();
  test_platform_control_helpers();
#if defined(FGFX_WITH_NEMAP_STM32) && FGFX_WITH_NEMAP_STM32
  test_stm32_profiles();
  test_stm32_platform_glue();
  test_stm32_platform_ring_submit();
#endif
  test_register_command_stream();
  test_nemap_submit_plan_bridge();
  return 0;
}
