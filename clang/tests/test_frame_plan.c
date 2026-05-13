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

/*
 * Test backends below deliberately expose narrow caps. Each group exercises a
 * planner boundary: native merge, software fallback, capacity overflow, and
 * analysis-only scaffold propagation.
 *
 * 下面的测试后端有意暴露较窄 caps。每组测试覆盖一个 planner 边界：native
 * 合并、软件 fallback、容量 overflow，以及纯分析 scaffold 的传播。
 */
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

static fgfx_caps_t no_clip_caps(const fgfx_backend_t *backend)
{
  fgfx_caps_t caps = limited_caps(backend);

  caps.clip = false;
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

static const fgfx_backend_t no_clip_backend =
{
  "no-clip-null-estimate",
  NULL,
  no_clip_caps,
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

typedef struct
{
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[16];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
} fgfx_chain_test_plan_t;

static void init_chain_test_plan(fgfx_chain_test_plan_t *ctx,
                                 size_t pass_capacity,
                                 size_t fallback_surface_capacity,
                                 size_t composite_capacity)
{
  init_plan(&ctx->plan, &ctx->dirty, &ctx->tiles, &ctx->barriers,
            ctx->dirty_storage, 8, ctx->tile_storage, 16,
            ctx->barrier_storage, 8);
  bind_pass_plan(&ctx->plan, &ctx->passes, ctx->pass_storage,
                 pass_capacity);
  bind_fallback_plans(&ctx->plan, &ctx->surfaces, ctx->surface_storage,
                      fallback_surface_capacity, &ctx->composites,
                      ctx->composite_storage, composite_capacity);
}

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

static fgfx_render_pass_t command_chain_test_pass(
                                      fgfx_render_pass_kind_t kind,
                                      fgfx_plan_outcome_t outcome,
                                      uint32_t first_op,
                                      uint32_t op_count,
                                      fgfx_fallback_kind_t fallback)
{
  fgfx_render_pass_t pass;

  memset(&pass, 0, sizeof(pass));
  pass.kind = kind;
  pass.outcome = outcome;
  pass.first_op = first_op;
  pass.op_count = op_count;
  pass.bounds = (fgfx_rect_t){0, 0, 8, 8};
  pass.fallback = fallback;
  pass.cost.submit_count = 1;
  pass.cost.command_bytes = 32;
  return pass;
}

static void test_command_chain_merges_native_passes(void)
{
  fgfx_display_list_t list;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[2];
  fgfx_command_chain_plan_t chains;

  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 2;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            1, 1, FGFX_FALLBACK_NONE);

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_command_chain_plan_init(&chains, chain_storage, 2);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);

  assert(chains.count == 1);
  assert(chains.native_hardware_count == 1);
  assert(chains.estimated_submit_count == 2);
  assert(chains.estimated_context_restart_count == 0);
  assert(chains.chains[0].kind == FGFX_COMMAND_CHAIN_NATIVE_HARDWARE);
  assert(chains.chains[0].pass_count == 2);
  assert(chains.chains[0].op_count == 2);
  assert(chains.chains[0].break_reason == FGFX_COMMAND_CHAIN_BREAK_NONE);

  fgfx_display_list_deinit(&list);
}

static void test_command_chain_merges_encodable_state_gap(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(32, 32, 0);
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_tile_policy_t policy = {32, 32};

  init_chain_test_plan(&plan_ctx, 4, 0, 0);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){0, 0, 16, 16}) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  assert(plan_ctx.passes.count == 2);

  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 3) == FGFX_OK);

  assert(chains.count == 1);
  assert(chains.chains[0].graph_pass_index == 3);
  assert(chains.chains[0].kind == FGFX_COMMAND_CHAIN_NATIVE_HARDWARE);
  assert(chains.chains[0].pass_count == 2);
  assert(chains.chains[0].first_op == 0);
  assert(chains.chains[0].op_count == 3);

  fgfx_display_list_deinit(&list);
}

static void test_command_chain_breaks_on_unencodable_state_gap(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(32, 32, 0);
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_tile_policy_t policy = {32, 32};

  init_chain_test_plan(&plan_ctx, 4, 0, 0);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){0, 0, 16, 16}) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &no_clip_backend, &policy) == FGFX_OK);

  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);

  assert(chains.count == 2);
  assert(chains.chains[0].kind == FGFX_COMMAND_CHAIN_NATIVE_HARDWARE);
  assert(chains.chains[0].break_reason ==
         FGFX_COMMAND_CHAIN_BREAK_STATE_NOT_ENCODABLE);
  assert(chains.chains[1].kind == FGFX_COMMAND_CHAIN_SOFTWARE_FALLBACK);

  fgfx_display_list_deinit(&list);
}

static void test_command_chain_breaks_for_fallback_and_ordered_software(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_tile_policy_t policy = {32, 32};

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 4, 2, 2);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);

  assert(chains.count == 3);
  assert(chains.software_fallback_count == 1);
  assert(chains.fallback_surface_count == 1);
  assert(chains.synthetic_composite_count == 1);
  assert(chains.chains[0].break_reason ==
         FGFX_COMMAND_CHAIN_BREAK_SOFTWARE_FALLBACK);
  assert(chains.chains[1].fallback ==
         FGFX_FALLBACK_INDEPENDENT_PRERENDER);

  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 4, 2, 2);
  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_replace_affine(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);

  assert(chains.count == 3);
  assert(chains.chains[0].break_reason ==
         FGFX_COMMAND_CHAIN_BREAK_ORDERED_SOFTWARE);
  assert(chains.chains[1].fallback ==
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE);

  fgfx_display_list_deinit(&list);
}

static void test_command_chain_breaks_for_unsupported_and_barrier(void)
{
  fgfx_display_list_t list;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;

  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 2;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1] =
    command_chain_test_pass(FGFX_RENDER_PASS_UNSUPPORTED,
                            FGFX_PLAN_OUTCOME_UNSUPPORTED,
                            1, 1, FGFX_FALLBACK_NONE);

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);

  assert(chains.count == 2);
  assert(chains.unsupported_count == 1);
  assert(chains.chains[0].break_reason ==
         FGFX_COMMAND_CHAIN_BREAK_UNSUPPORTED);

  plan_ctx.pass_storage[1] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            1, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1].barrier_count = 1;

  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);

  assert(chains.count == 2);
  assert(chains.chains[0].break_reason ==
         FGFX_COMMAND_CHAIN_BREAK_BARRIER_REQUIRED);

  fgfx_display_list_deinit(&list);
}

static void test_command_chain_capacity_and_source_overflow_flags(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_tile_policy_t policy = {32, 32};

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 4, 2, 2);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 1);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);

  assert(chains.count == 1);
  assert(chains.chain_overflow);
  assert(chains.chains[0].break_reason ==
         FGFX_COMMAND_CHAIN_BREAK_CHAIN_CAPACITY_OVERFLOW);

  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 1, 1, 1);
  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  assert(plan_ctx.passes.overflow);
  fgfx_command_chain_plan_init(&chains, chain_storage, 1);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);

  assert(chains.source_pass_overflow);
  assert(chains.chains[0].break_reason ==
         FGFX_COMMAND_CHAIN_BREAK_SOURCE_PLAN_OVERFLOW);

  fgfx_display_list_deinit(&list);
}

static void test_command_island_stitches_independent_fallback(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_tile_policy_t policy = {32, 32};

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 4, 2, 2);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 7) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);

  assert(chains.count == 3);
  assert(islands.count == 1);
  assert(islands.native_island_count == 1);
  assert(islands.bridged_island_count == 1);
  assert(islands.bridged_fallback_count == 1);
  assert(islands.estimated_submit_count == 1);
  assert(islands.estimated_context_restart_count == 0);
  assert(islands.islands[0].graph_pass_index == 7);
  assert(islands.islands[0].first_chain == 0);
  assert(islands.islands[0].chain_count == 3);
  assert(islands.islands[0].pass_count == 3);
  assert(islands.islands[0].op_count == 3);
  assert(islands.islands[0].native_chain_count == 2);
  assert(islands.islands[0].bridged_fallback_count == 1);
  assert(islands.islands[0].fallback_surface_count == 1);
  assert(islands.islands[0].synthetic_composite_count == 1);
  assert(islands.islands[0].estimated_submit_count == 1);
  assert(islands.islands[0].break_reason ==
         FGFX_COMMAND_ISLAND_BREAK_NONE);

  fgfx_display_list_deinit(&list);
}

static void test_command_island_repeated_fallback_bridge(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[8];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_tile_policy_t policy = {32, 32};

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 8, 4, 4);

  assert(fgfx_display_list_init(&list, 5) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 6, 6},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){18, 0, 6, 6},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_fill_path(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){30, 0, 6, 6},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 8);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);

  assert(chains.count == 5);
  assert(islands.count == 1);
  assert(islands.bridged_fallback_count == 2);
  assert(islands.fallback_surface_count == 2);
  assert(islands.synthetic_composite_count == 2);
  assert(islands.islands[0].native_chain_count == 3);
  assert(islands.islands[0].chain_count == 5);
  assert(islands.islands[0].break_reason ==
         FGFX_COMMAND_ISLAND_BREAK_NONE);

  fgfx_display_list_deinit(&list);
}

static void test_command_island_boundaries(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[4];
  fgfx_command_island_plan_t islands;
  fgfx_tile_policy_t policy = {32, 32};

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 4, 2, 2);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_replace_affine(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);

  assert(islands.count == 2);
  assert(islands.islands[0].break_reason ==
         FGFX_COMMAND_ISLAND_BREAK_ORDERED_SOFTWARE);

  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 3, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 3;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1] =
    command_chain_test_pass(FGFX_RENDER_PASS_UNSUPPORTED,
                            FGFX_PLAN_OUTCOME_UNSUPPORTED,
                            1, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[2] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            2, 1, FGFX_FALLBACK_NONE);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){8, 0, 4, 4},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);

  assert(islands.count == 2);
  assert(islands.islands[0].break_reason ==
         FGFX_COMMAND_ISLAND_BREAK_UNSUPPORTED);

  plan_ctx.pass_storage[1] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            1, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1].barrier_count = 1;
  plan_ctx.passes.count = 2;
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);

  assert(islands.count == 2);
  assert(islands.islands[0].break_reason ==
         FGFX_COMMAND_ISLAND_BREAK_BARRIER_REQUIRED);

  fgfx_display_list_deinit(&list);
}

static void test_command_island_missing_bridge_and_overflow(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_tile_policy_t policy = {32, 32};

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 4, 2, 2);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  plan_ctx.composites.count = 0;
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);

  assert(islands.count == 2);
  assert(islands.islands[0].break_reason ==
         FGFX_COMMAND_ISLAND_BREAK_MISSING_BRIDGE);

  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 4, 0, 0);
  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  assert(plan_ctx.plan.stats.fallback_surface_overflow);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);

  assert(islands.fallback_surface_overflow);
  assert(islands.synthetic_composite_overflow);
  assert(islands.islands[0].break_reason ==
         FGFX_COMMAND_ISLAND_BREAK_FALLBACK_OVERFLOW);

  fgfx_display_list_deinit(&list);
}

static void test_command_island_capacity_and_source_overflow_flags(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[1];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[1];
  fgfx_command_island_plan_t islands;
  fgfx_tile_policy_t policy = {32, 32};

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 4, 2, 2);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 1);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 1);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);

  assert(islands.chain_overflow);
  assert(islands.islands[0].break_reason ==
         FGFX_COMMAND_ISLAND_BREAK_CHAIN_OVERFLOW);

  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 1, 1, 1);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.passes.overflow = true;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 1);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 1);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);

  assert(islands.source_plan_overflow);
  assert(islands.islands[0].break_reason ==
         FGFX_COMMAND_ISLAND_BREAK_SOURCE_PLAN_OVERFLOW);

  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 3, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 3;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1] =
    command_chain_test_pass(FGFX_RENDER_PASS_UNSUPPORTED,
                            FGFX_PLAN_OUTCOME_UNSUPPORTED,
                            1, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[2] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            2, 1, FGFX_FALLBACK_NONE);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){8, 0, 4, 4},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_command_chain_plan_init(&chains, chain_storage, 3);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 1);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);

  assert(islands.count == 1);
  assert(islands.island_overflow);
  assert(islands.islands[0].break_reason ==
         FGFX_COMMAND_ISLAND_BREAK_ISLAND_CAPACITY_OVERFLOW);

  fgfx_display_list_deinit(&list);
}

static void test_command_chain_readiness_native_and_resource_requirements(void)
{
  fgfx_display_list_t list;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[2];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[2];
  fgfx_command_chain_readiness_plan_t readiness;
  fgfx_surface_t source = target_surface(4, 4, 0);

  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 2);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 2);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);

  assert(readiness.count == 1);
  assert(readiness.submit_candidate_count == 1);
  assert(readiness.items[0].submit_candidate);
  assert(readiness.items[0].needs_gpu_write_target);
  assert(!readiness.items[0].needs_gpu_read_resource);
  assert(!readiness.items[0].needs_upload_handle);
  assert(readiness.items[0].cost_pressure.submit == 1);

  fgfx_display_list_deinit(&list);

  fgfx_surface_set_resource(&source, 77, 1);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 2);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 2);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);

  assert(readiness.count == 1);
  assert(readiness.submit_candidate_count == 0);
  assert(readiness.needs_gpu_read_resource_count == 1);
  assert(readiness.needs_upload_handle_count == 1);
  assert(readiness.items[0].needs_gpu_read_resource);
  assert(readiness.items[0].needs_upload_handle);
  assert(readiness.items[0].cost_pressure.resource_bind == 1);

  fgfx_display_list_deinit(&list);
}

static void test_command_chain_readiness_barrier_and_capacity(void)
{
  fgfx_display_list_t list;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[2];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[2];
  fgfx_command_chain_readiness_plan_t readiness;

  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 2;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            1, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1].barrier_count = 1;

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 2);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 2);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);

  assert(readiness.count == 2);
  assert(readiness.items[0].needs_barrier);
  assert(readiness.items[0].break_detail ==
         FGFX_COMMAND_CHAIN_BREAK_DETAIL_BARRIER_REQUIRED);
  assert(!readiness.items[0].submit_candidate);
  assert(readiness.items[1].needs_barrier);
  assert(readiness.needs_barrier_count == 2);

  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 1);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  assert(readiness.count == 1);
  assert(readiness.readiness_overflow);

  fgfx_display_list_deinit(&list);
}

static void test_command_chain_readiness_fallback_bridge_and_readback(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[4];
  fgfx_command_chain_readiness_plan_t readiness;
  fgfx_tile_policy_t policy = {32, 32};

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 4, 2, 2);
  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);

  assert(readiness.count == 3);
  assert(readiness.fallback_bridgeable_count == 1);
  assert(readiness.items[1].fallback_bridgeable);
  assert(readiness.items[1].cost_pressure.fallback_allocation == 1);
  assert(readiness.items[1].cost_pressure.fallback_composite == 1);
  assert(!readiness.items[1].submit_candidate);
  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 1, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_SOFTWARE,
                            FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK,
                            0, 1,
                            FGFX_FALLBACK_READBACK_REQUIRED);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);

  assert(readiness.count == 1);
  assert(readiness.readback_risk_count == 1);
  assert(readiness.items[0].has_readback_risk);
  assert(readiness.items[0].break_detail ==
         FGFX_COMMAND_CHAIN_BREAK_DETAIL_REQUIRES_CPU_READBACK);
  assert(!readiness.items[0].submit_candidate);

  fgfx_display_list_deinit(&list);
}

static void test_resource_requirement_manifest_native_resource_and_overflow(void)
{
  fgfx_display_list_t list;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[2];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[2];
  fgfx_command_chain_readiness_plan_t readiness;
  fgfx_resource_requirement_t requirement_storage[4];
  fgfx_resource_requirement_manifest_t manifest;
  fgfx_surface_t source = target_surface(4, 4, 0);

  fgfx_surface_set_resource(&source, 77, 1);
  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 2);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 3) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 2);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);

  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 4);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);

  assert(manifest.count == 3);
  assert(manifest.gpu_write_target_count == 1);
  assert(manifest.gpu_read_resource_count == 1);
  assert(manifest.upload_handle_count == 1);
  assert(manifest.anonymous_count == 1);
  assert(!manifest.requirement_overflow);
  assert(manifest.items[0].kind ==
         FGFX_RESOURCE_REQUIREMENT_GPU_WRITE_TARGET);
  assert(manifest.items[0].anonymous);
  assert(manifest.items[0].desired_access == FGFX_SURFACE_GPU_WRITE);
  assert(manifest.items[1].kind ==
         FGFX_RESOURCE_REQUIREMENT_GPU_READ_RESOURCE);
  assert(manifest.items[1].resource_id == 77);
  assert(manifest.items[1].generation == 1);
  assert(manifest.items[1].graph_pass_index == 3);
  assert(manifest.items[1].island_index == 0);
  assert(manifest.items[2].kind ==
         FGFX_RESOURCE_REQUIREMENT_UPLOAD_HANDLE);

  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 2);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  assert(manifest.count == 2);
  assert(manifest.requirement_overflow);

  fgfx_display_list_deinit(&list);
}

static void test_resource_requirement_manifest_barrier_fallback_readback(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[4];
  fgfx_command_chain_readiness_plan_t readiness;
  fgfx_resource_requirement_t requirement_storage[8];
  fgfx_resource_requirement_manifest_t manifest;
  fgfx_tile_policy_t policy = {32, 32};
  bool saw_fallback_surface = false;
  bool saw_synthetic_composite = false;
  size_t i;

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 4, 2, 2);
  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 8);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);

  assert(manifest.fallback_surface_count == 1);
  assert(manifest.synthetic_composite_count == 1);
  for (i = 0; i < manifest.count; i++)
    {
      if (manifest.items[i].kind ==
          FGFX_RESOURCE_REQUIREMENT_FALLBACK_SURFACE)
        {
          saw_fallback_surface = true;
        }
      if (manifest.items[i].kind ==
          FGFX_RESOURCE_REQUIREMENT_SYNTHETIC_COMPOSITE)
        {
          saw_synthetic_composite = true;
        }
    }
  assert(saw_fallback_surface);
  assert(saw_synthetic_composite);
  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 2;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            1, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1].barrier_count = 1;
  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 8);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  assert(manifest.barrier_count == 2);
  assert(manifest.items[1].kind == FGFX_RESOURCE_REQUIREMENT_BARRIER);
  assert(manifest.items[1].barrier_count == 1);
  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 1, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_SOFTWARE,
                            FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK,
                            0, 1,
                            FGFX_FALLBACK_READBACK_REQUIRED);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 8);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  assert(manifest.readback_risk_count == 1);
  assert(manifest.items[0].kind == FGFX_RESOURCE_REQUIREMENT_READBACK_RISK);
  fgfx_display_list_deinit(&list);
}

static void test_island_resource_contracts(void)
{
  fgfx_display_list_t list;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[4];
  fgfx_command_chain_readiness_plan_t readiness;
  fgfx_resource_requirement_t requirement_storage[8];
  fgfx_resource_requirement_manifest_t manifest;
  fgfx_command_island_resource_contract_t contract_storage[2];
  fgfx_command_island_resource_requirement_t contract_req_storage[8];
  fgfx_command_island_resource_contract_plan_t contracts;
  fgfx_surface_t source = target_surface(4, 4, 0);

  init_chain_test_plan(&plan_ctx, 1, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 5) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 8);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_command_island_resource_contract_plan_init(
    &contracts, contract_storage, 2, contract_req_storage, 8);
  assert(fgfx_command_island_plan_build_resource_contracts_prepared(
           &contracts, &chains, &islands, &manifest) == FGFX_OK);
  assert(contracts.count == 1);
  assert(contracts.requirement_count == 1);
  assert(contracts.gpu_write_target_count == 1);
  assert(contracts.contracts[0].graph_pass_index == 5);
  assert(contracts.contracts[0].submit_precondition_satisfied);
  assert(contracts.contracts[0].blocker_mask == 0);
  fgfx_display_list_deinit(&list);

  fgfx_surface_set_resource(&source, 77, 1);
  init_chain_test_plan(&plan_ctx, 1, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 8);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_command_island_resource_contract_plan_init(
    &contracts, contract_storage, 2, contract_req_storage, 8);
  assert(fgfx_command_island_plan_build_resource_contracts_prepared(
           &contracts, &chains, &islands, &manifest) == FGFX_OK);
  assert(contracts.count == 1);
  assert(contracts.gpu_read_resource_count == 1);
  assert(contracts.upload_handle_count == 1);
  assert(!contracts.contracts[0].submit_precondition_satisfied);
  assert((contracts.contracts[0].blocker_mask &
          (1u << FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_MISSING_UPLOAD_HANDLE))
         != 0u);

  fgfx_command_island_resource_contract_plan_init(
    &contracts, contract_storage, 1, contract_req_storage, 0);
  assert(fgfx_command_island_plan_build_resource_contracts_prepared(
           &contracts, &chains, &islands, &manifest) == FGFX_OK);
  assert(contracts.count == 1);
  assert(contracts.requirement_overflow);
  assert((contracts.contracts[0].blocker_mask &
          (1u << FGFX_COMMAND_ISLAND_CONTRACT_BLOCKER_REQUIREMENT_CAPACITY_OVERFLOW))
         != 0u);
  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 1, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_SOFTWARE,
                            FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK,
                            0, 1,
                            FGFX_FALLBACK_READBACK_REQUIRED);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 8);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_command_island_resource_contract_plan_init(
    &contracts, contract_storage, 2, contract_req_storage, 8);
  assert(fgfx_command_island_plan_build_resource_contracts_prepared(
           &contracts, &chains, &islands, &manifest) == FGFX_OK);
  assert(contracts.count == 0);
  assert(contracts.unassigned_requirement_count == 1);
  fgfx_display_list_deinit(&list);
}

static void test_cost_policy_accepts_native_and_excludes_roles(void)
{
  fgfx_display_list_t list;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[2];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[2];
  fgfx_command_chain_readiness_plan_t readiness;
  fgfx_resource_requirement_t requirement_storage[4];
  fgfx_resource_requirement_manifest_t manifest;
  fgfx_cost_policy_decision_t decision_storage[2];
  fgfx_cost_policy_report_t report;
  fgfx_cost_policy_t policy;

  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 2);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 4) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 2);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 4);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);

  policy = fgfx_cost_policy_default_conservative();
  fgfx_cost_policy_report_init(&report, decision_storage, 2);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &report, &policy, &chains, &islands, &readiness,
           &manifest) == FGFX_OK);
  assert(report.count == 1);
  assert(report.accepted_count == 1);
  assert(report.blocked_count == 0);
  assert(report.decisions[0].accepted);
  assert(report.decisions[0].graph_pass_index == 4);
  assert(report.decisions[0].resource_requirement_count == 1);

  policy.hardware_candidate = false;
  fgfx_cost_policy_report_init(&report, decision_storage, 2);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &report, &policy, &chains, &islands, &readiness,
           &manifest) == FGFX_OK);
  assert(report.accepted_count == 0);
  assert(report.blocked_count == 1);
  assert(report.role_excluded_count == 1);
  assert(!report.decisions[0].accepted);
  assert(report.decisions[0].primary_reason ==
         FGFX_COST_POLICY_REASON_ROLE_EXCLUDED);

  fgfx_cost_policy_report_init(&report, decision_storage, 0);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &report, &policy, &chains, &islands, &readiness,
           &manifest) == FGFX_OK);
  assert(report.count == 0);
  assert(report.decision_overflow);

  fgfx_display_list_deinit(&list);
}

static void test_cost_policy_blocks_upload_barrier_readback_and_bridge(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_surface_t source = target_surface(4, 4, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[4];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[4];
  fgfx_command_chain_readiness_plan_t readiness;
  fgfx_resource_requirement_t requirement_storage[12];
  fgfx_resource_requirement_manifest_t manifest;
  fgfx_cost_policy_decision_t decision_storage[4];
  fgfx_cost_policy_report_t report;
  fgfx_cost_policy_t policy = fgfx_cost_policy_default_conservative();
  fgfx_tile_policy_t tile_policy = {32, 32};

  fgfx_surface_set_resource(&source, 77, 1);
  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 12);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_cost_policy_report_init(&report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &report, &policy, &chains, &islands, &readiness,
           &manifest) == FGFX_OK);
  assert(report.accepted_count == 0);
  assert(report.missing_upload_handle_count == 1);
  assert(report.decisions[0].needs_upload_handle);
  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 2;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            1, 1, FGFX_FALLBACK_NONE);
  plan_ctx.pass_storage[1].barrier_count = 1;
  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 0, 4, 4},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 12);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_cost_policy_report_init(&report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &report, &policy, &chains, &islands, &readiness,
           &manifest) == FGFX_OK);
  assert(report.barrier_required_count == 2);
  assert(report.decisions[0].needs_barrier);
  fgfx_display_list_deinit(&list);

  init_chain_test_plan(&plan_ctx, 1, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_SOFTWARE,
                            FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK,
                            0, 1,
                            FGFX_FALLBACK_READBACK_REQUIRED);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 12);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_cost_policy_report_init(&report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &report, &policy, &chains, &islands, &readiness,
           &manifest) == FGFX_OK);
  assert(report.readback_risk_count == 1);
  assert(report.not_native_count == 1);
  fgfx_display_list_deinit(&list);

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 4, 2, 2);
  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &tile_policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 12);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_cost_policy_report_init(&report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &report, &policy, &chains, &islands, &readiness,
           &manifest) == FGFX_OK);
  assert(report.fallback_bridge_required_count == 1);
  assert(report.cost_fallback_allocation_count == 1);
  assert(report.cost_fallback_composite_count == 1);
  fgfx_display_list_deinit(&list);
}

static void test_dry_run_encode_contract(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(16, 16, 0);
  fgfx_surface_t source = target_surface(4, 4, 0);
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[4];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[4];
  fgfx_command_chain_readiness_plan_t readiness;
  fgfx_resource_requirement_t requirement_storage[12];
  fgfx_resource_requirement_manifest_t manifest;
  fgfx_capability_rule_t rule_storage[4];
  fgfx_capability_rule_report_t rules;
  fgfx_cost_policy_decision_t decision_storage[4];
  fgfx_cost_policy_report_t policy_report;
  fgfx_dry_run_encode_item_t dry_storage[4];
  fgfx_dry_run_encode_report_t dry_run;
  fgfx_cost_policy_t policy;

  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 3) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 12);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_capability_rule_report_init(&rules, rule_storage, 4);
  assert(fgfx_frame_plan_build_capability_rules_prepared(
           &rules, &plan_ctx.plan, &list, &target, 3) == FGFX_OK);
  policy = fgfx_cost_policy_default_conservative();
  fgfx_cost_policy_report_init(&policy_report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &policy_report, &policy, &chains, &islands, &readiness,
           &manifest) == FGFX_OK);
  fgfx_dry_run_encode_report_init(&dry_run, dry_storage, 4);
  assert(fgfx_command_chain_dry_run_encode_prepared(
           &dry_run, &chains, &islands, &readiness, &manifest, &rules,
           &policy_report) == FGFX_OK);
  assert(dry_run.count == 1);
  assert(dry_run.encoded_count == 1);
  assert(dry_run.blocked_count == 0);
  assert(dry_run.items[0].status == FGFX_DRY_RUN_ENCODE_ENCODED);
  assert(dry_run.items[0].graph_pass_index == 3);
  assert(dry_run.items[0].estimated_command_count > 0);

  policy.hardware_candidate = false;
  fgfx_cost_policy_report_init(&policy_report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &policy_report, &policy, &chains, &islands, &readiness,
           &manifest) == FGFX_OK);
  fgfx_dry_run_encode_report_init(&dry_run, dry_storage, 4);
  assert(fgfx_command_chain_dry_run_encode_prepared(
           &dry_run, &chains, &islands, &readiness, &manifest, &rules,
           &policy_report) == FGFX_OK);
  assert(dry_run.encoded_count == 0);
  assert(dry_run.skipped_count == 1);
  assert(dry_run.role_excluded_count == 1);
  fgfx_display_list_deinit(&list);

  fgfx_surface_set_resource(&source, 77, 1);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&manifest, requirement_storage, 12);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &manifest, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_capability_rule_report_init(&rules, rule_storage, 4);
  assert(fgfx_frame_plan_build_capability_rules_prepared(
           &rules, &plan_ctx.plan, &list, &target, 0) == FGFX_OK);
  policy = fgfx_cost_policy_default_conservative();
  fgfx_cost_policy_report_init(&policy_report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &policy_report, &policy, &chains, &islands, &readiness,
           &manifest) == FGFX_OK);
  fgfx_dry_run_encode_report_init(&dry_run, dry_storage, 4);
  assert(fgfx_command_chain_dry_run_encode_prepared(
           &dry_run, &chains, &islands, &readiness, &manifest, &rules,
           &policy_report) == FGFX_OK);
  assert(dry_run.encoded_count == 0);
  assert(dry_run.blocked_count == 1);
  assert(dry_run.missing_upload_handle_count == 1);
  assert(dry_run.resource_requirement_blocker_count == 1);

  fgfx_dry_run_encode_report_init(&dry_run, dry_storage, 0);
  assert(fgfx_command_chain_dry_run_encode_prepared(
           &dry_run, &chains, &islands, &readiness, &manifest, &rules,
           &policy_report) == FGFX_OK);
  assert(dry_run.count == 0);
  assert(dry_run.item_overflow);
  fgfx_display_list_deinit(&list);
}

typedef struct
{
  uint32_t begin_count;
  uint32_t end_count;
  uint32_t packet_count;
  bool reject_packets;
  bool unsupported_packets;
} fgfx_encode_adapter_mock_t;

static fgfx_abstract_encode_result_t encode_adapter_mock_segment(
                              fgfx_abstract_encode_adapter_t *adapter,
                              const fgfx_abstract_command_list_manifest_t
                                *manifest,
                              const fgfx_command_list_split_plan_t *splits,
                              uint32_t segment_index,
                              const fgfx_command_list_split_segment_t
                                *segment)
{
  fgfx_encode_adapter_mock_t *mock =
    (fgfx_encode_adapter_mock_t *)adapter->userdata;

  (void)manifest;
  (void)splits;
  (void)segment_index;
  (void)segment;
  if (mock != NULL)
    {
      mock->begin_count++;
    }
  return FGFX_ABSTRACT_ENCODE_CONTINUE;
}

static fgfx_abstract_encode_result_t encode_adapter_mock_packet(
                              fgfx_abstract_encode_adapter_t *adapter,
                              const fgfx_abstract_command_list_manifest_t
                                *manifest,
                              const fgfx_command_list_split_plan_t *splits,
                              uint32_t segment_index,
                              const fgfx_command_list_split_segment_t
                                *segment,
                              uint32_t packet_index,
                              const fgfx_abstract_command_packet_t *packet)
{
  fgfx_encode_adapter_mock_t *mock =
    (fgfx_encode_adapter_mock_t *)adapter->userdata;

  (void)manifest;
  (void)splits;
  (void)segment_index;
  (void)segment;
  (void)packet_index;
  (void)packet;
  if (mock != NULL)
    {
      mock->packet_count++;
      if (mock->unsupported_packets)
        {
          return FGFX_ABSTRACT_ENCODE_UNSUPPORTED;
        }
      if (mock->reject_packets)
        {
          return FGFX_ABSTRACT_ENCODE_REJECT;
        }
    }
  return FGFX_ABSTRACT_ENCODE_CONTINUE;
}

static fgfx_abstract_encode_result_t encode_adapter_mock_end(
                              fgfx_abstract_encode_adapter_t *adapter,
                              const fgfx_abstract_command_list_manifest_t
                                *manifest,
                              const fgfx_command_list_split_plan_t *splits,
                              uint32_t segment_index,
                              const fgfx_command_list_split_segment_t
                                *segment)
{
  fgfx_encode_adapter_mock_t *mock =
    (fgfx_encode_adapter_mock_t *)adapter->userdata;

  (void)manifest;
  (void)splits;
  (void)segment_index;
  (void)segment;
  if (mock != NULL)
    {
      mock->end_count++;
    }
  return FGFX_ABSTRACT_ENCODE_CONTINUE;
}

static fgfx_abstract_encode_adapter_t encode_adapter_mock_adapter(
                              fgfx_encode_adapter_mock_t *mock)
{
  fgfx_abstract_encode_adapter_t adapter;

  memset(&adapter, 0, sizeof(adapter));
  adapter.userdata = mock;
  adapter.command_list_available = true;
  adapter.segment_begin = encode_adapter_mock_segment;
  adapter.packet = encode_adapter_mock_packet;
  adapter.segment_end = encode_adapter_mock_end;
  return adapter;
}

static void test_abstract_command_list_manifest(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(16, 16, 0);
  fgfx_surface_t source = target_surface(4, 4, 0);
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[4];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[4];
  fgfx_command_chain_readiness_plan_t readiness;
  fgfx_resource_requirement_t requirement_storage[12];
  fgfx_resource_requirement_manifest_t requirements;
  fgfx_command_island_resource_contract_t contract_storage[4];
  fgfx_command_island_resource_requirement_t contract_req_storage[12];
  fgfx_command_island_resource_contract_plan_t contracts;
  fgfx_capability_rule_t rule_storage[4];
  fgfx_capability_rule_report_t rules;
  fgfx_cost_policy_decision_t decision_storage[4];
  fgfx_cost_policy_report_t policy_report;
  fgfx_dry_run_encode_item_t dry_storage[4];
  fgfx_dry_run_encode_report_t dry_run;
  fgfx_abstract_command_list_t list_storage[4];
  fgfx_abstract_command_packet_t packet_storage[16];
  fgfx_abstract_command_list_manifest_t abstract_lists;
  fgfx_command_list_split_segment_t split_storage[8];
  fgfx_command_list_split_plan_t splits;
  fgfx_command_list_capacity_policy_t split_policy;
  fgfx_encode_adapter_item_t encode_storage[8];
  fgfx_encode_adapter_report_t encode_report;
  fgfx_abstract_encode_adapter_t encode_adapter;
  fgfx_encode_adapter_mock_t encode_mock;
  fgfx_cost_policy_t policy;

  init_chain_test_plan(&plan_ctx, 2, 0, 0);
  plan_ctx.plan.caps = limited_caps(NULL);
  plan_ctx.passes.count = 1;
  plan_ctx.pass_storage[0] =
    command_chain_test_pass(FGFX_RENDER_PASS_NATIVE,
                            FGFX_PLAN_OUTCOME_NATIVE_HARDWARE,
                            0, 1, FGFX_FALLBACK_NONE);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 6) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&requirements, requirement_storage,
                                          12);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &requirements, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_command_island_resource_contract_plan_init(
    &contracts, contract_storage, 4, contract_req_storage, 12);
  assert(fgfx_command_island_plan_build_resource_contracts_prepared(
           &contracts, &chains, &islands, &requirements) == FGFX_OK);
  fgfx_capability_rule_report_init(&rules, rule_storage, 4);
  assert(fgfx_frame_plan_build_capability_rules_prepared(
           &rules, &plan_ctx.plan, &list, &target, 6) == FGFX_OK);
  policy = fgfx_cost_policy_default_conservative();
  fgfx_cost_policy_report_init(&policy_report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &policy_report, &policy, &chains, &islands, &readiness,
           &requirements) == FGFX_OK);
  fgfx_dry_run_encode_report_init(&dry_run, dry_storage, 4);
  assert(fgfx_command_chain_dry_run_encode_prepared(
           &dry_run, &chains, &islands, &readiness, &requirements, &rules,
           &policy_report) == FGFX_OK);
  fgfx_abstract_command_list_manifest_init(&abstract_lists, list_storage, 4,
                                           packet_storage, 16);
  assert(fgfx_command_island_plan_build_abstract_command_lists_prepared(
           &abstract_lists, &list, &chains, &islands, &contracts,
           &dry_run) == FGFX_OK);

  assert(abstract_lists.count == 1);
  assert(abstract_lists.ready_count == 1);
  assert(abstract_lists.blocked_count == 0);
  assert(abstract_lists.lists[0].status == FGFX_ABSTRACT_COMMAND_LIST_READY);
  assert(abstract_lists.lists[0].ready_for_future_submit);
  assert(abstract_lists.lists[0].graph_pass_index == 6);
  assert(abstract_lists.packet_count == 2);
  assert(abstract_lists.packets[0].kind ==
         FGFX_ABSTRACT_COMMAND_PACKET_BIND_TARGET);
  assert(abstract_lists.packets[1].kind ==
         FGFX_ABSTRACT_COMMAND_PACKET_COMMAND);
  assert(abstract_lists.packets[1].op_index == 0);

  split_policy = fgfx_command_list_capacity_policy_default_conservative();
  fgfx_command_list_split_plan_init(&splits, split_storage, 8);
  assert(fgfx_abstract_command_list_manifest_build_capacity_splits_prepared(
           &splits, &abstract_lists, &split_policy) == FGFX_OK);
  assert(splits.count == 1);
  assert(splits.ready_count == 1);
  assert(splits.split_count == 0);
  assert(splits.segments[0].ready_for_future_submit);
  assert(splits.segments[0].packet_count == 2);
  assert(splits.segments[0].graph_pass_index == 6);

  memset(&encode_mock, 0, sizeof(encode_mock));
  encode_adapter = encode_adapter_mock_adapter(&encode_mock);
  fgfx_encode_adapter_report_init(&encode_report, encode_storage, 8);
  assert(fgfx_abstract_command_list_manifest_encode_adapter_prepared(
           &encode_report, &encode_adapter, &abstract_lists,
           &splits) == FGFX_OK);
  assert(encode_report.count == 1);
  assert(encode_report.accepted_count == 1);
  assert(encode_report.blocked_count == 0);
  assert(encode_report.items[0].status == FGFX_ENCODE_ADAPTER_ACCEPTED);
  assert(encode_report.items[0].ready_for_future_submit);
  assert(encode_report.items[0].graph_pass_index == 6);
  assert(encode_report.items[0].packet_count == 2);
  assert(encode_report.ready_for_future_submit_count == 1);
  assert(encode_mock.begin_count == 1);
  assert(encode_mock.packet_count == 2);
  assert(encode_mock.end_count == 1);

  memset(&encode_mock, 0, sizeof(encode_mock));
  encode_adapter = encode_adapter_mock_adapter(&encode_mock);
  encode_adapter.packet = NULL;
  fgfx_encode_adapter_report_init(&encode_report, encode_storage, 8);
  assert(fgfx_abstract_command_list_manifest_encode_adapter_prepared(
           &encode_report, &encode_adapter, &abstract_lists,
           &splits) == FGFX_OK);
  assert(encode_report.blocked_count == 1);
  assert(encode_report.missing_callback_count == 1);
  assert(encode_mock.packet_count == 0);

  memset(&encode_mock, 0, sizeof(encode_mock));
  encode_adapter = encode_adapter_mock_adapter(&encode_mock);
  encode_adapter.command_list_available = false;
  fgfx_encode_adapter_report_init(&encode_report, encode_storage, 8);
  assert(fgfx_abstract_command_list_manifest_encode_adapter_prepared(
           &encode_report, &encode_adapter, &abstract_lists,
           &splits) == FGFX_OK);
  assert(encode_report.blocked_count == 1);
  assert(encode_report.command_list_unavailable_count == 1);
  assert(encode_mock.packet_count == 0);

  memset(&encode_mock, 0, sizeof(encode_mock));
  encode_mock.reject_packets = true;
  encode_adapter = encode_adapter_mock_adapter(&encode_mock);
  fgfx_encode_adapter_report_init(&encode_report, encode_storage, 8);
  assert(fgfx_abstract_command_list_manifest_encode_adapter_prepared(
           &encode_report, &encode_adapter, &abstract_lists,
           &splits) == FGFX_OK);
  assert(encode_report.blocked_count == 1);
  assert(encode_report.adapter_rejected_count == 1);

  memset(&encode_mock, 0, sizeof(encode_mock));
  encode_mock.unsupported_packets = true;
  encode_adapter = encode_adapter_mock_adapter(&encode_mock);
  fgfx_encode_adapter_report_init(&encode_report, encode_storage, 8);
  assert(fgfx_abstract_command_list_manifest_encode_adapter_prepared(
           &encode_report, &encode_adapter, &abstract_lists,
           &splits) == FGFX_OK);
  assert(encode_report.blocked_count == 1);
  assert(encode_report.unsupported_packet_count == 1);

  split_policy.max_packets = 1;
  fgfx_command_list_split_plan_init(&splits, split_storage, 8);
  assert(fgfx_abstract_command_list_manifest_build_capacity_splits_prepared(
           &splits, &abstract_lists, &split_policy) == FGFX_OK);
  assert(splits.count == 2);
  assert(splits.ready_count == 2);
  assert(splits.split_count == 1);
  assert(splits.packet_capacity_split_count == 1);
  assert(splits.segments[1].continuation_index == 1);
  assert(splits.segments[1].rebind_target_needed);

  memset(&encode_mock, 0, sizeof(encode_mock));
  encode_adapter = encode_adapter_mock_adapter(&encode_mock);
  fgfx_encode_adapter_report_init(&encode_report, encode_storage, 8);
  assert(fgfx_abstract_command_list_manifest_encode_adapter_prepared(
           &encode_report, &encode_adapter, &abstract_lists,
           &splits) == FGFX_OK);
  assert(encode_report.accepted_count == 2);
  assert(encode_report.continuation_count == 1);
  assert(encode_report.rebind_target_count == 1);
  assert(encode_report.items[1].continuation_index == 1);
  assert(encode_report.items[1].rebind_target_needed);
  assert(encode_mock.packet_count == 2);

  split_policy = fgfx_command_list_capacity_policy_default_conservative();
  split_policy.max_packets = 0;
  fgfx_command_list_split_plan_init(&splits, split_storage, 8);
  assert(fgfx_abstract_command_list_manifest_build_capacity_splits_prepared(
           &splits, &abstract_lists, &split_policy) == FGFX_OK);
  assert(splits.blocked_count == 1);
  assert(splits.invalid_policy_count == 1);

  split_policy = fgfx_command_list_capacity_policy_default_conservative();
  fgfx_command_list_split_plan_init(&splits, split_storage, 0);
  assert(fgfx_abstract_command_list_manifest_build_capacity_splits_prepared(
           &splits, &abstract_lists, &split_policy) == FGFX_OK);
  assert(splits.segment_overflow);
  assert(splits.segment_capacity_overflow_count == 1);

  policy.hardware_candidate = false;
  fgfx_cost_policy_report_init(&policy_report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &policy_report, &policy, &chains, &islands, &readiness,
           &requirements) == FGFX_OK);
  fgfx_dry_run_encode_report_init(&dry_run, dry_storage, 4);
  assert(fgfx_command_chain_dry_run_encode_prepared(
           &dry_run, &chains, &islands, &readiness, &requirements, &rules,
           &policy_report) == FGFX_OK);
  fgfx_abstract_command_list_manifest_init(&abstract_lists, list_storage, 4,
                                           packet_storage, 16);
  assert(fgfx_command_island_plan_build_abstract_command_lists_prepared(
           &abstract_lists, &list, &chains, &islands, &contracts,
           &dry_run) == FGFX_OK);
  assert(abstract_lists.skipped_count == 1);
  assert(abstract_lists.role_excluded_count == 1);
  assert(abstract_lists.ready_for_future_submit_count == 0);
  split_policy = fgfx_command_list_capacity_policy_default_conservative();
  fgfx_command_list_split_plan_init(&splits, split_storage, 8);
  assert(fgfx_abstract_command_list_manifest_build_capacity_splits_prepared(
           &splits, &abstract_lists, &split_policy) == FGFX_OK);
  assert(splits.skipped_count == 1);
  assert(splits.source_skipped_count == 1);
  assert(splits.ready_for_future_submit_count == 0);

  memset(&encode_mock, 0, sizeof(encode_mock));
  encode_adapter = encode_adapter_mock_adapter(&encode_mock);
  fgfx_encode_adapter_report_init(&encode_report, encode_storage, 8);
  assert(fgfx_abstract_command_list_manifest_encode_adapter_prepared(
           &encode_report, &encode_adapter, &abstract_lists,
           &splits) == FGFX_OK);
  assert(encode_report.skipped_count == 1);
  assert(encode_report.source_skipped_count == 1);
  assert(encode_report.accepted_count == 0);
  assert(encode_mock.packet_count == 0);

  fgfx_encode_adapter_report_init(&encode_report, encode_storage, 0);
  assert(fgfx_abstract_command_list_manifest_encode_adapter_prepared(
           &encode_report, &encode_adapter, &abstract_lists,
           &splits) == FGFX_OK);
  assert(encode_report.count == 0);
  assert(encode_report.report_overflow);
  assert(encode_report.report_capacity_overflow_count == 1);

  fgfx_abstract_command_list_manifest_init(&abstract_lists, list_storage, 0,
                                           packet_storage, 16);
  assert(fgfx_command_island_plan_build_abstract_command_lists_prepared(
           &abstract_lists, &list, &chains, &islands, &contracts,
           &dry_run) == FGFX_OK);
  assert(abstract_lists.count == 0);
  assert(abstract_lists.list_overflow);

  fgfx_abstract_command_list_manifest_init(&abstract_lists, list_storage, 4,
                                           packet_storage, 1);
  assert(fgfx_command_island_plan_build_abstract_command_lists_prepared(
           &abstract_lists, &list, &chains, &islands, &contracts,
           &dry_run) == FGFX_OK);
  assert(abstract_lists.packet_overflow);
  assert(abstract_lists.packet_count == 1);
  assert((abstract_lists.lists[0].blocker_mask &
          (1u << FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_PACKET_CAPACITY_OVERFLOW))
         != 0u);
  fgfx_display_list_deinit(&list);

  fgfx_surface_set_resource(&source, 77, 1);
  policy = fgfx_cost_policy_default_conservative();
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 0) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 4);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&requirements, requirement_storage,
                                          12);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &requirements, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_command_island_resource_contract_plan_init(
    &contracts, contract_storage, 4, contract_req_storage, 12);
  assert(fgfx_command_island_plan_build_resource_contracts_prepared(
           &contracts, &chains, &islands, &requirements) == FGFX_OK);
  fgfx_capability_rule_report_init(&rules, rule_storage, 4);
  assert(fgfx_frame_plan_build_capability_rules_prepared(
           &rules, &plan_ctx.plan, &list, &target, 0) == FGFX_OK);
  fgfx_cost_policy_report_init(&policy_report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &policy_report, &policy, &chains, &islands, &readiness,
           &requirements) == FGFX_OK);
  fgfx_dry_run_encode_report_init(&dry_run, dry_storage, 4);
  assert(fgfx_command_chain_dry_run_encode_prepared(
           &dry_run, &chains, &islands, &readiness, &requirements, &rules,
           &policy_report) == FGFX_OK);
  fgfx_abstract_command_list_manifest_init(&abstract_lists, list_storage, 4,
                                           packet_storage, 16);
  assert(fgfx_command_island_plan_build_abstract_command_lists_prepared(
           &abstract_lists, &list, &chains, &islands, &contracts,
           &dry_run) == FGFX_OK);
  assert(abstract_lists.blocked_count == 1);
  assert(abstract_lists.bind_resource_count == 2);
  assert(abstract_lists.missing_upload_handle_count == 1);
  assert(abstract_lists.resource_contract_blocker_count == 1);
  split_policy = fgfx_command_list_capacity_policy_default_conservative();
  fgfx_command_list_split_plan_init(&splits, split_storage, 8);
  assert(fgfx_abstract_command_list_manifest_build_capacity_splits_prepared(
           &splits, &abstract_lists, &split_policy) == FGFX_OK);
  assert(splits.blocked_count == 1);
  assert(splits.source_blocked_count == 1);
  assert(!splits.segments[0].ready_for_future_submit);

  memset(&encode_mock, 0, sizeof(encode_mock));
  encode_adapter = encode_adapter_mock_adapter(&encode_mock);
  fgfx_encode_adapter_report_init(&encode_report, encode_storage, 8);
  assert(fgfx_abstract_command_list_manifest_encode_adapter_prepared(
           &encode_report, &encode_adapter, &abstract_lists,
           &splits) == FGFX_OK);
  assert(encode_report.blocked_count == 1);
  assert(encode_report.source_blocked_count == 1);
  assert(encode_report.accepted_count == 0);
  assert(encode_mock.packet_count == 0);
  fgfx_display_list_deinit(&list);
}

static void test_fallback_placement_policy_preview(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64, 0);
  fgfx_fallback_contract_context_t contract;
  fgfx_chain_test_plan_t plan_ctx;
  fgfx_command_chain_t chain_storage[4];
  fgfx_command_chain_plan_t chains;
  fgfx_command_island_t island_storage[2];
  fgfx_command_island_plan_t islands;
  fgfx_command_chain_readiness_t readiness_storage[4];
  fgfx_command_chain_readiness_plan_t readiness;
  fgfx_resource_requirement_t requirement_storage[16];
  fgfx_resource_requirement_manifest_t requirements;
  fgfx_command_island_resource_contract_t contract_storage[4];
  fgfx_command_island_resource_requirement_t contract_req_storage[16];
  fgfx_command_island_resource_contract_plan_t contracts;
  fgfx_capability_rule_t rule_storage[8];
  fgfx_capability_rule_report_t rules;
  fgfx_cost_policy_decision_t decision_storage[4];
  fgfx_cost_policy_report_t policy_report;
  fgfx_dry_run_encode_item_t dry_storage[4];
  fgfx_dry_run_encode_report_t dry_run;
  fgfx_abstract_command_list_t list_storage[4];
  fgfx_abstract_command_packet_t packet_storage[16];
  fgfx_abstract_command_list_manifest_t abstract_lists;
  fgfx_fallback_placement_t placement_storage[2];
  fgfx_fallback_placement_plan_t placements;
  fgfx_fallback_workspace_budget_item_t budget_storage[2];
  fgfx_fallback_workspace_budget_report_t budget;
  fgfx_fallback_workspace_budget_policy_t budget_policy;
  fgfx_cost_policy_t policy;
  fgfx_tile_policy_t tile_policy = {32, 32};

  init_fallback_contract_context(&contract);
  init_chain_test_plan(&plan_ctx, 4, 2, 2);

  assert(fgfx_display_list_init(&list, 3) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  build_contract_gradient(&list, &contract);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){24, 0, 8, 8},
                           rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  assert(fgfx_frame_plan_build(&plan_ctx.plan, &list, &target,
                               &limited_backend, &tile_policy) == FGFX_OK);
  fgfx_command_chain_plan_init(&chains, chain_storage, 4);
  assert(fgfx_frame_plan_build_command_chains_prepared(
           &chains, &plan_ctx.plan, &list, 5) == FGFX_OK);
  fgfx_command_island_plan_init(&islands, island_storage, 2);
  assert(fgfx_command_chain_plan_build_islands_prepared(
           &islands, &plan_ctx.plan, &chains) == FGFX_OK);
  fgfx_command_chain_readiness_plan_init(&readiness, readiness_storage, 4);
  assert(fgfx_command_chain_plan_build_readiness_prepared(
           &readiness, &plan_ctx.plan, &list, &chains, &islands) == FGFX_OK);
  fgfx_resource_requirement_manifest_init(&requirements, requirement_storage,
                                          16);
  assert(fgfx_command_chain_plan_build_resource_requirements_prepared(
           &requirements, &plan_ctx.plan, &list, &chains, &islands,
           &readiness) == FGFX_OK);
  fgfx_command_island_resource_contract_plan_init(
    &contracts, contract_storage, 4, contract_req_storage, 16);
  assert(fgfx_command_island_plan_build_resource_contracts_prepared(
           &contracts, &chains, &islands, &requirements) == FGFX_OK);
  fgfx_capability_rule_report_init(&rules, rule_storage, 8);
  assert(fgfx_frame_plan_build_capability_rules_prepared(
           &rules, &plan_ctx.plan, &list, &target, 5) == FGFX_OK);
  policy = fgfx_cost_policy_default_conservative();
  policy.allow_fallback_bridge_dependency = true;
  policy.max_fallback_allocation = 1;
  policy.max_fallback_composite = 1;
  fgfx_cost_policy_report_init(&policy_report, decision_storage, 4);
  assert(fgfx_command_chain_evaluate_cost_policy_prepared(
           &policy_report, &policy, &chains, &islands, &readiness,
           &requirements) == FGFX_OK);
  fgfx_dry_run_encode_report_init(&dry_run, dry_storage, 4);
  assert(fgfx_command_chain_dry_run_encode_prepared(
           &dry_run, &chains, &islands, &readiness, &requirements, &rules,
           &policy_report) == FGFX_OK);
  fgfx_abstract_command_list_manifest_init(&abstract_lists, list_storage, 4,
                                           packet_storage, 16);
  assert(fgfx_command_island_plan_build_abstract_command_lists_prepared(
           &abstract_lists, &list, &chains, &islands, &contracts,
           &dry_run) == FGFX_OK);
  fgfx_fallback_placement_plan_init(&placements, placement_storage, 2);
  assert(fgfx_command_chain_plan_build_fallback_placements_prepared(
           &placements, &plan_ctx.plan, &chains, &islands, &requirements,
           &contracts, &abstract_lists) == FGFX_OK);

  assert(placements.count == 1);
  assert(placements.blocked_count == 1);
  assert(placements.bridgeable_count == 1);
  assert(placements.pre_renderable_count == 1);
  assert(placements.preserves_island_count == 1);
  assert(placements.barrier_required_count == 1);
  assert(placements.resource_contract_blocker_count == 1);
  assert(placements.abstract_list_not_ready_count == 1);
  assert(placements.placements[0].kind ==
         FGFX_FALLBACK_PLACEMENT_BLOCKED);
  assert(placements.placements[0].fallback ==
         FGFX_FALLBACK_INDEPENDENT_PRERENDER);
  assert(placements.placements[0].fallback_surface_index != UINT32_MAX);
  assert(placements.placements[0].synthetic_composite_index != UINT32_MAX);
  assert(placements.placements[0].primary_blocker ==
         FGFX_FALLBACK_PLACEMENT_BLOCKER_BARRIER_REQUIRED);
  assert((placements.placements[0].blocker_mask &
          (1u << FGFX_FALLBACK_PLACEMENT_BLOCKER_ABSTRACT_LIST_NOT_READY))
         != 0u);

  budget_policy =
    fgfx_fallback_workspace_budget_policy_default_conservative();
  fgfx_fallback_workspace_budget_report_init(&budget, budget_storage, 2);
  assert(fgfx_fallback_placement_plan_build_workspace_budget_prepared(
           &budget, &budget_policy, &placements) == FGFX_OK);
  assert(budget.count == 1);
  assert(budget.blocked_count == 1);
  assert(budget.placement_blocked_count == 1);
  assert(budget.bridgeable_count == 1);
  assert(budget.pre_renderable_count == 1);
  assert(budget.preserves_island_count == 1);
  assert(budget.items[0].status ==
         FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKED);
  assert(budget.items[0].primary_blocker ==
         FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_PLACEMENT_BLOCKED);

  fgfx_fallback_placement_plan_init(&placements, placement_storage, 0);
  assert(fgfx_command_chain_plan_build_fallback_placements_prepared(
           &placements, &plan_ctx.plan, &chains, &islands, &requirements,
           &contracts, &abstract_lists) == FGFX_OK);
  assert(placements.count == 0);
  assert(placements.placement_overflow);
  assert(placements.placement_capacity_overflow_count == 1);

  fgfx_fallback_placement_plan_init(&placements, placement_storage, 2);
  placements.count = 1;
  placements.placements[0] = (fgfx_fallback_placement_t){
    .chain_index = 7,
    .island_index = 3,
    .graph_pass_index = 5,
    .first_pass = 1,
    .pass_count = 1,
    .first_op = 2,
    .op_count = 1,
    .fallback = FGFX_FALLBACK_INDEPENDENT_PRERENDER,
    .fallback_surface_index = 0,
    .synthetic_composite_index = 0,
    .cache_hint = FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT,
    .cache_key_stable = true,
    .bridgeable = true,
    .pre_renderable = true,
    .cacheable = true,
    .preserves_island = true,
    .estimated_temporary_bytes = 128,
    .synthetic_composite_count = 1,
    .kind = FGFX_FALLBACK_PLACEMENT_BRIDGED_PRERENDER,
    .primary_blocker = FGFX_FALLBACK_PLACEMENT_BLOCKER_NONE,
    .blocker_mask = 0
  };
  fgfx_fallback_workspace_budget_report_init(&budget, budget_storage, 2);
  assert(fgfx_fallback_placement_plan_build_workspace_budget_prepared(
           &budget, &budget_policy, &placements) == FGFX_OK);
  assert(budget.fit_count == 1);
  assert(budget.cacheable_count == 1);
  assert(budget.items[0].status == FGFX_FALLBACK_WORKSPACE_BUDGET_FIT);

  budget_policy.max_temporary_bytes = 64;
  fgfx_fallback_workspace_budget_report_init(&budget, budget_storage, 2);
  assert(fgfx_fallback_placement_plan_build_workspace_budget_prepared(
           &budget, &budget_policy, &placements) == FGFX_OK);
  assert(budget.over_budget_count == 1);
  assert(budget.temporary_bytes_over_budget_count == 1);
  assert(budget.items[0].primary_blocker ==
         FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_TEMPORARY_BYTES);

  budget_policy =
    fgfx_fallback_workspace_budget_policy_default_conservative();
  fgfx_fallback_workspace_budget_report_init(&budget, budget_storage, 0);
  assert(fgfx_fallback_placement_plan_build_workspace_budget_prepared(
           &budget, &budget_policy, &placements) == FGFX_OK);
  assert(budget.count == 0);
  assert(budget.report_overflow);
  assert(budget.report_capacity_overflow_count == 1);

  fgfx_display_list_deinit(&list);
}

static void test_capability_rules_report_blockers(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(16, 16, FGFX_SURFACE_CPU_READ);
  fgfx_surface_t a8_source = target_surface(4, 4, FGFX_SURFACE_CPU_READ);
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_rect_t dirty_storage[8];
  fgfx_rect_t tile_storage[8];
  fgfx_barrier_op_t barrier_storage[8];
  fgfx_render_pass_t pass_storage[8];
  fgfx_capability_rule_t rule_storage[8];
  fgfx_capability_rule_report_t report;
  fgfx_tile_policy_t policy = {8, 8};

  a8_source.format = FGFX_FORMAT_A8;
  a8_source.stride = 4;
  init_plan(&plan, &dirty, &tiles, &barriers, dirty_storage, 8,
            tile_storage, 8, barrier_storage, 8);
  bind_pass_plan(&plan, &passes, pass_storage, 8);

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){1, 1, 14, 14}) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){2, 2, 4, 4},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){0, 0, 8, 8},
                               rgba(0, 0, 0, 255),
                               rgba(255, 255, 255, 255), true,
                               FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &a8_source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){4, 4, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_SRC_OVER,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  assert(fgfx_frame_plan_build(&plan, &list, &target, &no_clip_backend,
                               &policy) == FGFX_OK);
  fgfx_capability_rule_report_init(&report, rule_storage, 8);
  assert(fgfx_frame_plan_build_capability_rules_prepared(
           &report, &plan, &list, &target, 7u) == FGFX_OK);
  assert(report.count == 4);
  assert(report.state_command_count == 1);
  assert(report.state_not_encodable_count >= 2);
  assert(report.op_unsupported_count >= 1);
  assert(report.source_format_unsupported_count == 0);
  assert(report.rules[0].graph_pass_index == 7u);
  assert(report.rules[0].state_command);
  assert(report.rules[0].primary_blocker ==
         FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
  fgfx_display_list_deinit(&list);

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &a8_source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){4, 4, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_SRC_OVER,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  assert(fgfx_frame_plan_build(&plan, &list, &target, &rgba_texture_backend,
                               &policy) == FGFX_OK);
  fgfx_capability_rule_report_init(&report, rule_storage, 0);
  assert(fgfx_frame_plan_build_capability_rules_prepared(
           &report, &plan, &list, &target, 0u) == FGFX_OK);
  assert(report.rule_overflow);
  fgfx_capability_rule_report_init(&report, rule_storage, 1);
  assert(fgfx_frame_plan_build_capability_rules_prepared(
           &report, &plan, &list, &target, 0u) == FGFX_OK);
  assert(report.count == 1);
  assert(report.source_format_unsupported_count == 1);
  assert(report.rules[0].primary_blocker ==
         FGFX_CAPABILITY_BLOCKER_SOURCE_FORMAT_UNSUPPORTED);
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
  test_command_chain_merges_native_passes();
  test_command_chain_merges_encodable_state_gap();
  test_command_chain_breaks_on_unencodable_state_gap();
  test_command_chain_breaks_for_fallback_and_ordered_software();
  test_command_chain_breaks_for_unsupported_and_barrier();
  test_command_chain_capacity_and_source_overflow_flags();
  test_command_island_stitches_independent_fallback();
  test_command_island_repeated_fallback_bridge();
  test_command_island_boundaries();
  test_command_island_missing_bridge_and_overflow();
  test_command_island_capacity_and_source_overflow_flags();
  test_command_chain_readiness_native_and_resource_requirements();
  test_command_chain_readiness_barrier_and_capacity();
  test_command_chain_readiness_fallback_bridge_and_readback();
  test_resource_requirement_manifest_native_resource_and_overflow();
  test_resource_requirement_manifest_barrier_fallback_readback();
  test_island_resource_contracts();
  test_cost_policy_accepts_native_and_excludes_roles();
  test_cost_policy_blocks_upload_barrier_readback_and_bridge();
  test_dry_run_encode_contract();
  test_abstract_command_list_manifest();
  test_fallback_placement_policy_preview();
  test_capability_rules_report_blockers();
  test_frame_plan_transform3d_caps_and_validation();
  puts("fgfx Clang/C frame planner tests passed");
  return 0;
}
