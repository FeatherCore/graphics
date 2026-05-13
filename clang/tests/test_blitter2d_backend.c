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

static fgfx_surface_t surface(uint32_t width, uint32_t height)
{
  fgfx_surface_t out;

  memset(&out, 0, sizeof(out));
  out.width = width;
  out.height = height;
  out.stride = width * 4u;
  out.format = FGFX_FORMAT_RGBA8888;
  return out;
}

static fgfx_caps_t blitter_caps(void)
{
  fgfx_caps_t caps;

  memset(&caps, 0, sizeof(caps));
  caps.profile_2d = true;
  caps.surface_formats = 1u << FGFX_FORMAT_RGBA8888;
  caps.texture_formats = caps.surface_formats;
  caps.blend_modes = (1u << FGFX_BLEND_REPLACE) |
                     (1u << FGFX_BLEND_SRC_OVER) |
                     (1u << FGFX_BLEND_ADD);
  caps.clip = true;
  caps.clear = true;
  caps.fill_rect = true;
  caps.blit = true;
  caps.filter_nearest = true;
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

static bool has_cmd(const fgfx_blitter2d_cmd_buffer_t *buffer,
                    fgfx_blitter2d_cmd_kind_t kind)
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

static const fgfx_blitter2d_cmd_t *find_cmd(
                                      const fgfx_blitter2d_cmd_buffer_t *buffer,
                                      fgfx_blitter2d_cmd_kind_t kind,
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

static void build_plan(const fgfx_display_list_t *list,
                       const fgfx_surface_t *target,
                       fgfx_blitter2d_backend_t *backend,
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
                               fgfx_blitter2d_backend_as_backend(backend),
                               NULL) == FGFX_OK);
}

static void test_caps_drive_native_and_fallback_passes(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(64, 64);
  fgfx_blitter2d_cmd_t storage[16];
  fgfx_blitter2d_cmd_buffer_t commands;
  fgfx_blitter2d_backend_t backend;
  fgfx_frame_plan_t plan;

  fgfx_blitter2d_cmd_buffer_init(&commands, storage,
                                 sizeof(storage) / sizeof(storage[0]));
  fgfx_blitter2d_backend_init(&backend, &commands, blitter_caps());
  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){8, 0, 8, 8},
                               rgba(0, 255, 0, 255),
                               rgba(0, 0, 255, 255),
                               false,
                               FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){16, 0, 8, 8},
                           rgba(255, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 3);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.passes->passes[1].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(plan.passes->passes[1].fallback ==
         FGFX_FALLBACK_INDEPENDENT_PRERENDER);
  assert(plan.passes->passes[2].kind == FGFX_RENDER_PASS_NATIVE);

  fgfx_display_list_clear(&list);
  assert(fgfx_dl_stroke_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                             1, rgba(255, 255, 255, 255),
                             FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_line(&list, 0, 0, 10, 4,
                      rgba(255, 0, 255, 255),
                      FGFX_BLEND_REPLACE) == FGFX_OK);
  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(plan.passes->passes[0].outcome ==
         FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK);
  assert(plan.stats.native_ops == 0);
  assert(plan.stats.soft_ops == 2);

  fgfx_display_list_deinit(&list);
}

static void test_encode_clear_fill_and_same_size_blit(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(32, 32);
  fgfx_surface_t src = surface(8, 8);
  uint8_t src_pixels[8 * 8 * 4];
  fgfx_blitter2d_cmd_t storage[16];
  fgfx_blitter2d_cmd_buffer_t commands;
  fgfx_blitter2d_backend_t backend;
  fgfx_frame_plan_t plan;
  const fgfx_blitter2d_cmd_t *cmd;

  fgfx_blitter2d_cmd_buffer_init(&commands, storage,
                                 sizeof(storage) / sizeof(storage[0]));
  fgfx_blitter2d_backend_init(&backend, &commands, blitter_caps());
  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(1, 2, 3, 255)) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 5, 6, 7},
                           rgba(9, 8, 7, 255),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &src, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){16, 16, 8, 8},
                      FGFX_FILTER_NEAREST,
                      FGFX_BLEND_SRC_OVER,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(fgfx_blitter2d_encode_plan(&backend, &list, &target, &plan) ==
         FGFX_OK);
  cmd = find_cmd(&commands, FGFX_BLITTER2D_CMD_FILL, 0);
  assert(cmd != NULL);
  assert(cmd->dst_rect.w == 32 && cmd->dst_rect.h == 32);
  assert(cmd->blend == FGFX_BLEND_REPLACE);
  cmd = find_cmd(&commands, FGFX_BLITTER2D_CMD_FILL, 1);
  assert(cmd != NULL);
  assert(cmd->dst_rect.x == 4 && cmd->dst_rect.y == 5);
  assert(cmd->blend == FGFX_BLEND_SRC_OVER);
  cmd = find_cmd(&commands, FGFX_BLITTER2D_CMD_BLIT, 2);
  assert(cmd != NULL);
  assert(cmd->src == &src);
  assert(cmd->filter == FGFX_FILTER_NEAREST);
  assert(cmd->dst_rect.x == 16 && cmd->dst_rect.w == 8);

  fgfx_display_list_deinit(&list);
}

static void test_scaled_and_bilinear_blit_fall_back_without_caps(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(32, 32);
  fgfx_surface_t src = surface(8, 8);
  uint8_t src_pixels[8 * 8 * 4];
  fgfx_blitter2d_cmd_t storage[16];
  fgfx_blitter2d_cmd_buffer_t commands;
  fgfx_blitter2d_backend_t backend;
  fgfx_frame_plan_t plan;

  fgfx_blitter2d_cmd_buffer_init(&commands, storage,
                                 sizeof(storage) / sizeof(storage[0]));
  memset(src_pixels, 0, sizeof(src_pixels));
  src.pixels = src_pixels;
  fgfx_blitter2d_backend_init(&backend, &commands, blitter_caps());
  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &src, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){0, 0, 16, 16},
                      FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &src, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){16, 0, 8, 8},
                      FGFX_FILTER_BILINEAR,
                      FGFX_BLEND_REPLACE,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  assert(fgfx_dl_blit_affine(&list, &src, (fgfx_rect_t){0, 0, 8, 8},
                             (fgfx_rect_t){0, 16, 8, 8},
                             (fgfx_transform2d_t){65536, 0, 0,
                                                  0, 65536, -1048576},
                             FGFX_FILTER_NEAREST,
                             FGFX_BLEND_REPLACE,
                             FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  build_plan(&list, &target, &backend, &plan);
  assert(plan.passes->count == 1);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(fgfx_blitter2d_encode_plan(&backend, &list, &target, &plan) ==
         FGFX_OK);
  assert(has_cmd(&commands, FGFX_BLITTER2D_CMD_SOFTWARE_HANDOFF));
  assert(!has_cmd(&commands, FGFX_BLITTER2D_CMD_BLIT));

  fgfx_display_list_deinit(&list);
}

static void test_unsupported_marker_and_overflow(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = surface(32, 32);
  fgfx_blitter2d_cmd_t storage[1];
  fgfx_blitter2d_cmd_t storage_large[4];
  fgfx_blitter2d_cmd_buffer_t commands;
  fgfx_blitter2d_backend_t backend;
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_render_pass_t pass_storage[1];

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){1, 1, 2, 2},
                           rgba(1, 1, 1, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_region_init(&dirty, NULL, 0);
  fgfx_region_init(&tiles, NULL, 0);
  fgfx_barrier_plan_init(&barriers, NULL, 0);
  fgfx_frame_plan_init(&plan, &dirty, &tiles, &barriers);
  fgfx_render_pass_plan_init(&passes, pass_storage, 1);
  fgfx_frame_plan_set_pass_plan(&plan, &passes);
  pass_storage[0] = (fgfx_render_pass_t)
  {
    FGFX_RENDER_PASS_UNSUPPORTED,
    FGFX_PLAN_OUTCOME_UNSUPPORTED,
    0, 1, {0, 0, 32, 32}, {0}, 0, 0, FGFX_FALLBACK_NONE
  };
  passes.count = 1;

  fgfx_blitter2d_cmd_buffer_init(&commands, storage_large,
                                 sizeof(storage_large) /
                                 sizeof(storage_large[0]));
  fgfx_blitter2d_backend_init(&backend, &commands, blitter_caps());
  assert(fgfx_blitter2d_encode_plan(&backend, &list, &target, &plan) ==
         FGFX_OK);
  assert(has_cmd(&commands, FGFX_BLITTER2D_CMD_UNSUPPORTED));

  fgfx_blitter2d_cmd_buffer_init(&commands, storage,
                                 sizeof(storage) / sizeof(storage[0]));
  fgfx_blitter2d_backend_init(&backend, &commands, blitter_caps());
  pass_storage[0].kind = FGFX_RENDER_PASS_NATIVE;
  pass_storage[0].outcome = FGFX_PLAN_OUTCOME_NATIVE_HARDWARE;
  pass_storage[0].op_count = 2;
  assert(fgfx_blitter2d_encode_plan(&backend, &list, &target, &plan) ==
         FGFX_ERR_OVERFLOW);
  assert(commands.overflow);
  assert(commands.count == 1);
  assert(commands.commands[0].kind == FGFX_BLITTER2D_CMD_OVERFLOW);

  fgfx_display_list_deinit(&list);
}

int main(void)
{
  test_caps_drive_native_and_fallback_passes();
  test_encode_clear_fill_and_same_size_blit();
  test_scaled_and_bilinear_blit_fall_back_without_caps();
  test_unsupported_marker_and_overflow();
  return 0;
}
