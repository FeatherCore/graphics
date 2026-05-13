/*
 * FGFX source note / FGFX 源码说明:
 * C regression coverage for public semantics and planning invariants.
 * C 回归测试，覆盖公共语义和计划层不变量。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include <fgfx/fgfx.h>

#include <assert.h>
#include <stdio.h>
#include <string.h>

static fgfx_color_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
  fgfx_color_t color = {r, g, b, a};
  return color;
}

static fgfx_surface_t make_surface(uint32_t width, uint32_t height,
                                   uint8_t *pixels)
{
  fgfx_surface_t surface;

  memset(&surface, 0, sizeof(surface));
  surface.width = width;
  surface.height = height;
  surface.stride = width * 4u;
  surface.format = FGFX_FORMAT_RGBA8888;
  surface.pixels = pixels;
  return surface;
}

static void fill_quad_source(uint8_t *pixels)
{
  static const uint8_t pattern[4 * 4 * 4] =
    {
      255,   0,   0, 255,   0, 255,   0, 255,
        0,   0, 255, 255, 255, 255, 255, 255,
      255, 255,   0, 255,   0, 255, 255, 255,
      255,   0, 255, 255, 128, 128, 128, 255,
       64,   0,   0, 255,   0,  64,   0, 255,
        0,   0,  64, 255,  64,  64,  64, 255,
      255, 128,   0, 255,   0, 128, 255, 255,
      128,   0, 255, 255, 255, 255, 128, 255
    };

  memcpy(pixels, pattern, sizeof(pattern));
}

static fgfx_surface_t make_quad_surface(uint8_t *pixels)
{
  fill_quad_source(pixels);
  return make_surface(4, 4, pixels);
}

static fgfx_caps_t limited_caps(const fgfx_backend_t *backend)
{
  fgfx_caps_t caps;

  (void)backend;
  memset(&caps, 0, sizeof(caps));
  caps.profile_2d = true;
  caps.surface_formats = 1u << FGFX_FORMAT_RGBA8888;
  caps.texture_formats = caps.surface_formats | (1u << FGFX_FORMAT_A8);
  caps.blend_modes = (1u << FGFX_BLEND_REPLACE) |
                     (1u << FGFX_BLEND_SRC_OVER) |
                     (1u << FGFX_BLEND_ADD);
  caps.clear = true;
  caps.fill_rect = true;
  caps.line = true;
  caps.blit = true;
  caps.filter_nearest = true;
  caps.clip = true;
  caps.command_list = true;
  return caps;
}

static const fgfx_backend_t limited_backend =
{
  "limited-native",
  NULL,
  limited_caps,
  NULL,
  NULL
};

static void init_plan(fgfx_frame_plan_t *plan,
                      fgfx_region_t *dirty,
                      fgfx_region_t *tiles,
                      fgfx_barrier_plan_t *barriers,
                      fgfx_render_pass_plan_t *passes,
                      fgfx_fallback_surface_plan_t *surfaces,
                      fgfx_composite_plan_t *composites,
                      fgfx_rect_t *dirty_storage,
                      fgfx_rect_t *tile_storage,
                      fgfx_barrier_op_t *barrier_storage,
                      fgfx_render_pass_t *pass_storage,
                      fgfx_fallback_surface_t *surface_storage,
                      fgfx_composite_t *composite_storage)
{
  fgfx_region_init(dirty, dirty_storage, 8);
  fgfx_region_init(tiles, tile_storage, 16);
  fgfx_barrier_plan_init(barriers, barrier_storage, 8);
  fgfx_frame_plan_init(plan, dirty, tiles, barriers);
  fgfx_render_pass_plan_init(passes, pass_storage, 8);
  fgfx_fallback_surface_plan_init(surfaces, surface_storage, 4);
  fgfx_composite_plan_init(composites, composite_storage, 4);
  fgfx_frame_plan_set_pass_plan(plan, passes);
  fgfx_frame_plan_set_fallback_plans(plan, surfaces, composites);
}

static void build_plan(const fgfx_display_list_t *list,
                       const fgfx_surface_t *target,
                       fgfx_frame_plan_t *plan)
{
  fgfx_tile_policy_t policy = {32, 32};

  assert(fgfx_frame_plan_build(plan, list, target, &limited_backend,
                               &policy) == FGFX_OK);
}

static void render_reference_and_planned(const fgfx_display_list_t *list,
                                         fgfx_frame_plan_t *plan,
                                         fgfx_surface_t *reference,
                                         fgfx_surface_t *planned,
                                         fgfx_executor_workspace_t *workspace)
{
  fgfx_context_t ctx;

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, list, reference) == FGFX_OK);
  fgfx_context_init(&ctx);
  assert(fgfx_context_render_planned(&ctx, list, planned, plan,
                                     workspace) == FGFX_OK);
}

static void assert_same_pixels(const fgfx_surface_t *a,
                               const fgfx_surface_t *b)
{
  assert(a->width == b->width);
  assert(a->height == b->height);
  assert(a->stride == b->stride);
  assert(memcmp(a->pixels, b->pixels,
                (size_t)a->stride * a->height) == 0);
}

static void assert_pixel(const fgfx_surface_t *surface, uint32_t x,
                         uint32_t y, fgfx_color_t expected)
{
  const uint8_t *pixel;

  assert(x < surface->width);
  assert(y < surface->height);
  pixel = surface->pixels + (size_t)y * surface->stride + (size_t)x * 4u;
  assert(pixel[0] == expected.r);
  assert(pixel[1] == expected.g);
  assert(pixel[2] == expected.b);
  assert(pixel[3] == expected.a);
}

static void test_gradient_fallback_matches_soft(void)
{
  uint8_t reference_pixels[32 * 32 * 4];
  uint8_t planned_pixels[32 * 32 * 4];
  uint8_t scratch[32 * 32 * 4];
  fgfx_surface_t reference = make_surface(32, 32, reference_pixels);
  fgfx_surface_t planned = make_surface(32, 32, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 32, 32},
                           rgba(16, 16, 16, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){4, 4, 12, 12},
                               rgba(255, 0, 0, 255),
                               rgba(0, 0, 255, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){20, 20, 6, 6},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(surfaces.count == 1);
  assert(surface_storage[0].cache_hint ==
         FGFX_FALLBACK_CACHE_STATIC_COMMAND);
  assert(surface_storage[0].cache_key != 0);
  assert(surface_storage[0].cache_key_stable);
  assert(plan.stats.cacheable_fallback_count == 1);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.native_soft_emulated_passes == 2);
  assert(workspace.independent_fallback_passes == 1);
  assert(workspace.fallback_downgrades == 0);
  assert(workspace.high_watermark > 0);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_mask_fallback_matches_soft(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t mask_pixels[4 * 4];
  uint8_t scratch[16 * 16 * 4];
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_surface_t mask;
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;
  size_t i;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  for (i = 0; i < sizeof(mask_pixels); i++)
    {
      mask_pixels[i] = (uint8_t)(i * 16);
    }

  memset(&mask, 0, sizeof(mask));
  mask.width = 4;
  mask.height = 4;
  mask.stride = 4;
  mask.format = FGFX_FORMAT_A8;
  mask.pixels = mask_pixels;

  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 16, 16},
                           rgba(32, 32, 32, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list, &mask, (fgfx_rect_t){0, 0, 4, 4},
                            (fgfx_rect_t){4, 4, 4, 4},
                            rgba(255, 255, 0, 255),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(surfaces.count == 1);
  assert(surface_storage[0].cache_hint ==
         FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT);
  assert(surface_storage[0].cache_key != 0);
  assert(!surface_storage[0].cache_key_stable);
  assert(plan.stats.resource_dependent_fallback_count == 1);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.independent_fallback_passes == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_path_fallback_downgrades_but_matches_soft(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t scratch[16 * 16 * 4];
  fgfx_point_t points[3] = {{4, 4}, {12, 4}, {8, 12}};
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 16, 16},
                           rgba(8, 8, 8, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_path(&list, points, 3, rgba(255, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(surfaces.count == 1);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.fallback_downgrades == 1);
  assert(workspace.downgraded_unsafe_fallbacks == 1);
  assert(workspace.ordered_direct_passes == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_fill_path_src_over_fallback_matches_soft(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t scratch[16 * 16 * 4];
  fgfx_point_t points[3] = {{4, 4}, {12, 4}, {8, 12}};
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 16, 16},
                           rgba(16, 24, 32, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_path(&list, points, 3, rgba(255, 0, 255, 160),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(surfaces.count == 1);
  assert(surface_storage[0].cache_hint ==
         FGFX_FALLBACK_CACHE_STATIC_COMMAND);
  assert(surface_storage[0].cache_key != 0);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.independent_fallback_passes == 1);
  assert(workspace.executed_path_fallbacks == 1);
  assert(workspace.fallback_downgrades == 0);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_stateful_fill_path_is_ordered_direct(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t scratch[16 * 16 * 4];
  fgfx_point_t points[3] = {{2, 2}, {10, 2}, {6, 10}};
  fgfx_transform2d_t transform =
    {
      65536, 0, 2 * 65536,
      0, 65536, 1 * 65536
    };
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);

  assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 16, 16},
                           rgba(8, 12, 16, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_push_state(&list) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){3, 3, 10, 10}) ==
         FGFX_OK);
  assert(fgfx_dl_set_opacity(&list, 128) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_fill_path(&list, points, 3, rgba(255, 0, 0, 255),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(surfaces.count == 0);
  assert(plan.stats.fallback_independent == 0);
  assert(plan.stats.fallback_ordered_direct == 1);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.independent_fallback_passes == 0);
  assert(workspace.ordered_direct_passes == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_stateful_bounded_fallbacks_are_ordered_direct(void)
{
  uint8_t reference_pixels[24 * 24 * 4];
  uint8_t planned_pixels[24 * 24 * 4];
  uint8_t src_pixels[4 * 4 * 4];
  uint8_t mask_pixels[4 * 4] =
    {
      255, 196,  96,   0,
      196, 255, 128,  32,
       96, 128, 255, 196,
        0,  32, 196, 255
    };
  uint8_t scratch[24 * 24 * 4];
  fgfx_surface_t reference = make_surface(24, 24, reference_pixels);
  fgfx_surface_t planned = make_surface(24, 24, planned_pixels);
  fgfx_surface_t src = make_quad_surface(src_pixels);
  fgfx_surface_t mask;
  fgfx_transform2d_t state_transform =
    {
      65536, 0, 1 * 65536,
      0, 65536, 1 * 65536
    };
  fgfx_transform2d_t affine_transform =
    {
      65536, 0, -6 * 65536,
      0, 65536, -12 * 65536
    };
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  memset(&mask, 0, sizeof(mask));
  mask.width = 4;
  mask.height = 4;
  mask.stride = 4;
  mask.format = FGFX_FORMAT_A8;
  mask.pixels = mask_pixels;

  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 12) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 24, 24},
                           rgba(8, 12, 16, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_push_state(&list) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){2, 2, 18, 18}) ==
         FGFX_OK);
  assert(fgfx_dl_set_opacity(&list, 176) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, state_transform) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){3, 3, 8, 6},
                               rgba(255, 32, 16, 255),
                               rgba(16, 32, 255, 255), true,
                               FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list, &mask, (fgfx_rect_t){0, 0, 4, 4},
                            (fgfx_rect_t){10, 4, 8, 8},
                            rgba(40, 220, 120, 192),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_blit_affine(&list, &src, (fgfx_rect_t){0, 0, 4, 4},
                             (fgfx_rect_t){6, 12, 8, 8},
                             affine_transform, FGFX_FILTER_NEAREST,
                             FGFX_BLEND_ADD, FGFX_ALPHA_STRAIGHT) ==
         FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(surfaces.count == 0);
  assert(composites.count == 0);
  assert(plan.stats.fallback_independent == 0);
  assert(plan.stats.fallback_ordered_direct == 1);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.independent_fallback_passes == 0);
  assert(workspace.ordered_direct_passes == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_stroke_path_add_fallback_matches_soft(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t scratch[16 * 16 * 4];
  fgfx_point_t points[4] = {{3, 3}, {12, 3}, {12, 12}, {3, 12}};
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 16, 16},
                           rgba(4, 8, 12, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_stroke_path(&list, points, 4, true,
                             rgba(32, 64, 128, 96),
                             FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(surfaces.count == 1);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.independent_fallback_passes == 1);
  assert(workspace.executed_path_fallbacks == 1);
  assert(workspace.fallback_downgrades == 0);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_affine_fallback_matches_soft(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t src_pixels[4 * 4 * 4];
  uint8_t scratch[16 * 16 * 4];
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_surface_t src = make_quad_surface(src_pixels);
  fgfx_transform2d_t transform =
    {
      65536, 0, -262144,
      0, 65536, -262144
    };
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 16, 16},
                           rgba(8, 12, 16, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_blit_affine(&list, &src, (fgfx_rect_t){0, 0, 4, 4},
                             (fgfx_rect_t){4, 4, 4, 4}, transform,
                             FGFX_FILTER_NEAREST, FGFX_BLEND_SRC_OVER,
                             FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(surfaces.count == 1);
  assert(composites.count == 1);
  assert(surface_storage[0].cache_hint ==
         FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT);
  assert(surface_storage[0].cache_key != 0);
  assert(!surface_storage[0].cache_key_stable);
  assert(plan.stats.resource_dependent_fallback_count == 1);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.independent_fallback_passes == 1);
  assert(workspace.fallback_downgrades == 0);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_affine_replace_fallback_downgrades(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t src_pixels[4 * 4 * 4];
  uint8_t scratch[16 * 16 * 4];
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_surface_t src = make_quad_surface(src_pixels);
  fgfx_transform2d_t transform =
    {
      65536, 0, -262144,
      0, 65536, -262144
    };
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit_affine(&list, &src, (fgfx_rect_t){0, 0, 4, 4},
                             (fgfx_rect_t){4, 4, 4, 4}, transform,
                             FGFX_FILTER_NEAREST, FGFX_BLEND_REPLACE,
                             FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(passes.count == 1);
  assert(pass_storage[0].fallback == FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE);
  assert(surfaces.count == 0);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.independent_fallback_passes == 0);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_scratch_shortage_downgrades(void)
{
  uint8_t reference_pixels[32 * 32 * 4];
  uint8_t planned_pixels[32 * 32 * 4];
  uint8_t scratch[8];
  fgfx_surface_t reference = make_surface(32, 32, reference_pixels);
  fgfx_surface_t planned = make_surface(32, 32, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){4, 4, 12, 12},
                               rgba(255, 0, 0, 255),
                               rgba(0, 0, 255, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.independent_fallback_passes == 0);
  assert(workspace.fallback_downgrades == 1);
  assert(workspace.scratch_downgrades == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_affine_scratch_shortage_downgrades(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t src_pixels[4 * 4 * 4];
  uint8_t scratch[8];
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_surface_t src = make_quad_surface(src_pixels);
  fgfx_transform2d_t transform =
    {
      65536, 0, -262144,
      0, 65536, -262144
    };
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit_affine(&list, &src, (fgfx_rect_t){0, 0, 4, 4},
                             (fgfx_rect_t){4, 4, 4, 4}, transform,
                             FGFX_FILTER_NEAREST, FGFX_BLEND_SRC_OVER,
                             FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.independent_fallback_passes == 0);
  assert(workspace.fallback_downgrades == 1);
  assert(workspace.scratch_downgrades == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_path_point_scratch_shortage_downgrades(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t scratch[330];
  fgfx_point_t points[3] = {{4, 4}, {12, 4}, {8, 12}};
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_path(&list, points, 3, rgba(255, 0, 255, 160),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);

  assert(workspace.independent_fallback_passes == 0);
  assert(workspace.fallback_downgrades == 1);
  assert(workspace.scratch_downgrades == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_gradient_fallback_cache_hit_with_tiny_scratch(void)
{
  uint8_t reference_pixels[32 * 32 * 4];
  uint8_t first_pixels[32 * 32 * 4];
  uint8_t second_pixels[32 * 32 * 4];
  uint8_t scratch[32 * 32 * 4];
  uint8_t cache_pixels[32 * 32 * 4];
  fgfx_fallback_cache_entry_t cache_entries[2];
  fgfx_fallback_cache_t cache;
  fgfx_surface_t reference = make_surface(32, 32, reference_pixels);
  fgfx_surface_t first = make_surface(32, 32, first_pixels);
  fgfx_surface_t second = make_surface(32, 32, second_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(first_pixels, 0, sizeof(first_pixels));
  memset(second_pixels, 0, sizeof(second_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){4, 4, 12, 12},
                               rgba(255, 0, 0, 255),
                               rgba(0, 0, 255, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
  build_plan(&list, &first, &plan);

  fgfx_fallback_cache_init(&cache, cache_entries, 2, cache_pixels,
                           sizeof(cache_pixels));
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &first,
                               &workspace);
  assert(workspace.cache_misses == 1);
  assert(workspace.cache_stores == 1);
  assert(workspace.cache_hits == 0);
  assert(workspace.cache_bytes_used > 0);
  assert_same_pixels(&reference, &first);

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(second_pixels, 0, sizeof(second_pixels));
  fgfx_executor_workspace_init(&workspace, NULL, 0);
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &second,
                               &workspace);
  assert(workspace.cache_hits == 1);
  assert(workspace.cache_misses == 0);
  assert(workspace.fallback_downgrades == 0);
  assert_same_pixels(&reference, &second);

  fgfx_display_list_deinit(&list);
}

static void test_path_fallback_cache_hit(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t first_pixels[16 * 16 * 4];
  uint8_t second_pixels[16 * 16 * 4];
  uint8_t scratch[16 * 16 * 4];
  uint8_t cache_pixels[16 * 16 * 4];
  fgfx_point_t points[3] = {{4, 4}, {12, 4}, {8, 12}};
  fgfx_fallback_cache_entry_t cache_entries[2];
  fgfx_fallback_cache_t cache;
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t first = make_surface(16, 16, first_pixels);
  fgfx_surface_t second = make_surface(16, 16, second_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(first_pixels, 0, sizeof(first_pixels));
  memset(second_pixels, 0, sizeof(second_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_path(&list, points, 3, rgba(255, 0, 255, 160),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &first, &plan);

  fgfx_fallback_cache_init(&cache, cache_entries, 2, cache_pixels,
                           sizeof(cache_pixels));
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &first,
                               &workspace);
  assert(workspace.cache_misses == 1);
  assert(workspace.cache_stores == 1);
  assert(workspace.executed_path_fallbacks == 1);
  assert_same_pixels(&reference, &first);

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(second_pixels, 0, sizeof(second_pixels));
  fgfx_executor_workspace_init(&workspace, NULL, 0);
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &second,
                               &workspace);
  assert(workspace.cache_hits == 1);
  assert(workspace.scratch_downgrades == 0);
  assert_same_pixels(&reference, &second);

  fgfx_display_list_deinit(&list);
}

static void test_affine_fallback_uses_cache_with_resource_identity(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t first_pixels[16 * 16 * 4];
  uint8_t second_pixels[16 * 16 * 4];
  uint8_t third_pixels[16 * 16 * 4];
  uint8_t src_pixels[4 * 4 * 4];
  uint8_t scratch[16 * 16 * 4];
  uint8_t cache_pixels[16 * 16 * 4 * 2];
  fgfx_fallback_cache_entry_t cache_entries[2];
  fgfx_fallback_cache_t cache;
  fgfx_resource_entry_t resource_entries[1];
  fgfx_resource_registry_t registry;
  fgfx_resource_entry_t *entry;
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t first = make_surface(16, 16, first_pixels);
  fgfx_surface_t second = make_surface(16, 16, second_pixels);
  fgfx_surface_t third = make_surface(16, 16, third_pixels);
  fgfx_surface_t src = make_quad_surface(src_pixels);
  fgfx_transform2d_t transform =
    {
      65536, 0, -262144,
      0, 65536, -262144
    };
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(first_pixels, 0, sizeof(first_pixels));
  memset(second_pixels, 0, sizeof(second_pixels));
  memset(third_pixels, 0, sizeof(third_pixels));
  fgfx_resource_registry_init(&registry, resource_entries, 1);
  assert(fgfx_resource_registry_register_surface(&registry, &src,
                                                 FGFX_RESOURCE_IMAGE,
                                                 0) == FGFX_OK);
  assert(src.resource_id != 0);

  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit_affine(&list, &src, (fgfx_rect_t){0, 0, 4, 4},
                             (fgfx_rect_t){4, 4, 4, 4}, transform,
                             FGFX_FILTER_NEAREST, FGFX_BLEND_SRC_OVER,
                             FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  build_plan(&list, &first, &plan);
  assert(surfaces.count == 1);
  assert(surface_storage[0].cache_hint ==
         FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT);
  assert(surface_storage[0].cache_key_stable);
  assert(plan.stats.cacheable_fallback_count == 1);
  assert(plan.stats.resource_dependent_fallback_count == 1);

  fgfx_fallback_cache_init(&cache, cache_entries, 2, cache_pixels,
                           sizeof(cache_pixels));
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &first,
                               &workspace);
  assert(workspace.cache_misses == 1);
  assert(workspace.cache_stores == 1);
  assert(workspace.cache_hits == 0);
  assert_same_pixels(&reference, &first);

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(second_pixels, 0, sizeof(second_pixels));
  fgfx_executor_workspace_init(&workspace, NULL, 0);
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &second,
                               &workspace);
  assert(workspace.cache_hits == 1);
  assert(workspace.cache_misses == 0);
  assert(workspace.cache_stores == 0);
  assert_same_pixels(&reference, &second);

  assert(fgfx_resource_registry_bump(&registry, src.resource_id,
                                     NULL) == FGFX_OK);
  entry = fgfx_resource_registry_find(&registry, src.resource_id);
  assert(entry != NULL);
  fgfx_surface_attach_resource(&src, entry);
  fgfx_display_list_clear(&list);
  assert(fgfx_dl_blit_affine(&list, &src, (fgfx_rect_t){0, 0, 4, 4},
                             (fgfx_rect_t){4, 4, 4, 4}, transform,
                             FGFX_FILTER_NEAREST, FGFX_BLEND_SRC_OVER,
                             FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  build_plan(&list, &third, &plan);
  memset(reference_pixels, 0, sizeof(reference_pixels));
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &third,
                               &workspace);
  assert(workspace.cache_hits == 0);
  assert(workspace.cache_misses == 1);
  assert(workspace.cache_stores == 1);
  assert_same_pixels(&reference, &third);

  fgfx_display_list_deinit(&list);
}

static void test_mask_fallback_does_not_use_cache(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t mask_pixels[4 * 4];
  uint8_t scratch[16 * 16 * 4];
  uint8_t cache_pixels[16 * 16 * 4];
  fgfx_fallback_cache_entry_t cache_entries[2];
  fgfx_fallback_cache_t cache;
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_surface_t mask;
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;
  size_t i;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  for (i = 0; i < sizeof(mask_pixels); i++)
    {
      mask_pixels[i] = (uint8_t)(i * 16);
    }

  memset(&mask, 0, sizeof(mask));
  mask.width = 4;
  mask.height = 4;
  mask.stride = 4;
  mask.format = FGFX_FORMAT_A8;
  mask.pixels = mask_pixels;

  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list, &mask, (fgfx_rect_t){0, 0, 4, 4},
                            (fgfx_rect_t){4, 4, 4, 4},
                            rgba(255, 255, 0, 255),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &planned, &plan);

  fgfx_fallback_cache_init(&cache, cache_entries, 2, cache_pixels,
                           sizeof(cache_pixels));
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);
  assert(workspace.cache_hits == 0);
  assert(workspace.cache_misses == 0);
  assert(workspace.cache_stores == 0);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_mask_fallback_uses_cache_with_resource_identity(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t first_pixels[16 * 16 * 4];
  uint8_t second_pixels[16 * 16 * 4];
  uint8_t third_pixels[16 * 16 * 4];
  uint8_t fourth_pixels[16 * 16 * 4];
  uint8_t mask_pixels[4 * 4];
  uint8_t scratch[16 * 16 * 4];
  uint8_t cache_pixels[16 * 16 * 4 * 2];
  fgfx_fallback_cache_entry_t cache_entries[2];
  fgfx_fallback_cache_t cache;
  fgfx_resource_entry_t resource_entries[1];
  fgfx_resource_registry_t registry;
  fgfx_resource_entry_t *entry;
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t first = make_surface(16, 16, first_pixels);
  fgfx_surface_t second = make_surface(16, 16, second_pixels);
  fgfx_surface_t third = make_surface(16, 16, third_pixels);
  fgfx_surface_t fourth = make_surface(16, 16, fourth_pixels);
  fgfx_surface_t mask;
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;
  size_t i;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(first_pixels, 0, sizeof(first_pixels));
  memset(second_pixels, 0, sizeof(second_pixels));
  memset(third_pixels, 0, sizeof(third_pixels));
  memset(fourth_pixels, 0, sizeof(fourth_pixels));
  for (i = 0; i < sizeof(mask_pixels); i++)
    {
      mask_pixels[i] = (uint8_t)(i * 16);
    }

  memset(&mask, 0, sizeof(mask));
  mask.width = 4;
  mask.height = 4;
  mask.stride = 4;
  mask.format = FGFX_FORMAT_A8;
  mask.pixels = mask_pixels;
  fgfx_resource_registry_init(&registry, resource_entries, 1);
  assert(fgfx_resource_registry_register_surface(&registry, &mask,
                                                 FGFX_RESOURCE_MASK,
                                                 0) == FGFX_OK);
  assert(mask.resource_id != 0);

  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list, &mask, (fgfx_rect_t){0, 0, 4, 4},
                            (fgfx_rect_t){4, 4, 4, 4},
                            rgba(255, 255, 0, 255),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);
  build_plan(&list, &first, &plan);
  assert(surfaces.count == 1);
  assert(surface_storage[0].cache_hint ==
         FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT);
  assert(surface_storage[0].cache_key_stable);
  assert(plan.stats.cacheable_fallback_count == 1);
  assert(plan.stats.resource_dependent_fallback_count == 1);

  fgfx_fallback_cache_init(&cache, cache_entries, 2, cache_pixels,
                           sizeof(cache_pixels));
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &first,
                               &workspace);
  assert(workspace.cache_misses == 1);
  assert(workspace.cache_stores == 1);
  assert(workspace.cache_hits == 0);
  assert_same_pixels(&reference, &first);

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(second_pixels, 0, sizeof(second_pixels));
  fgfx_executor_workspace_init(&workspace, NULL, 0);
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &second,
                               &workspace);
  assert(workspace.cache_hits == 1);
  assert(workspace.cache_misses == 0);
  assert(workspace.cache_stores == 0);
  assert_same_pixels(&reference, &second);

  assert(fgfx_resource_registry_bump(&registry, mask.resource_id,
                                     NULL) == FGFX_OK);
  entry = fgfx_resource_registry_find(&registry, mask.resource_id);
  assert(entry != NULL);
  fgfx_surface_attach_resource(&mask, entry);
  build_plan(&list, &third, &plan);
  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(third_pixels, 0, sizeof(third_pixels));
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &third,
                               &workspace);
  assert(workspace.cache_hits == 0);
  assert(workspace.cache_misses == 1);
  assert(workspace.cache_stores == 1);
  assert_same_pixels(&reference, &third);

  fgfx_fallback_cache_invalidate_resource(&cache, mask.resource_id);
  build_plan(&list, &fourth, &plan);
  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(fourth_pixels, 0, sizeof(fourth_pixels));
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &fourth,
                               &workspace);
  assert(workspace.cache_hits == 0);
  assert(workspace.cache_misses == 1);
  assert(workspace.cache_stores == 1);
  assert_same_pixels(&reference, &fourth);

  fgfx_display_list_deinit(&list);
}

static void test_cache_store_failure_keeps_pixels_correct(void)
{
  uint8_t reference_pixels[32 * 32 * 4];
  uint8_t planned_pixels[32 * 32 * 4];
  uint8_t scratch[32 * 32 * 4];
  uint8_t cache_pixels[8];
  fgfx_fallback_cache_entry_t cache_entries[1];
  fgfx_fallback_cache_t cache;
  fgfx_surface_t reference = make_surface(32, 32, reference_pixels);
  fgfx_surface_t planned = make_surface(32, 32, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){4, 4, 12, 12},
                               rgba(255, 0, 0, 255),
                               rgba(0, 0, 255, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
  build_plan(&list, &planned, &plan);

  fgfx_fallback_cache_init(&cache, cache_entries, 1, cache_pixels,
                           sizeof(cache_pixels));
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);
  assert(workspace.cache_misses == 1);
  assert(workspace.cache_stores == 0);
  assert(workspace.cache_store_failures == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_cache_policy_budget_reject_keeps_pixels_correct(void)
{
  uint8_t reference_pixels[32 * 32 * 4];
  uint8_t planned_pixels[32 * 32 * 4];
  uint8_t scratch[32 * 32 * 4];
  uint8_t cache_pixels[4096];
  fgfx_fallback_cache_entry_t cache_entries[2];
  fgfx_fallback_cache_t cache;
  fgfx_cache_policy_t policy =
    {
      FGFX_CACHE_CLASS_FALLBACK_SURFACE,
      FGFX_CACHE_PRIORITY_NORMAL,
      8,
      2,
      true,
      true
    };
  fgfx_surface_t reference = make_surface(32, 32, reference_pixels);
  fgfx_surface_t planned = make_surface(32, 32, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){4, 4, 12, 12},
                               rgba(255, 0, 0, 255),
                               rgba(0, 0, 255, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
  build_plan(&list, &planned, &plan);

  fgfx_fallback_cache_init(&cache, cache_entries, 2, cache_pixels,
                           sizeof(cache_pixels));
  fgfx_fallback_cache_set_policy(&cache, &policy);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);
  assert(workspace.cache_misses == 1);
  assert(workspace.cache_stores == 0);
  assert(workspace.cache_store_failures == 1);
  assert(workspace.cache_policy_budget_failures == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_cache_policy_class_mismatch_keeps_default_behavior(void)
{
  uint8_t reference_pixels[32 * 32 * 4];
  uint8_t planned_pixels[32 * 32 * 4];
  uint8_t scratch[32 * 32 * 4];
  uint8_t cache_pixels[4096];
  fgfx_fallback_cache_entry_t cache_entries[2];
  fgfx_fallback_cache_t cache;
  fgfx_cache_policy_t policy =
    {
      FGFX_CACHE_CLASS_MASK,
      FGFX_CACHE_PRIORITY_NORMAL,
      8,
      1,
      false,
      true
    };
  fgfx_surface_t reference = make_surface(32, 32, reference_pixels);
  fgfx_surface_t planned = make_surface(32, 32, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){4, 4, 12, 12},
                               rgba(255, 0, 0, 255),
                               rgba(0, 0, 255, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
  build_plan(&list, &planned, &plan);

  fgfx_fallback_cache_init(&cache, cache_entries, 2, cache_pixels,
                           sizeof(cache_pixels));
  fgfx_fallback_cache_set_policy(&cache, &policy);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);
  assert(workspace.cache_misses == 1);
  assert(workspace.cache_stores == 1);
  assert(workspace.cache_store_failures == 0);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_cache_policy_lru_eviction_and_pinned_protection(void)
{
  uint8_t reference_pixels[32 * 32 * 4];
  uint8_t planned_pixels[32 * 32 * 4];
  uint8_t scratch[32 * 32 * 4];
  uint8_t cache_pixels[4096];
  fgfx_fallback_cache_entry_t cache_entries[1];
  fgfx_fallback_cache_t cache;
  fgfx_cache_policy_t policy =
    {
      FGFX_CACHE_CLASS_FALLBACK_SURFACE,
      FGFX_CACHE_PRIORITY_NORMAL,
      4096,
      1,
      true,
      true
    };
  fgfx_surface_t reference = make_surface(32, 32, reference_pixels);
  fgfx_surface_t planned = make_surface(32, 32, planned_pixels);
  fgfx_display_list_t list_a;
  fgfx_display_list_t list_b;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  fgfx_fallback_cache_init(&cache, cache_entries, 1, cache_pixels,
                           sizeof(cache_pixels));
  fgfx_fallback_cache_set_policy(&cache, &policy);

  assert(fgfx_display_list_init(&list_a, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list_a, (fgfx_rect_t){4, 4, 12, 12},
                               rgba(255, 0, 0, 255),
                               rgba(0, 0, 255, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_display_list_init(&list_b, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list_b, (fgfx_rect_t){4, 4, 12, 12},
                               rgba(0, 255, 0, 255),
                               rgba(0, 0, 255, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  build_plan(&list_a, &planned, &plan);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list_a, &plan, &reference, &planned,
                               &workspace);
  assert(workspace.cache_stores == 1);

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  build_plan(&list_b, &planned, &plan);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list_b, &plan, &reference, &planned,
                               &workspace);
  assert(workspace.cache_stores == 1);
  assert(workspace.cache_evictions == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_fallback_cache_clear(&cache);
  policy.default_priority = FGFX_CACHE_PRIORITY_PINNED;
  fgfx_fallback_cache_set_policy(&cache, &policy);
  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  build_plan(&list_a, &planned, &plan);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list_a, &plan, &reference, &planned,
                               &workspace);
  assert(workspace.cache_stores == 1);

  policy.default_priority = FGFX_CACHE_PRIORITY_NORMAL;
  fgfx_fallback_cache_set_policy(&cache, &policy);
  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  build_plan(&list_b, &planned, &plan);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_executor_workspace_set_cache(&workspace, &cache);
  render_reference_and_planned(&list_b, &plan, &reference, &planned,
                               &workspace);
  assert(workspace.cache_stores == 0);
  assert(workspace.cache_store_failures == 1);
  assert(workspace.cache_policy_pinned_skips == 1);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list_a);
  fgfx_display_list_deinit(&list_b);
}

static void test_unsupported_pass_fails(void)
{
  uint8_t pixels[8 * 8 * 4];
  fgfx_surface_t target = make_surface(8, 8, pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[2];
  fgfx_rect_t tile_storage[2];
  fgfx_barrier_op_t barrier_storage[2];
  fgfx_render_pass_t pass_storage[1];
  fgfx_fallback_surface_t surface_storage[1];
  fgfx_composite_t composite_storage[1];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_context_t ctx;
  fgfx_executor_workspace_t workspace;

  memset(pixels, 0, sizeof(pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_plan(&list, &target, &plan);

  passes.passes[0].kind = FGFX_RENDER_PASS_UNSUPPORTED;
  fgfx_context_init(&ctx);
  fgfx_executor_workspace_init(&workspace, NULL, 0);
  assert(fgfx_context_render_planned(&ctx, &list, &target, &plan,
                                     &workspace) == FGFX_ERR_UNSUPPORTED);
  assert(workspace.unsupported_passes == 1);

  fgfx_display_list_deinit(&list);
}

static void test_layer_planned_requires_workspace(void)
{
  uint8_t pixels[16 * 16 * 4];
  fgfx_surface_t target = make_surface(16, 16, pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_context_t ctx;
  fgfx_executor_workspace_t workspace;

  memset(pixels, 0, sizeof(pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){4, 4, 8, 8},
                             128, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 4, 8, 8},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);
  build_plan(&list, &target, &plan);
  assert(plan.stats.layer_pass_count == 1);
  assert(plan.stats.layer_fallback_count == 1);

  fgfx_context_init(&ctx);
  fgfx_executor_workspace_init(&workspace, NULL, 0);
  assert(fgfx_context_render_planned(&ctx, &list, &target, &plan,
                                     &workspace) == FGFX_ERR_NOMEM);

  fgfx_display_list_deinit(&list);
}

static void test_layer_planned_matches_soft_workspace(void)
{
  uint8_t reference_pixels[16 * 16 * 4];
  uint8_t planned_pixels[16 * 16 * 4];
  uint8_t reference_layer_pixels[16 * 16 * 4 * 2];
  uint8_t planned_layer_pixels[16 * 16 * 4 * 2];
  uint8_t scratch[16 * 16 * 4];
  fgfx_surface_t reference = make_surface(16, 16, reference_pixels);
  fgfx_surface_t planned = make_surface(16, 16, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_context_t ctx;
  fgfx_executor_workspace_t workspace;
  fgfx_layer_workspace_t reference_layer;
  fgfx_layer_workspace_t planned_layer;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(20, 30, 40, 255)) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){4, 4, 8, 8},
                             192, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 4, 8, 8},
                           rgba(0, 200, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){6, 6, 4, 4},
                             128, FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){6, 6, 4, 4},
                           rgba(100, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);
  build_plan(&list, &planned, &plan);

  fgfx_context_init(&ctx);
  fgfx_layer_workspace_init(&reference_layer, reference_layer_pixels,
                            sizeof(reference_layer_pixels));
  assert(fgfx_context_render_with_workspace(&ctx, &list, &reference,
                                            &reference_layer) == FGFX_OK);

  fgfx_context_init(&ctx);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_layer_workspace_init(&planned_layer, planned_layer_pixels,
                            sizeof(planned_layer_pixels));
  fgfx_executor_workspace_set_layer_workspace(&workspace, &planned_layer);
  assert(fgfx_context_render_planned(&ctx, &list, &planned, &plan,
                                     &workspace) == FGFX_OK);
  assert(workspace.layer_passes == 2);
  assert(workspace.layer_fallback_passes == 2);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_state_prefixed_layer_planned_matches_soft_workspace(void)
{
  uint8_t reference_pixels[32 * 32 * 4];
  uint8_t planned_pixels[32 * 32 * 4];
  uint8_t reference_layer_pixels[32 * 32 * 4 * 2];
  uint8_t planned_layer_pixels[32 * 32 * 4 * 2];
  fgfx_surface_t reference = make_surface(32, 32, reference_pixels);
  fgfx_surface_t planned = make_surface(32, 32, planned_pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_context_t ctx;
  fgfx_executor_workspace_t workspace;
  fgfx_layer_workspace_t reference_layer;
  fgfx_layer_workspace_t planned_layer;
  fgfx_transform2d_t transform =
    {
      65536, 0, 4 * 65536,
      0, 65536, 2 * 65536
    };

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 10) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 32, 32},
                           rgba(30, 30, 40, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_push_state(&list) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){8, 6, 8, 8}) ==
         FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){4, 4, 8, 8},
                             255, FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 4, 8, 8},
                           rgba(200, 80, 20, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_OK);
  build_plan(&list, &planned, &plan);

  fgfx_context_init(&ctx);
  fgfx_layer_workspace_init(&reference_layer, reference_layer_pixels,
                            sizeof(reference_layer_pixels));
  assert(fgfx_context_render_with_workspace(&ctx, &list, &reference,
                                            &reference_layer) == FGFX_OK);

  fgfx_context_init(&ctx);
  fgfx_executor_workspace_init(&workspace, NULL, 0);
  fgfx_layer_workspace_init(&planned_layer, planned_layer_pixels,
                            sizeof(planned_layer_pixels));
  fgfx_executor_workspace_set_layer_workspace(&workspace, &planned_layer);
  assert(fgfx_context_render_planned(&ctx, &list, &planned, &plan,
                                     &workspace) == FGFX_OK);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_shape_fallback_is_ordered_direct(void)
{
  uint8_t reference_pixels[32 * 32 * 4];
  uint8_t planned_pixels[32 * 32 * 4];
  uint8_t scratch[32 * 32 * 4];
  fgfx_surface_t reference = make_surface(32, 32, reference_pixels);
  fgfx_surface_t planned = make_surface(32, 32, planned_pixels);
  fgfx_display_list_t list;
  fgfx_corner_radii_t radii = {1, 5, 3, 6};
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
  assert(fgfx_dl_fill_rounded_rect(&list, (fgfx_rect_t){3, 3, 12, 10},
                                   4, rgba(220, 50, 30, 255),
                                   FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rounded_rect_radii(&list,
                                         (fgfx_rect_t){16, 3, 12, 10},
                                         radii, rgba(40, 180, 90, 255),
                                         FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect(&list, (fgfx_rect_t){4, 18, 10, 8},
                                     3, 2, rgba(40, 120, 240, 255),
                                     FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_ellipse(&list, (fgfx_rect_t){18, 17, 10, 8},
                              rgba(240, 180, 30, 220),
                              FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse(&list, (fgfx_rect_t){7, 8, 16, 14},
                                2, rgba(200, 40, 200, 255),
                                FGFX_BLEND_ADD) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(plan.stats.fallback_independent == 0);
  assert(plan.stats.fallback_ordered_direct == 1);
  assert(surfaces.count == 0);
  assert(composites.count == 0);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);
  assert(workspace.independent_fallback_passes == 0);
  assert(workspace.ordered_direct_passes == 1);
  assert(workspace.cache_hits == 0);
  assert(workspace.cache_misses == 0);
  assert(workspace.cache_stores == 0);
  assert(workspace.scratch_downgrades == 0);
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_styled_shape_state_restore_is_ordered_direct(void)
{
  uint8_t reference_pixels[32 * 24 * 4];
  uint8_t planned_pixels[32 * 24 * 4];
  uint8_t scratch[32 * 24 * 4];
  fgfx_surface_t reference = make_surface(32, 24, reference_pixels);
  fgfx_surface_t planned = make_surface(32, 24, planned_pixels);
  fgfx_display_list_t list;
  fgfx_stroke_style_t style =
    {
      3, FGFX_STROKE_CAP_ROUND, FGFX_STROKE_JOIN_ROUND, 4,
      {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0u, 0
    };
  fgfx_corner_radii_t radii = {2, 5, 4, 1};
  fgfx_transform2d_t transform =
    {
      65536, 0, 2 * 65536,
      0, 65536, 1 * 65536
    };
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_executor_workspace_t workspace;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 10) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(7, 9, 13, 255)) == FGFX_OK);
  assert(fgfx_dl_push_state(&list) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){4, 3, 22, 16}) ==
         FGFX_OK);
  assert(fgfx_dl_set_opacity(&list, 176) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_stroke_rounded_rect_radii(&list,
                                           (fgfx_rect_t){5, 4, 12, 8},
                                           radii, &style,
                                           rgba(80, 160, 255, 255),
                                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse_styled(&list,
                                       (fgfx_rect_t){14, 8, 10, 6},
                                       &style,
                                       rgba(255, 220, 40, 255),
                                       FGFX_BLEND_ADD) == FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(30, 60, 220, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  build_plan(&list, &planned, &plan);
  assert(plan.stats.fallback_independent == 0);
  assert(plan.stats.fallback_ordered_direct == 1);
  assert(surfaces.count == 0);
  assert(composites.count == 0);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  render_reference_and_planned(&list, &plan, &reference, &planned,
                               &workspace);
  assert(workspace.independent_fallback_passes == 0);
  assert(workspace.ordered_direct_passes == 1);
  assert(workspace.cache_hits == 0);
  assert(workspace.cache_misses == 0);
  assert(workspace.cache_stores == 0);
  assert_pixel(&planned, 1, 1, rgba(30, 60, 220, 255));
  assert_pixel(&planned, 30, 22, rgba(7, 9, 13, 255));
  assert_same_pixels(&reference, &planned);

  fgfx_display_list_deinit(&list);
}

static void test_shape_layer_matches_soft_workspace_and_shortage_fails(void)
{
  uint8_t reference_pixels[32 * 24 * 4];
  uint8_t planned_pixels[32 * 24 * 4];
  uint8_t reference_layer_pixels[32 * 24 * 4 * 2];
  uint8_t planned_layer_pixels[32 * 24 * 4 * 2];
  uint8_t tiny_layer_pixels[8];
  uint8_t scratch[32 * 24 * 4];
  fgfx_surface_t reference = make_surface(32, 24, reference_pixels);
  fgfx_surface_t planned = make_surface(32, 24, planned_pixels);
  fgfx_display_list_t list;
  fgfx_stroke_style_t style =
    {
      3, FGFX_STROKE_CAP_ROUND, FGFX_STROKE_JOIN_ROUND, 4,
      {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 0u, 0
    };
  fgfx_corner_radii_t radii = {2, 4, 3, 5};
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_context_t ctx;
  fgfx_executor_workspace_t workspace;
  fgfx_layer_workspace_t reference_layer;
  fgfx_layer_workspace_t planned_layer;
  fgfx_layer_workspace_t tiny_layer;

  memset(reference_pixels, 0, sizeof(reference_pixels));
  memset(planned_pixels, 0, sizeof(planned_pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(12, 14, 20, 255)) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){4, 3, 22, 16},
                             192, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_rounded_rect_radii(&list,
                                         (fgfx_rect_t){6, 5, 10, 8},
                                         radii, rgba(220, 70, 80, 255),
                                         FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse_styled(&list,
                                       (fgfx_rect_t){15, 8, 10, 6},
                                       &style,
                                       rgba(60, 210, 240, 255),
                                       FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);
  build_plan(&list, &planned, &plan);
  assert(plan.stats.layer_pass_count == 1);
  assert(plan.stats.layer_fallback_count == 1);
  assert(plan.stats.fallback_independent == 0);
  assert(surfaces.count == 0);

  fgfx_context_init(&ctx);
  fgfx_layer_workspace_init(&reference_layer, reference_layer_pixels,
                            sizeof(reference_layer_pixels));
  assert(fgfx_context_render_with_workspace(&ctx, &list, &reference,
                                            &reference_layer) == FGFX_OK);

  fgfx_context_init(&ctx);
  fgfx_executor_workspace_init(&workspace, scratch, sizeof(scratch));
  fgfx_layer_workspace_init(&planned_layer, planned_layer_pixels,
                            sizeof(planned_layer_pixels));
  fgfx_executor_workspace_set_layer_workspace(&workspace, &planned_layer);
  assert(fgfx_context_render_planned(&ctx, &list, &planned, &plan,
                                     &workspace) == FGFX_OK);
  assert(workspace.layer_passes == 1);
  assert(workspace.layer_fallback_passes == 1);
  assert(workspace.ordered_direct_passes == 1);
  assert(workspace.independent_fallback_passes == 0);
  assert_same_pixels(&reference, &planned);

  fgfx_context_init(&ctx);
  fgfx_executor_workspace_init(&workspace, NULL, 0);
  fgfx_layer_workspace_init(&tiny_layer, tiny_layer_pixels,
                            sizeof(tiny_layer_pixels));
  fgfx_executor_workspace_set_layer_workspace(&workspace, &tiny_layer);
  assert(fgfx_context_render_planned(&ctx, &list, &planned, &plan,
                                     &workspace) == FGFX_ERR_NOMEM);
  assert(workspace.layer_passes == 1);
  assert(workspace.layer_fallback_passes == 1);
  assert(workspace.ordered_direct_passes == 1);
  assert(workspace.independent_fallback_passes == 0);

  fgfx_display_list_deinit(&list);
}

static void test_layer_planned_workspace_shortage_fails(void)
{
  uint8_t pixels[16 * 16 * 4];
  uint8_t tiny_layer_pixels[8];
  fgfx_surface_t target = make_surface(16, 16, pixels);
  fgfx_display_list_t list;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_context_t ctx;
  fgfx_executor_workspace_t workspace;
  fgfx_layer_workspace_t tiny_layer;

  memset(pixels, 0, sizeof(pixels));
  init_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
            &composites, dirty_storage, tile_storage, barrier_storage,
            pass_storage, surface_storage, composite_storage);
  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){0, 0, 16, 16},
                             255, FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 16, 16},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);
  build_plan(&list, &target, &plan);

  fgfx_context_init(&ctx);
  fgfx_executor_workspace_init(&workspace, NULL, 0);
  fgfx_layer_workspace_init(&tiny_layer, tiny_layer_pixels,
                            sizeof(tiny_layer_pixels));
  fgfx_executor_workspace_set_layer_workspace(&workspace, &tiny_layer);
  assert(fgfx_context_render_planned(&ctx, &list, &target, &plan,
                                     &workspace) == FGFX_ERR_NOMEM);
  assert(workspace.layer_passes == 1);
  assert(workspace.layer_fallback_passes == 1);
  assert(workspace.ordered_direct_passes == 1);

  fgfx_display_list_deinit(&list);
}

int main(void)
{
  test_gradient_fallback_matches_soft();
  test_mask_fallback_matches_soft();
  test_path_fallback_downgrades_but_matches_soft();
  test_fill_path_src_over_fallback_matches_soft();
  test_stateful_fill_path_is_ordered_direct();
  test_stateful_bounded_fallbacks_are_ordered_direct();
  test_stroke_path_add_fallback_matches_soft();
  test_affine_fallback_matches_soft();
  test_affine_replace_fallback_downgrades();
  test_scratch_shortage_downgrades();
  test_affine_scratch_shortage_downgrades();
  test_path_point_scratch_shortage_downgrades();
  test_gradient_fallback_cache_hit_with_tiny_scratch();
  test_path_fallback_cache_hit();
  test_affine_fallback_uses_cache_with_resource_identity();
  test_mask_fallback_does_not_use_cache();
  test_mask_fallback_uses_cache_with_resource_identity();
  test_cache_store_failure_keeps_pixels_correct();
  test_cache_policy_budget_reject_keeps_pixels_correct();
  test_cache_policy_class_mismatch_keeps_default_behavior();
  test_cache_policy_lru_eviction_and_pinned_protection();
  test_layer_planned_requires_workspace();
  test_layer_planned_matches_soft_workspace();
  test_state_prefixed_layer_planned_matches_soft_workspace();
  test_shape_fallback_is_ordered_direct();
  test_styled_shape_state_restore_is_ordered_direct();
  test_shape_layer_matches_soft_workspace_and_shortage_fails();
  test_layer_planned_workspace_shortage_fails();
  test_unsupported_pass_fails();
  puts("fgfx Clang/C planned executor tests passed");
  return 0;
}
