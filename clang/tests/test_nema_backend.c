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

static fgfx_caps_t nema_caps(void)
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
  caps.stroke_rect = true;
  caps.line = true;
  caps.blit = true;
  caps.blit_scale = true;
  caps.blit_affine = true;
  caps.filter_nearest = true;
  caps.filter_bilinear = true;
  caps.mask = true;
  caps.gradient = true;
  caps.command_list = true;
  return caps;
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
                       fgfx_nema_backend_t *backend,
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
                               fgfx_nema_backend_as_backend(backend),
                               NULL) == FGFX_OK);
}

static bool has_cmd(const fgfx_nema_cmd_buffer_t *buffer,
                    fgfx_nema_cmd_kind_t kind)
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

static const fgfx_nema_cmd_t *find_cmd(const fgfx_nema_cmd_buffer_t *buffer,
                                       fgfx_nema_cmd_kind_t kind,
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
  fgfx_surface_t mask = surface(8, 8, FGFX_FORMAT_A8);
  uint8_t src_pixels[8 * 8 * 4];
  fgfx_nema_cmd_t storage[32];
  fgfx_nema_cmd_buffer_t commands;
  fgfx_nema_backend_t backend;
  fgfx_frame_plan_t plan;
  const fgfx_nema_cmd_t *cmd;

  fgfx_nema_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  memset(src_pixels, 0, sizeof(src_pixels));
  src.pixels = src_pixels;
  fgfx_nema_backend_init(&backend, &commands, nema_caps());
  assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(1, 2, 3, 255)) == FGFX_OK);
  assert(fgfx_dl_stroke_rect(&list, (fgfx_rect_t){1, 2, 10, 12},
                             2, rgba(4, 5, 6, 255),
                             FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_line(&list, 0, 0, 15, 7, rgba(7, 8, 9, 255),
                      FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &src, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){16, 16, 20, 20},
                      FGFX_FILTER_BILINEAR, FGFX_BLEND_SRC_OVER,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  assert(fgfx_dl_blit_affine(&list, &src, (fgfx_rect_t){0, 0, 8, 8},
                             (fgfx_rect_t){20, 8, 12, 12},
                             (fgfx_transform2d_t){65536, 0, -1310720,
                                                  0, 65536, -524288},
                             FGFX_FILTER_NEAREST,
                             FGFX_BLEND_SRC_OVER,
                             FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){4, 4, 8, 8},
                               rgba(0, 0, 0, 255),
                               rgba(255, 255, 255, 255),
                               true, FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list, &mask, (fgfx_rect_t){0, 0, 8, 8},
                            (fgfx_rect_t){24, 24, 8, 8},
                            rgba(255, 0, 0, 255),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.stats.native_ops == 7);
  assert(fgfx_nema_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(commands.commands[0].kind == FGFX_NEMA_CMD_SET_TARGET);
  assert(has_cmd(&commands, FGFX_NEMA_CMD_SET_CLIP));
  assert(find_cmd(&commands, FGFX_NEMA_CMD_FILL, 0) != NULL);
  cmd = find_cmd(&commands, FGFX_NEMA_CMD_STROKE_RECT, 1);
  assert(cmd != NULL && cmd->thickness == 2);
  cmd = find_cmd(&commands, FGFX_NEMA_CMD_LINE, 2);
  assert(cmd != NULL && cmd->x1 == 15 && cmd->blend == FGFX_BLEND_ADD);
  cmd = find_cmd(&commands, FGFX_NEMA_CMD_BLIT, 3);
  assert(cmd != NULL && cmd->src == &src &&
         cmd->filter == FGFX_FILTER_BILINEAR);
  cmd = find_cmd(&commands, FGFX_NEMA_CMD_BLIT_AFFINE, 4);
  assert(cmd != NULL && cmd->src == &src &&
         cmd->transform.m02 == -1310720 &&
         cmd->filter == FGFX_FILTER_NEAREST);
  cmd = find_cmd(&commands, FGFX_NEMA_CMD_GRADIENT, 5);
  assert(cmd != NULL && cmd->vertical);
  cmd = find_cmd(&commands, FGFX_NEMA_CMD_MASK_BLEND, 6);
  assert(cmd != NULL && cmd->mask == &mask);

  fgfx_display_list_deinit(&list);
}

static void test_path_and_3d_fallback(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64, FGFX_FORMAT_RGBA8888);
  fgfx_nema_cmd_t storage[32];
  fgfx_nema_cmd_buffer_t commands;
  fgfx_nema_backend_t backend;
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

  fgfx_nema_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nema_backend_init(&backend, &commands, nema_caps());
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
  assert(fgfx_nema_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMA_CMD_FILL));
  assert(has_cmd(&commands, FGFX_NEMA_CMD_SOFTWARE_HANDOFF));

  fgfx_display_list_deinit(&list);
}

static void test_fallback_surface_composite_and_overflow(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(32, 32, FGFX_FORMAT_RGBA8888);
  fgfx_nema_cmd_t storage[8];
  fgfx_nema_cmd_t tiny_storage[1];
  fgfx_nema_cmd_buffer_t commands;
  fgfx_nema_backend_t backend;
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

  fgfx_nema_cmd_buffer_init(&commands, storage,
                            sizeof(storage) / sizeof(storage[0]));
  fgfx_nema_backend_init(&backend, &commands, nema_caps());
  assert(fgfx_nema_encode_plan(&backend, &list, &target, &plan) == FGFX_OK);
  assert(has_cmd(&commands, FGFX_NEMA_CMD_BARRIER));
  assert(has_cmd(&commands, FGFX_NEMA_CMD_UNSUPPORTED));
  assert(has_cmd(&commands, FGFX_NEMA_CMD_FALLBACK_SURFACE));
  assert(has_cmd(&commands, FGFX_NEMA_CMD_COMPOSITE));

  fgfx_nema_cmd_buffer_init(&commands, tiny_storage,
                            sizeof(tiny_storage) / sizeof(tiny_storage[0]));
  fgfx_nema_backend_init(&backend, &commands, nema_caps());
  assert(fgfx_nema_encode_plan(&backend, &list, &target, &plan) ==
         FGFX_ERR_OVERFLOW);
  assert(commands.overflow);
  assert(commands.commands[0].kind == FGFX_NEMA_CMD_OVERFLOW);

  fgfx_display_list_deinit(&list);
}

int main(void)
{
  test_caps_and_native_encoding();
  test_path_and_3d_fallback();
  test_fallback_surface_composite_and_overflow();
  return 0;
}
