#include <fgfx/fgfx.h>

#include <assert.h>
#include <stdio.h>
#include <string.h>

static fgfx_color_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
  fgfx_color_t color = {r, g, b, a};
  return color;
}

static fgfx_surface_t target_surface(uint32_t width, uint32_t height,
                                     uint32_t state)
{
  fgfx_surface_t target;

  memset(&target, 0, sizeof(target));
  target.width = width;
  target.height = height;
  target.stride = width * 4u;
  target.format = FGFX_FORMAT_RGBA8888;
  target.state = state;
  return target;
}

static void init_plan(fgfx_frame_plan_t *plan,
                      fgfx_region_t *dirty,
                      fgfx_region_t *tiles,
                      fgfx_barrier_plan_t *barriers,
                      fgfx_rect_t *dirty_storage,
                      size_t dirty_capacity,
                      fgfx_rect_t *tile_storage,
                      size_t tile_capacity,
                      fgfx_barrier_op_t *barrier_storage,
                      size_t barrier_capacity)
{
  fgfx_region_init(dirty, dirty_storage, dirty_capacity);
  fgfx_region_init(tiles, tile_storage, tile_capacity);
  fgfx_barrier_plan_init(barriers, barrier_storage, barrier_capacity);
  fgfx_frame_plan_init(plan, dirty, tiles, barriers);
}

static void bind_pass_plan(fgfx_frame_plan_t *plan,
                           fgfx_render_pass_plan_t *passes,
                           fgfx_render_pass_t *pass_storage,
                           size_t pass_capacity)
{
  fgfx_render_pass_plan_init(passes, pass_storage, pass_capacity);
  fgfx_frame_plan_set_pass_plan(plan, passes);
}

static void bind_fallback_plans(fgfx_frame_plan_t *plan,
                                fgfx_fallback_surface_plan_t *surfaces,
                                fgfx_fallback_surface_t *surface_storage,
                                size_t surface_capacity,
                                fgfx_composite_plan_t *composites,
                                fgfx_composite_t *composite_storage,
                                size_t composite_capacity)
{
  fgfx_fallback_surface_plan_init(surfaces, surface_storage,
                                  surface_capacity);
  fgfx_composite_plan_init(composites, composite_storage,
                           composite_capacity);
  fgfx_frame_plan_set_fallback_plans(plan, surfaces, composites);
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

static fgfx_caps_t no_composite_caps(const fgfx_backend_t *backend)
{
  fgfx_caps_t caps;

  (void)backend;
  memset(&caps, 0, sizeof(caps));
  caps.surface_formats = 1u << FGFX_FORMAT_RGBA8888;
  caps.texture_formats = caps.surface_formats;
  caps.blend_modes = 1u << FGFX_BLEND_REPLACE;
  caps.command_list = true;
  return caps;
}

static fgfx_caps_t rgba_texture_caps(const fgfx_backend_t *backend)
{
  fgfx_caps_t caps;

  (void)backend;
  memset(&caps, 0, sizeof(caps));
  caps.profile_2d = true;
  caps.surface_formats = 1u << FGFX_FORMAT_RGBA8888;
  caps.texture_formats = 1u << FGFX_FORMAT_RGBA8888;
  caps.blend_modes = (1u << FGFX_BLEND_REPLACE) |
                     (1u << FGFX_BLEND_SRC_OVER) |
                     (1u << FGFX_BLEND_ADD);
  caps.clear = true;
  caps.fill_rect = true;
  caps.blit = true;
  caps.filter_nearest = true;
  caps.clip = true;
  caps.command_list = true;
  return caps;
}

static fgfx_caps_t replace_only_caps(const fgfx_backend_t *backend)
{
  fgfx_caps_t caps;

  (void)backend;
  memset(&caps, 0, sizeof(caps));
  caps.profile_2d = true;
  caps.surface_formats = 1u << FGFX_FORMAT_RGBA8888;
  caps.texture_formats = caps.surface_formats;
  caps.blend_modes = 1u << FGFX_BLEND_REPLACE;
  caps.clear = true;
  caps.fill_rect = true;
  caps.blit = true;
  caps.filter_nearest = true;
  caps.clip = true;
  caps.command_list = true;
  return caps;
}

static const fgfx_backend_t limited_backend =
{
  "limited-null-estimate",
  NULL,
  limited_caps,
  NULL,
  NULL
};

static const fgfx_backend_t no_composite_backend =
{
  "no-composite-null-estimate",
  NULL,
  no_composite_caps,
  NULL,
  NULL
};

static const fgfx_backend_t rgba_texture_backend =
{
  "rgba-texture-null-estimate",
  NULL,
  rgba_texture_caps,
  NULL,
  NULL
};

static const fgfx_backend_t replace_only_backend =
{
  "replace-only-null-estimate",
  NULL,
  replace_only_caps,
  NULL,
  NULL
};

typedef struct
{
  fgfx_surface_t mask;
  fgfx_surface_t src;
  uint8_t mask_pixels[16];
  uint8_t src_pixels[4 * 4 * 4];
  fgfx_point_t points[3];
  fgfx_vertex_t vertices[3];
} fgfx_fallback_contract_context_t;

typedef void (*fgfx_fallback_contract_builder_t)(
                                      fgfx_display_list_t *list,
                                      fgfx_fallback_contract_context_t *ctx);

typedef struct
{
  const char *name;
  const fgfx_backend_t *backend;
  size_t fallback_surface_capacity;
  size_t composite_capacity;
  fgfx_fallback_contract_builder_t build;
  fgfx_fallback_kind_t fallback;
  size_t surface_count;
  size_t composite_count;
  fgfx_fallback_cache_hint_t cache_hint;
  bool cache_key_stable;
  uint64_t dependent_resource_id;
  bool overflow;
} fgfx_fallback_contract_case_t;

static void init_fallback_contract_context(
                                      fgfx_fallback_contract_context_t *ctx)
{
  memset(ctx, 0, sizeof(*ctx));
  memset(ctx->mask_pixels, 0x80, sizeof(ctx->mask_pixels));
  memset(ctx->src_pixels, 0x7f, sizeof(ctx->src_pixels));

  ctx->mask.width = 4;
  ctx->mask.height = 4;
  ctx->mask.stride = 4;
  ctx->mask.format = FGFX_FORMAT_A8;
  ctx->mask.pixels = ctx->mask_pixels;
  fgfx_surface_set_resource(&ctx->mask, 55, 2);

  ctx->src.width = 4;
  ctx->src.height = 4;
  ctx->src.stride = 4 * 4;
  ctx->src.format = FGFX_FORMAT_RGBA8888;
  ctx->src.pixels = ctx->src_pixels;
  fgfx_surface_set_resource(&ctx->src, 66, 3);

  ctx->points[0] = (fgfx_point_t){8, 8};
  ctx->points[1] = (fgfx_point_t){18, 8};
  ctx->points[2] = (fgfx_point_t){14, 18};

  ctx->vertices[0] = (fgfx_vertex_t){-0.8f, -0.8f, 0.2f, 1.0f,
                                     0.0f, 0.0f, {255, 0, 0, 255}};
  ctx->vertices[1] = (fgfx_vertex_t){0.8f, -0.8f, 0.2f, 1.0f,
                                     1.0f, 0.0f, {0, 255, 0, 255}};
  ctx->vertices[2] = (fgfx_vertex_t){0.0f, 0.8f, 0.2f, 1.0f,
                                     0.5f, 1.0f, {0, 0, 255, 255}};
}

static void begin_contract_state(fgfx_display_list_t *list)
{
  fgfx_transform2d_t transform =
    {
      65536, 0, 2 * 65536,
      0, 65536, 1 * 65536
    };

  assert(fgfx_dl_push_state(list) == FGFX_OK);
  assert(fgfx_dl_clip_rect(list, (fgfx_rect_t){8, 8, 8, 8}) == FGFX_OK);
  assert(fgfx_dl_set_opacity(list, 128) == FGFX_OK);
  assert(fgfx_dl_set_transform(list, transform) == FGFX_OK);
}

static void end_contract_state(fgfx_display_list_t *list)
{
  assert(fgfx_dl_pop_state(list) == FGFX_OK);
}

static void build_contract_gradient(fgfx_display_list_t *list,
                                    fgfx_fallback_contract_context_t *ctx)
{
  (void)ctx;
  assert(fgfx_dl_gradient_rect(list, (fgfx_rect_t){8, 8, 10, 6},
                               rgba(10, 20, 30, 255),
                               rgba(200, 180, 90, 255),
                               true, FGFX_BLEND_SRC_OVER) == FGFX_OK);
}

static void build_contract_mask(fgfx_display_list_t *list,
                                fgfx_fallback_contract_context_t *ctx)
{
  assert(fgfx_dl_mask_blend(list, &ctx->mask, (fgfx_rect_t){0, 0, 4, 4},
                            (fgfx_rect_t){12, 10, 8, 8},
                            rgba(220, 80, 40, 192),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);
}

static void build_contract_fill_path(fgfx_display_list_t *list,
                                     fgfx_fallback_contract_context_t *ctx)
{
  assert(fgfx_dl_fill_path(list, ctx->points, 3,
                           rgba(20, 200, 120, 255),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
}

static void build_contract_stroke_path(fgfx_display_list_t *list,
                                       fgfx_fallback_contract_context_t *ctx)
{
  assert(fgfx_dl_stroke_path(list, ctx->points, 3, true,
                             rgba(20, 120, 220, 255),
                             FGFX_BLEND_ADD) == FGFX_OK);
}

static void build_contract_affine(fgfx_display_list_t *list,
                                  fgfx_fallback_contract_context_t *ctx)
{
  assert(fgfx_dl_blit_affine(list, &ctx->src, (fgfx_rect_t){0, 0, 4, 4},
                             (fgfx_rect_t){10, 10, 8, 8},
                             fgfx_transform2d_identity(),
                             FGFX_FILTER_NEAREST,
                             FGFX_BLEND_SRC_OVER,
                             FGFX_ALPHA_STRAIGHT) == FGFX_OK);
}

static void build_contract_stateful_gradient(
                                      fgfx_display_list_t *list,
                                      fgfx_fallback_contract_context_t *ctx)
{
  begin_contract_state(list);
  build_contract_gradient(list, ctx);
  end_contract_state(list);
}

static void build_contract_stateful_mask(
                                      fgfx_display_list_t *list,
                                      fgfx_fallback_contract_context_t *ctx)
{
  begin_contract_state(list);
  build_contract_mask(list, ctx);
  end_contract_state(list);
}

static void build_contract_stateful_affine(
                                      fgfx_display_list_t *list,
                                      fgfx_fallback_contract_context_t *ctx)
{
  begin_contract_state(list);
  build_contract_affine(list, ctx);
  end_contract_state(list);
}

static void build_contract_stateful_path(
                                      fgfx_display_list_t *list,
                                      fgfx_fallback_contract_context_t *ctx)
{
  begin_contract_state(list);
  assert(fgfx_dl_fill_path(list, ctx->points, 3,
                           rgba(200, 60, 30, 255),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  end_contract_state(list);
}

static void build_contract_replace_affine(
                                      fgfx_display_list_t *list,
                                      fgfx_fallback_contract_context_t *ctx)
{
  assert(fgfx_dl_blit_affine(list, &ctx->src, (fgfx_rect_t){0, 0, 4, 4},
                             (fgfx_rect_t){10, 10, 8, 8},
                             fgfx_transform2d_identity(),
                             FGFX_FILTER_NEAREST,
                             FGFX_BLEND_REPLACE,
                             FGFX_ALPHA_STRAIGHT) == FGFX_OK);
}

static void build_contract_shape(fgfx_display_list_t *list,
                                 fgfx_fallback_contract_context_t *ctx)
{
  (void)ctx;
  assert(fgfx_dl_fill_rounded_rect(list, (fgfx_rect_t){6, 6, 12, 10},
                                   4, rgba(255, 120, 40, 255),
                                   FGFX_BLEND_SRC_OVER) == FGFX_OK);
}

static void build_contract_3d(fgfx_display_list_t *list,
                              fgfx_fallback_contract_context_t *ctx)
{
  assert(fgfx_dl_draw_vertices(list, FGFX_PRIMITIVE_TRIANGLES,
                               ctx->vertices, 3, NULL, 0, NULL, NULL,
                               FGFX_CULL_NONE, FGFX_DEPTH_ALWAYS, false,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
}

static void test_frame_plan_collects_dirty_tiles_barriers(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(128, 96, FGFX_SURFACE_GPU_WRITE |
                                         FGFX_SURFACE_DIRTY_GPU);
  fgfx_rect_t dirty_storage[4];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};
  uint32_t original_state = target.state;

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
            tile_storage, 16, barrier_storage, 4);

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 5, 10, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target, fgfx_soft_backend(),
                               &policy) == FGFX_OK);

  assert(target.state == original_state);
  assert(plan.backend_kind == FGFX_PLAN_BACKEND_SOFT);
  assert(plan.stats.op_count == 1);
  assert(plan.stats.soft_ops == 1);
  assert(plan.stats.native_ops == 0);
  assert(plan.stats.unsupported_ops == 0);
  assert(plan.stats.submit_count == 1);
  assert(plan.stats.barrier_count == 3);
  assert(plan.stats.estimated_submit_count == 1);
  assert(plan.stats.estimated_barrier_count == 3);
  assert(!plan.stats.dirty_overflow);
  assert(!plan.stats.tile_overflow);
  assert(!plan.stats.barrier_overflow);
  assert(plan.outcomes.software_op == 1);
  assert(plan.outcomes.native_hardware == 0);
  assert(plan.outcomes.software_fallback == 0);
  assert(plan.outcomes.unsupported == 0);
  assert(plan.cost.cpu_cycles > 0);
  assert(plan.cost.gpu_cycles == 0);
  assert(plan.cost.bus_bytes_written > 0);
  assert(plan.cost.submit_count == 1);
  assert(plan.cost.barrier_count == 3);
  assert(plan.cost.command_bytes == 32);
  assert(plan.dirty->count == 1);
  assert(plan.tiles->count > 0);
  assert(plan.barriers->count == 3);
  assert(plan.barriers->ops[0] == FGFX_BARRIER_WAIT_GPU);
  assert(plan.barriers->ops[1] == FGFX_BARRIER_INVALIDATE_CPU);
  assert(plan.barriers->ops[2] == FGFX_BARRIER_OWNERSHIP_TRANSFER);
  assert((plan.planned_surface_state & FGFX_SURFACE_CPU_WRITE) != 0);
  assert((plan.planned_surface_state & FGFX_SURFACE_DIRTY_GPU) == 0);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_capacity_overflow_flags(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(128, 96, FGFX_SURFACE_GPU_WRITE |
                                         FGFX_SURFACE_DIRTY_GPU);
  fgfx_rect_t dirty_storage[1];
  fgfx_rect_t tile_storage[1];
  fgfx_barrier_op_t barrier_storage[1];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {16, 16};

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 1,
            tile_storage, 1, barrier_storage, 1);

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){80, 80, 12, 12},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target, fgfx_soft_backend(),
                               &policy) == FGFX_OK);

  assert(plan.stats.dirty_overflow);
  assert(plan.stats.tile_overflow);
  assert(plan.stats.barrier_overflow);
  assert(plan.stats.barrier_count == 1);
  assert(plan.cost.barrier_count == 1);
  assert(plan.barriers->ops[0] == FGFX_BARRIER_WAIT_GPU);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_default_estimate_and_fallback(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_rect_t dirty_storage[4];
  fgfx_rect_t tile_storage[8];
  fgfx_barrier_op_t barrier_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
            tile_storage, 8, barrier_storage, 4);

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){16, 16, 8, 8},
                               rgba(0, 0, 0, 255),
                               rgba(0, 255, 0, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target, &limited_backend,
                               &policy) == FGFX_OK);

  assert(plan.backend_kind == FGFX_PLAN_BACKEND_MIXED);
  assert(plan.stats.native_ops == 1);
  assert(plan.stats.soft_ops == 1);
  assert(plan.stats.unsupported_ops == 0);
  assert(plan.outcomes.native_hardware == 1);
  assert(plan.outcomes.software_fallback == 1);
  assert(plan.outcomes.software_op == 0);
  assert(plan.outcomes.unsupported == 0);
  assert(plan.cost.cpu_cycles > 0);
  assert(plan.cost.command_bytes == 64);
  assert(plan.cost.submit_count == 1);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_target_format_falls_back_ordered(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(32, 32, 0);
  fgfx_rect_t dirty_storage[4];
  fgfx_rect_t tile_storage[8];
  fgfx_barrier_op_t barrier_storage[4];
  fgfx_render_pass_t pass_storage[2];
  fgfx_fallback_surface_t surface_storage[1];
  fgfx_composite_t composite_storage[1];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};

  target.format = FGFX_FORMAT_RGB565;
  target.stride = target.width * 2u;
  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
            tile_storage, 8, barrier_storage, 4);
  bind_pass_plan(&plan, &passes, pass_storage, 2);
  bind_fallback_plans(&plan, &surfaces, surface_storage, 1,
                      &composites, composite_storage, 1);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){2, 2, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target, &limited_backend,
                               &policy) == FGFX_OK);

  assert(plan.outcomes.native_hardware == 0);
  assert(plan.outcomes.software_fallback == 1);
  assert(plan.stats.unsupported_ops == 0);
  assert(passes.passes[0].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(passes.passes[0].fallback ==
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE);
  assert(surfaces.count == 0);
  assert(composites.count == 0);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_source_format_falls_back_ordered(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(32, 32, 0);
  fgfx_surface_t source;
  uint8_t source_pixels[16];
  fgfx_rect_t dirty_storage[4];
  fgfx_rect_t tile_storage[8];
  fgfx_barrier_op_t barrier_storage[4];
  fgfx_render_pass_t pass_storage[2];
  fgfx_fallback_surface_t surface_storage[1];
  fgfx_composite_t composite_storage[1];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};

  memset(source_pixels, 128, sizeof(source_pixels));
  memset(&source, 0, sizeof(source));
  source.width = 4;
  source.height = 4;
  source.stride = 4;
  source.format = FGFX_FORMAT_A8;
  source.pixels = source_pixels;

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
            tile_storage, 8, barrier_storage, 4);
  bind_pass_plan(&plan, &passes, pass_storage, 2);
  bind_fallback_plans(&plan, &surfaces, surface_storage, 1,
                      &composites, composite_storage, 1);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){4, 4, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target,
                               &rgba_texture_backend, &policy) == FGFX_OK);

  assert(plan.outcomes.native_hardware == 0);
  assert(plan.outcomes.software_fallback == 1);
  assert(plan.stats.unsupported_ops == 0);
  assert(passes.passes[0].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(passes.passes[0].fallback ==
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE);
  assert(surfaces.count == 0);
  assert(composites.count == 0);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_blend_falls_back_ordered(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(32, 32, 0);
  fgfx_rect_t dirty_storage[4];
  fgfx_rect_t tile_storage[8];
  fgfx_barrier_op_t barrier_storage[4];
  fgfx_render_pass_t pass_storage[2];
  fgfx_fallback_surface_t surface_storage[1];
  fgfx_composite_t composite_storage[1];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
            tile_storage, 8, barrier_storage, 4);
  bind_pass_plan(&plan, &passes, pass_storage, 2);
  bind_fallback_plans(&plan, &surfaces, surface_storage, 1,
                      &composites, composite_storage, 1);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 4, 8, 8},
                           rgba(0, 255, 0, 128),
                           FGFX_BLEND_ADD) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target,
                               &replace_only_backend, &policy) == FGFX_OK);

  assert(plan.outcomes.native_hardware == 0);
  assert(plan.outcomes.software_fallback == 1);
  assert(plan.stats.unsupported_ops == 0);
  assert(passes.passes[0].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(passes.passes[0].fallback ==
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE);
  assert(surfaces.count == 0);
  assert(composites.count == 0);

  fgfx_display_list_deinit(&list);
}

static void test_backend_neutral_fallback_contract_cases(void)
{
  const fgfx_fallback_contract_case_t cases[] =
  {
    {
      "gradient independent",
      &limited_backend,
      2,
      2,
      build_contract_gradient,
      FGFX_FALLBACK_INDEPENDENT_PRERENDER,
      1,
      1,
      FGFX_FALLBACK_CACHE_STATIC_COMMAND,
      true,
      0,
      false
    },
    {
      "mask independent resource dependent",
      &limited_backend,
      2,
      2,
      build_contract_mask,
      FGFX_FALLBACK_INDEPENDENT_PRERENDER,
      1,
      1,
      FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT,
      true,
      55,
      false
    },
    {
      "fill path independent",
      &limited_backend,
      2,
      2,
      build_contract_fill_path,
      FGFX_FALLBACK_INDEPENDENT_PRERENDER,
      1,
      1,
      FGFX_FALLBACK_CACHE_STATIC_COMMAND,
      true,
      0,
      false
    },
    {
      "stroke path independent",
      &limited_backend,
      2,
      2,
      build_contract_stroke_path,
      FGFX_FALLBACK_INDEPENDENT_PRERENDER,
      1,
      1,
      FGFX_FALLBACK_CACHE_STATIC_COMMAND,
      true,
      0,
      false
    },
    {
      "affine independent resource dependent",
      &limited_backend,
      2,
      2,
      build_contract_affine,
      FGFX_FALLBACK_INDEPENDENT_PRERENDER,
      1,
      1,
      FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT,
      true,
      66,
      false
    },
    {
      "stateful gradient ordered",
      &limited_backend,
      2,
      2,
      build_contract_stateful_gradient,
      FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE,
      0,
      0,
      FGFX_FALLBACK_CACHE_NONE,
      false,
      0,
      false
    },
    {
      "stateful mask ordered",
      &limited_backend,
      2,
      2,
      build_contract_stateful_mask,
      FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE,
      0,
      0,
      FGFX_FALLBACK_CACHE_NONE,
      false,
      0,
      false
    },
    {
      "stateful affine ordered",
      &limited_backend,
      2,
      2,
      build_contract_stateful_affine,
      FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE,
      0,
      0,
      FGFX_FALLBACK_CACHE_NONE,
      false,
      0,
      false
    },
    {
      "stateful path ordered",
      &limited_backend,
      2,
      2,
      build_contract_stateful_path,
      FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE,
      0,
      0,
      FGFX_FALLBACK_CACHE_NONE,
      false,
      0,
      false
    },
    {
      "replace affine ordered",
      &limited_backend,
      2,
      2,
      build_contract_replace_affine,
      FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE,
      0,
      0,
      FGFX_FALLBACK_CACHE_NONE,
      false,
      0,
      false
    },
    {
      "shape ordered",
      &limited_backend,
      2,
      2,
      build_contract_shape,
      FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE,
      0,
      0,
      FGFX_FALLBACK_CACHE_NONE,
      false,
      0,
      false
    },
    {
      "3d ordered",
      &limited_backend,
      2,
      2,
      build_contract_3d,
      FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE,
      0,
      0,
      FGFX_FALLBACK_CACHE_NONE,
      false,
      0,
      false
    },
    {
      "no composite ordered",
      &no_composite_backend,
      2,
      2,
      build_contract_gradient,
      FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE,
      0,
      0,
      FGFX_FALLBACK_CACHE_NONE,
      false,
      0,
      false
    },
    {
      "capacity overflow ordered",
      &limited_backend,
      0,
      0,
      build_contract_gradient,
      FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE,
      0,
      0,
      FGFX_FALLBACK_CACHE_NONE,
      false,
      0,
      true
    }
  };
  size_t i;

  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
      const fgfx_fallback_contract_case_t *test_case = &cases[i];
      fgfx_fallback_contract_context_t ctx;
      fgfx_display_list_t list;
      fgfx_surface_t target = target_surface(64, 64, 0);
      fgfx_rect_t dirty_storage[4];
      fgfx_rect_t tile_storage[8];
      fgfx_barrier_op_t barrier_storage[8];
      fgfx_render_pass_t pass_storage[4];
      fgfx_fallback_surface_t surface_storage[2];
      fgfx_composite_t composite_storage[2];
      fgfx_region_t dirty;
      fgfx_region_t tiles;
      fgfx_barrier_plan_t barriers;
      fgfx_render_pass_plan_t passes;
      fgfx_fallback_surface_plan_t surfaces;
      fgfx_composite_plan_t composites;
      fgfx_frame_plan_t plan;
      fgfx_tile_policy_t policy = {32, 32};

      init_fallback_contract_context(&ctx);
      init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
                tile_storage, 8, barrier_storage, 8);
      bind_pass_plan(&plan, &passes, pass_storage, 4);
      bind_fallback_plans(&plan, &surfaces, surface_storage,
                          test_case->fallback_surface_capacity,
                          &composites, composite_storage,
                          test_case->composite_capacity);

      assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
      test_case->build(&list, &ctx);
      assert(fgfx_frame_plan_build(&plan, &list, &target,
                                   test_case->backend,
                                   &policy) == FGFX_OK);

      assert(plan.outcomes.software_fallback == 1);
      assert(plan.outcomes.unsupported == 0);
      assert(plan.stats.unsupported_ops == 0);
      assert(passes.count == 1);
      assert(passes.passes[0].outcome ==
             FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK);
      assert(passes.passes[0].fallback == test_case->fallback);
      assert(surfaces.count == test_case->surface_count);
      assert(composites.count == test_case->composite_count);
      assert(plan.stats.fallback_surface_overflow == test_case->overflow);
      assert(plan.stats.synthetic_composite_overflow ==
             test_case->overflow);

      if (test_case->surface_count == 1)
        {
          assert(plan.stats.fallback_independent == 1);
          assert(plan.stats.fallback_ordered_direct == 0);
          assert(surfaces.surfaces[0].cache_hint == test_case->cache_hint);
          assert(surfaces.surfaces[0].cache_key != 0);
          assert(surfaces.surfaces[0].cache_key_stable ==
                 test_case->cache_key_stable);
          assert(surfaces.surfaces[0].dependent_resource_id ==
                 test_case->dependent_resource_id);
          assert(composites.composites[0].source_surface_id ==
                 surfaces.surfaces[0].id);
          assert(composites.composites[0].target_bounds.x ==
                 surfaces.surfaces[0].bounds.x);
          assert(composites.composites[0].target_bounds.y ==
                 surfaces.surfaces[0].bounds.y);
          assert(composites.composites[0].target_bounds.w ==
                 surfaces.surfaces[0].bounds.w);
          assert(composites.composites[0].target_bounds.h ==
                 surfaces.surfaces[0].bounds.h);
        }
      else
        {
          assert(plan.stats.fallback_independent == 0);
          assert(plan.stats.fallback_ordered_direct == 1);
        }

      fgfx_display_list_deinit(&list);
    }
}

static void test_frame_plan_builds_ordered_render_passes(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[4];
  fgfx_fallback_surface_t surface_storage[2];
  fgfx_composite_t composite_storage[2];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 8,
            tile_storage, 16, barrier_storage, 8);
  bind_pass_plan(&plan, &passes, pass_storage, 4);
  bind_fallback_plans(&plan, &surfaces, surface_storage, 2,
                      &composites, composite_storage, 2);

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_line(&list, 2, 16, 8, 16,
                      rgba(255, 255, 255, 255),
                      FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){16, 16, 8, 8},
                               rgba(0, 0, 0, 255),
                               rgba(0, 255, 0, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){32, 32, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target, &limited_backend,
                               &policy) == FGFX_OK);

  assert(plan.backend_kind == FGFX_PLAN_BACKEND_MIXED);
  assert(plan.stats.pass_count == 3);
  assert(!plan.stats.pass_overflow);
  assert(passes.count == 3);
  assert(passes.passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(passes.passes[0].outcome == FGFX_PLAN_OUTCOME_NATIVE_HARDWARE);
  assert(passes.passes[0].first_op == 0);
  assert(passes.passes[0].op_count == 2);
  assert(passes.passes[0].cost.gpu_cycles > 0);
  assert(passes.passes[1].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(passes.passes[1].outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK);
  assert(passes.passes[1].fallback ==
         FGFX_FALLBACK_INDEPENDENT_PRERENDER);
  assert(passes.passes[1].cost.temporary_bytes > 0);
  assert(passes.passes[1].first_op == 2);
  assert(passes.passes[1].op_count == 1);
  assert(passes.passes[1].barrier_count >= 2);
  assert(passes.passes[2].kind == FGFX_RENDER_PASS_NATIVE);
  assert(passes.passes[2].outcome == FGFX_PLAN_OUTCOME_NATIVE_HARDWARE);
  assert(passes.passes[2].first_op == 3);
  assert(passes.passes[2].op_count == 1);
  assert(plan.barriers->count >= 4);
  assert(plan.stats.fallback_independent == 1);
  assert(plan.stats.fallback_ordered_direct == 0);
  assert(plan.stats.fallback_readback == 0);
  assert(plan.stats.fallback_surface_count == 1);
  assert(plan.stats.synthetic_composite_count == 1);
  assert(!plan.stats.fallback_surface_overflow);
  assert(!plan.stats.synthetic_composite_overflow);
  assert(surfaces.count == 1);
  assert(surfaces.surfaces[0].id == 0);
  assert(surfaces.surfaces[0].bounds.x == passes.passes[1].bounds.x);
  assert(surfaces.surfaces[0].bounds.y == passes.passes[1].bounds.y);
  assert(surfaces.surfaces[0].bounds.w == passes.passes[1].bounds.w);
  assert(surfaces.surfaces[0].bounds.h == passes.passes[1].bounds.h);
  assert(surfaces.surfaces[0].format == FGFX_FORMAT_RGBA8888);
  assert(surfaces.surfaces[0].stride ==
         (uint32_t)passes.passes[1].bounds.w * 4u);
  assert(surfaces.surfaces[0].estimated_bytes ==
         surfaces.surfaces[0].stride *
         (uint32_t)passes.passes[1].bounds.h);
  assert(surfaces.surfaces[0].producer_pass_index == 1);
  assert(surfaces.surfaces[0].composite_pass_index == 2);
  assert(composites.count == 1);
  assert(composites.composites[0].source_surface_id == 0);
  assert(composites.composites[0].target_bounds.x ==
         passes.passes[1].bounds.x);
  assert(composites.composites[0].target_bounds.y ==
         passes.passes[1].bounds.y);
  assert(composites.composites[0].blend == FGFX_BLEND_REPLACE);
  assert(composites.composites[0].insert_after_op == 2);
  assert(composites.composites[0].eligible_backend ==
         FGFX_PLAN_BACKEND_NATIVE);
  assert((plan.planned_surface_state & FGFX_SURFACE_GPU_WRITE) != 0);
  assert((plan.planned_surface_state & FGFX_SURFACE_DIRTY_GPU) != 0);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_pass_capacity_overflow(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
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
  fgfx_tile_policy_t policy = {32, 32};

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 8,
            tile_storage, 16, barrier_storage, 8);
  bind_pass_plan(&plan, &passes, pass_storage, 1);
  bind_fallback_plans(&plan, &surfaces, surface_storage, 1,
                      &composites, composite_storage, 1);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){16, 16, 8, 8},
                               rgba(0, 0, 0, 255),
                               rgba(0, 255, 0, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){32, 32, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target, &limited_backend,
                               &policy) == FGFX_OK);

  assert(plan.stats.pass_overflow);
  assert(plan.stats.pass_count == 1);
  assert(passes.count == 1);
  assert(passes.passes[0].first_op == 0);
  assert(passes.passes[0].op_count == 3);
  assert(passes.passes[0].fallback ==
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE);
  assert(surfaces.count == 0);
  assert(composites.count == 0);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_fallback_without_composite_is_ordered(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_rect_t dirty_storage[4];
  fgfx_rect_t tile_storage[8];
  fgfx_barrier_op_t barrier_storage[4];
  fgfx_render_pass_t pass_storage[2];
  fgfx_fallback_surface_t surface_storage[1];
  fgfx_composite_t composite_storage[1];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
            tile_storage, 8, barrier_storage, 4);
  bind_pass_plan(&plan, &passes, pass_storage, 2);
  bind_fallback_plans(&plan, &surfaces, surface_storage, 1,
                      &composites, composite_storage, 1);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){16, 16, 8, 8},
                               rgba(0, 0, 0, 255),
                               rgba(0, 255, 0, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target,
                               &no_composite_backend,
                               &policy) == FGFX_OK);

  assert(plan.stats.pass_count == 1);
  assert(passes.passes[0].outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK);
  assert(passes.passes[0].fallback ==
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE);
  assert(passes.passes[0].cost.temporary_bytes == 0);
  assert(plan.stats.fallback_independent == 0);
  assert(plan.stats.fallback_ordered_direct == 1);
  assert(surfaces.count == 0);
  assert(composites.count == 0);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_shape_fallback_is_ordered(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_rect_t dirty_storage[4];
  fgfx_rect_t tile_storage[8];
  fgfx_barrier_op_t barrier_storage[4];
  fgfx_render_pass_t pass_storage[2];
  fgfx_fallback_surface_t surface_storage[1];
  fgfx_composite_t composite_storage[1];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
            tile_storage, 8, barrier_storage, 4);
  bind_pass_plan(&plan, &passes, pass_storage, 2);
  bind_fallback_plans(&plan, &surfaces, surface_storage, 1,
                      &composites, composite_storage, 1);

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rounded_rect(&list, (fgfx_rect_t){4, 4, 12, 10},
                                   4, rgba(255, 0, 0, 255),
                                   FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse(&list, (fgfx_rect_t){24, 6, 12, 14},
                                2, rgba(0, 255, 0, 255),
                                FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target, &limited_backend,
                               &policy) == FGFX_OK);

  assert(plan.stats.pass_count == 1);
  assert(plan.stats.soft_ops == 2);
  assert(plan.outcomes.software_fallback == 2);
  assert(passes.passes[0].outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK);
  assert(passes.passes[0].fallback ==
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE);
  assert(passes.passes[0].cost.temporary_bytes == 0);
  assert(plan.stats.fallback_independent == 0);
  assert(plan.stats.fallback_ordered_direct == 1);
  assert(surfaces.count == 0);
  assert(composites.count == 0);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_3d_fallback_is_ordered(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_vertex_t vertices[3];
  fgfx_rect_t dirty_storage[4];
  fgfx_rect_t tile_storage[8];
  fgfx_barrier_op_t barrier_storage[4];
  fgfx_render_pass_t pass_storage[2];
  fgfx_fallback_surface_t surface_storage[1];
  fgfx_composite_t composite_storage[1];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};

  vertices[0] = (fgfx_vertex_t){-0.8f, -0.8f, 0.2f, 1.0f, 0.0f, 0.0f,
                                {255, 0, 0, 255}};
  vertices[1] = (fgfx_vertex_t){0.8f, -0.8f, 0.2f, 1.0f, 1.0f, 0.0f,
                                {0, 255, 0, 255}};
  vertices[2] = (fgfx_vertex_t){0.0f, 0.8f, 0.2f, 1.0f, 0.5f, 1.0f,
                                {0, 0, 255, 255}};

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
            tile_storage, 8, barrier_storage, 4);
  bind_pass_plan(&plan, &passes, pass_storage, 2);
  bind_fallback_plans(&plan, &surfaces, surface_storage, 1,
                      &composites, composite_storage, 1);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_draw_vertices(&list, FGFX_PRIMITIVE_TRIANGLES,
                               vertices, 3, NULL, 0, NULL, NULL,
                               FGFX_CULL_NONE, FGFX_DEPTH_ALWAYS, false,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target, &limited_backend,
                               &policy) == FGFX_OK);

  assert(plan.stats.pass_count == 1);
  assert(passes.passes[0].outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK);
  assert(passes.passes[0].fallback ==
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE);
  assert(passes.passes[0].cost.temporary_bytes == 0);
  assert(plan.stats.fallback_independent == 0);
  assert(plan.stats.fallback_ordered_direct == 1);
  assert(surfaces.count == 0);
  assert(composites.count == 0);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_fallback_surface_capacity_overflow(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_rect_t dirty_storage[4];
  fgfx_rect_t tile_storage[8];
  fgfx_barrier_op_t barrier_storage[4];
  fgfx_render_pass_t pass_storage[2];
  fgfx_fallback_surface_t surface_storage[1];
  fgfx_composite_t composite_storage[1];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
            tile_storage, 8, barrier_storage, 4);
  bind_pass_plan(&plan, &passes, pass_storage, 2);
  bind_fallback_plans(&plan, &surfaces, surface_storage, 0,
                      &composites, composite_storage, 0);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){16, 16, 8, 8},
                               rgba(0, 0, 0, 255),
                               rgba(0, 255, 0, 255),
                               true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan, &list, &target, &limited_backend,
                               &policy) == FGFX_OK);

  assert(plan.stats.pass_count == 1);
  assert(passes.passes[0].outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK);
  assert(passes.passes[0].fallback ==
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE);
  assert(passes.passes[0].cost.temporary_bytes == 0);
  assert(plan.stats.fallback_independent == 0);
  assert(plan.stats.fallback_ordered_direct == 1);
  assert(plan.stats.fallback_surface_count == 0);
  assert(plan.stats.synthetic_composite_count == 0);
  assert(plan.stats.fallback_surface_overflow);
  assert(plan.stats.synthetic_composite_overflow);
  assert(surfaces.count == 0);
  assert(composites.count == 0);
  assert(surfaces.overflow);
  assert(composites.overflow);

  fgfx_display_list_deinit(&list);
}

static void test_frame_plan_transform3d_caps_and_validation(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(32, 32, 0);
  fgfx_rect_t dirty_storage[4];
  fgfx_rect_t tile_storage[4];
  fgfx_barrier_op_t barrier_storage[4];
  fgfx_render_pass_t pass_storage[2];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_frame_plan_t plan;
  fgfx_tile_policy_t policy = {32, 32};
  fgfx_vertex_t vertices[3] =
  {
    {-0.5f, -0.5f, 0.2f, 1.0f, 0.0f, 0.0f, {255, 0, 0, 255},
     0.0f, 0.0f, 1.0f},
    {0.5f, -0.5f, 0.2f, 1.0f, 0.0f, 0.0f, {0, 255, 0, 255},
     0.0f, 0.0f, 1.0f},
    {0.0f, 0.5f, 0.2f, 1.0f, 0.0f, 0.0f, {0, 0, 255, 255},
     0.0f, 0.0f, 1.0f}
  };
  fgfx_transform3d_t transform = fgfx_transform3d_identity();
  fgfx_3d_state_t state = fgfx_3d_state_default();
  fgfx_material_t material = {FGFX_MATERIAL_SOLID_COLOR,
                              {64, 80, 96, 255},
                              NULL,
                              {FGFX_FILTER_NEAREST,
                               FGFX_TEXTURE_WRAP_CLAMP,
                               FGFX_TEXTURE_WRAP_CLAMP},
                              0,
                              0,
                              NULL,
                              FGFX_MATERIAL_SHADING_LAMBERT};
  fgfx_transform3d_t singular = fgfx_transform3d_identity();

  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 4,
            tile_storage, 4, barrier_storage, 4);
  bind_pass_plan(&plan, &passes, pass_storage, 2);

  transform.model[12] = 0.25f;
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_draw_vertices_transform_ex(&list, FGFX_PRIMITIVE_TRIANGLES,
                                            vertices, 3, NULL, 0, NULL,
                                            &transform, &state) == FGFX_OK);
  assert(fgfx_frame_plan_build(&plan, &list, &target, fgfx_soft_backend(),
                               &policy) == FGFX_OK);
  assert(plan.outcomes.software_op == 1);
  assert(fgfx_frame_plan_build(&plan, &list, &target, &limited_backend,
                               &policy) == FGFX_OK);
  assert(plan.outcomes.software_fallback == 1);
  fgfx_display_list_deinit(&list);

  singular.model[0] = 0.0f;
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_draw_vertices_material_transform_ex(
           &list, FGFX_PRIMITIVE_TRIANGLES, vertices, 3, NULL, 0,
           &material, &singular, &state) == FGFX_ERR_INVALID);
  fgfx_display_list_deinit(&list);
}

int main(void)
{
  test_frame_plan_collects_dirty_tiles_barriers();
  test_frame_plan_capacity_overflow_flags();
  test_frame_plan_default_estimate_and_fallback();
  test_frame_plan_target_format_falls_back_ordered();
  test_frame_plan_source_format_falls_back_ordered();
  test_frame_plan_blend_falls_back_ordered();
  test_backend_neutral_fallback_contract_cases();
  test_frame_plan_builds_ordered_render_passes();
  test_frame_plan_pass_capacity_overflow();
  test_frame_plan_fallback_without_composite_is_ordered();
  test_frame_plan_shape_fallback_is_ordered();
  test_frame_plan_3d_fallback_is_ordered();
  test_frame_plan_fallback_surface_capacity_overflow();
  test_frame_plan_transform3d_caps_and_validation();
  puts("fgfx Clang/C frame planner tests passed");
  return 0;
}
