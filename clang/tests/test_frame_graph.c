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
 * Frame-graph tests keep execution order fixed while validating the separate
 * hazard, dependency, schedule, and diagnostics preview layers.
 *
 * frame-graph 测试保持执行顺序不变，同时验证 hazard、dependency、schedule
 * 和 diagnostics preview 这些独立分析层。
 */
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

static fgfx_color_t read_pixel(const fgfx_surface_t *surface,
                               uint32_t x, uint32_t y)
{
  const uint8_t *pixel = surface->pixels + y * surface->stride + x * 4u;
  return rgba(pixel[0], pixel[1], pixel[2], pixel[3]);
}

static bool same_color(fgfx_color_t a, fgfx_color_t b)
{
  return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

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
  fgfx_rect_t tile_storage[32];
  fgfx_barrier_op_t barrier_storage[16];
  fgfx_render_pass_t pass_storage[8];
  fgfx_fallback_surface_t surface_storage[4];
  fgfx_composite_t composite_storage[4];
} frame_plan_storage_t;

typedef struct
{
  fgfx_frame_graph_hazard_plan_t plan;
  fgfx_frame_graph_resource_access_t accesses[16];
  fgfx_frame_graph_hazard_t hazards[8];
} hazard_plan_storage_t;

typedef struct
{
  fgfx_frame_graph_barrier_plan_t plan;
  fgfx_frame_graph_resource_transition_t transitions[16];
  fgfx_barrier_op_t barriers[32];
} graph_barrier_storage_t;

static void init_frame_plan_storage(frame_plan_storage_t *storage)
{
  assert(storage != NULL);
  memset(storage, 0, sizeof(*storage));
  fgfx_region_init(&storage->dirty, storage->dirty_storage,
                   sizeof(storage->dirty_storage) /
                   sizeof(storage->dirty_storage[0]));
  fgfx_region_init(&storage->tiles, storage->tile_storage,
                   sizeof(storage->tile_storage) /
                   sizeof(storage->tile_storage[0]));
  fgfx_barrier_plan_init(&storage->barriers, storage->barrier_storage,
                         sizeof(storage->barrier_storage) /
                         sizeof(storage->barrier_storage[0]));
  fgfx_render_pass_plan_init(&storage->passes, storage->pass_storage,
                             sizeof(storage->pass_storage) /
                             sizeof(storage->pass_storage[0]));
  fgfx_fallback_surface_plan_init(&storage->surfaces,
                                  storage->surface_storage,
                                  sizeof(storage->surface_storage) /
                                  sizeof(storage->surface_storage[0]));
  fgfx_composite_plan_init(&storage->composites, storage->composite_storage,
                           sizeof(storage->composite_storage) /
                           sizeof(storage->composite_storage[0]));
  fgfx_frame_plan_init(&storage->plan, &storage->dirty, &storage->tiles,
                       &storage->barriers);
  fgfx_frame_plan_set_pass_plan(&storage->plan, &storage->passes);
  fgfx_frame_plan_set_fallback_plans(&storage->plan, &storage->surfaces,
                                     &storage->composites);
}

static void init_hazard_plan_storage(hazard_plan_storage_t *storage)
{
  assert(storage != NULL);
  memset(storage, 0, sizeof(*storage));
  fgfx_frame_graph_hazard_plan_init(&storage->plan, storage->accesses,
                                    sizeof(storage->accesses) /
                                    sizeof(storage->accesses[0]),
                                    storage->hazards,
                                    sizeof(storage->hazards) /
                                    sizeof(storage->hazards[0]));
}

static void init_graph_barrier_storage(graph_barrier_storage_t *storage)
{
  assert(storage != NULL);
  memset(storage, 0, sizeof(*storage));
  fgfx_frame_graph_barrier_plan_init(&storage->plan, storage->transitions,
                                     sizeof(storage->transitions) /
                                     sizeof(storage->transitions[0]),
                                     storage->barriers,
                                     sizeof(storage->barriers) /
                                     sizeof(storage->barriers[0]));
}

static fgfx_caps_t frame_graph_blitter_caps(void)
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

static bool barrier_plan_has_op(const fgfx_barrier_plan_t *plan,
                                fgfx_barrier_op_t op)
{
  size_t i;

  if (plan == NULL || plan->ops == NULL)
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

static fgfx_status_t prepare_feedback_texture(fgfx_frame_graph_t *graph,
                                              size_t pass_index,
                                              fgfx_frame_graph_pass_t *pass,
                                              void *userdata)
{
  fgfx_texture_t *texture = (fgfx_texture_t *)userdata;

  (void)pass_index;
  (void)pass;
  assert(graph != NULL);
  assert(graph->pass_count == 2);
  return fgfx_texture_from_render_target(texture, graph->passes[0].target);
}

static fgfx_status_t prepare_append_fill(fgfx_frame_graph_t *graph,
                                         size_t pass_index,
                                         fgfx_frame_graph_pass_t *pass,
                                         void *userdata)
{
  (void)graph;
  (void)pass_index;
  (void)userdata;
  assert(pass != NULL);
  assert(pass->list != NULL);
  return fgfx_dl_fill_rect(pass->list, (fgfx_rect_t){0, 0, 2, 2},
                           rgba(1, 2, 3, 255), FGFX_BLEND_REPLACE);
}

static void test_offscreen_pass_feedback_and_stats(void)
{
  uint8_t offscreen_pixels[8 * 8 * 4];
  uint8_t final_pixels[16 * 16 * 4];
  fgfx_resource_entry_t entries[1];
  fgfx_resource_registry_t registry;
  fgfx_context_t ctx;
  fgfx_surface_t offscreen = make_surface(8, 8, offscreen_pixels);
  fgfx_surface_t final = make_surface(16, 16, final_pixels);
  fgfx_display_list_t offscreen_list;
  fgfx_display_list_t final_list;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  fgfx_resource_registry_init(&registry, entries, 1);
  assert(fgfx_resource_registry_register_render_target(&registry,
                                                       &offscreen,
                                                       0) == FGFX_OK);
  assert(offscreen.generation == 1u);

  assert(fgfx_display_list_init(&offscreen_list, 2) == FGFX_OK);
  assert(fgfx_display_list_init(&final_list, 2) == FGFX_OK);
  assert(fgfx_dl_clear(&offscreen_list, rgba(0, 0, 0, 0)) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&offscreen_list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(224, 32, 48, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_clear(&final_list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_blit(&final_list, &offscreen, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){4, 4, 8, 8}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &offscreen_list;
  passes[1].target = &final;
  passes[1].list = &final_list;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  assert(fgfx_frame_graph_validate(&graph) == FGFX_OK);
  fgfx_context_init(&ctx);
  assert(fgfx_context_render_frame_graph(&ctx, &graph) == FGFX_OK);
  assert(same_color(read_pixel(&final, 5, 5), rgba(224, 32, 48, 255)));
  assert(same_color(read_pixel(&final, 2, 2), rgba(0, 0, 0, 255)));
  assert(offscreen.generation == 2u);
  assert(entries[0].generation == 2u);
  assert(graph.stats.pass_count == 2u);
  assert(graph.stats.rendered_pass_count == 2u);
  assert(graph.stats.feedback_read_count == 1u);
  assert(graph.stats.resource_read_count == 1u);
  assert(graph.stats.resource_write_count == 2u);
  assert(graph.stats.hazard_count == 0u);
  assert(graph.stats.generation_sync_count == 1u);

  fgfx_display_list_deinit(&offscreen_list);
  fgfx_display_list_deinit(&final_list);
}

static void test_same_pass_feedback_rejected(void)
{
  uint8_t pixels[8 * 8 * 4];
  fgfx_surface_t target = make_surface(8, 8, pixels);
  fgfx_display_list_t list;
  fgfx_frame_graph_pass_t pass;
  fgfx_frame_graph_t graph;
  fgfx_context_t ctx;

  memset(pixels, 0, sizeof(pixels));
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &target, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){1, 1, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(&pass, 0, sizeof(pass));
  pass.target = &target;
  pass.list = &list;
  graph.passes = &pass;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));

  assert(fgfx_frame_graph_validate(&graph) == FGFX_ERR_UNSUPPORTED);
  fgfx_context_init(&ctx);
  assert(fgfx_context_render_frame_graph(&ctx, &graph) ==
         FGFX_ERR_UNSUPPORTED);
  assert(graph.stats.validation_failure_count == 1u);

  fgfx_display_list_deinit(&list);
}

static void test_hazard_plan_records_previous_feedback(void)
{
  uint8_t offscreen_pixels[4 * 4 * 4];
  uint8_t final_pixels[4 * 4 * 4];
  fgfx_surface_t offscreen = make_surface(4, 4, offscreen_pixels);
  fgfx_surface_t final = make_surface(4, 4, final_pixels);
  fgfx_display_list_t offscreen_list;
  fgfx_display_list_t final_list;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  fgfx_surface_set_resource(&offscreen, 55, 3);
  assert(fgfx_display_list_init(&offscreen_list, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&final_list, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&offscreen_list, rgba(0, 0, 0, 0)) == FGFX_OK);
  assert(fgfx_dl_blit(&final_list, &offscreen, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &offscreen_list;
  passes[1].target = &final;
  passes[1].list = &final_list;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));
  init_hazard_plan_storage(&hazards);

  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan, &graph) ==
         FGFX_OK);
  assert(hazards.plan.access_count == 3u);
  assert(hazards.plan.hazard_count == 0u);
  assert(hazards.accesses[2].kind == FGFX_FRAME_GRAPH_ACCESS_SOURCE_READ);
  assert(hazards.accesses[2].target_pass_index == 0u);
  assert(!hazards.accesses[2].anonymous);

  fgfx_display_list_deinit(&offscreen_list);
  fgfx_display_list_deinit(&final_list);
}

static void test_stale_generation_feedback_rejected(void)
{
  uint8_t offscreen_pixels[4 * 4 * 4];
  uint8_t final_pixels[4 * 4 * 4];
  fgfx_surface_t offscreen = make_surface(4, 4, offscreen_pixels);
  fgfx_surface_t stale;
  fgfx_surface_t final = make_surface(4, 4, final_pixels);
  fgfx_display_list_t offscreen_list;
  fgfx_display_list_t final_list;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  fgfx_surface_set_resource(&offscreen, 56, 4);
  stale = offscreen;
  stale.generation = 3;
  assert(fgfx_display_list_init(&offscreen_list, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&final_list, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&offscreen_list, rgba(0, 0, 0, 0)) == FGFX_OK);
  assert(fgfx_dl_blit(&final_list, &stale, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &offscreen_list;
  passes[1].target = &final;
  passes[1].list = &final_list;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));
  init_hazard_plan_storage(&hazards);

  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan, &graph) ==
         FGFX_ERR_UNSUPPORTED);
  assert(hazards.plan.hazard_count == 1u);
  assert(hazards.hazards[0].kind ==
         FGFX_FRAME_GRAPH_HAZARD_STALE_GENERATION);
  assert(hazards.hazards[0].expected_generation == 4u);
  assert(hazards.hazards[0].actual_generation == 3u);

  fgfx_display_list_deinit(&offscreen_list);
  fgfx_display_list_deinit(&final_list);
}

static void test_future_pass_feedback_rejected(void)
{
  uint8_t first_pixels[4 * 4 * 4];
  uint8_t future_pixels[4 * 4 * 4];
  fgfx_surface_t first = make_surface(4, 4, first_pixels);
  fgfx_surface_t future = make_surface(4, 4, future_pixels);
  fgfx_display_list_t first_list;
  fgfx_display_list_t future_list;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;

  memset(first_pixels, 0, sizeof(first_pixels));
  memset(future_pixels, 0, sizeof(future_pixels));
  fgfx_surface_set_resource(&future, 57, 1);
  assert(fgfx_display_list_init(&first_list, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&future_list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&first_list, &future, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);
  assert(fgfx_dl_clear(&future_list, rgba(0, 0, 0, 0)) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &first;
  passes[0].list = &first_list;
  passes[1].target = &future;
  passes[1].list = &future_list;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));
  init_hazard_plan_storage(&hazards);

  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan, &graph) ==
         FGFX_ERR_UNSUPPORTED);
  assert(hazards.plan.hazard_count == 1u);
  assert(hazards.hazards[0].kind ==
         FGFX_FRAME_GRAPH_HAZARD_FUTURE_PASS_READ);
  assert(hazards.hazards[0].target_pass_index == 1u);

  fgfx_display_list_deinit(&first_list);
  fgfx_display_list_deinit(&future_list);
}

static void test_anonymous_previous_feedback_records_diagnostic(void)
{
  uint8_t offscreen_pixels[4 * 4 * 4];
  uint8_t final_pixels[4 * 4 * 4];
  fgfx_surface_t offscreen = make_surface(4, 4, offscreen_pixels);
  fgfx_surface_t final = make_surface(4, 4, final_pixels);
  fgfx_display_list_t offscreen_list;
  fgfx_display_list_t final_list;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  assert(fgfx_display_list_init(&offscreen_list, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&final_list, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&offscreen_list, rgba(0, 0, 0, 0)) == FGFX_OK);
  assert(fgfx_dl_blit(&final_list, &offscreen, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &offscreen_list;
  passes[1].target = &final;
  passes[1].list = &final_list;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));
  init_hazard_plan_storage(&hazards);

  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan, &graph) ==
         FGFX_OK);
  assert(hazards.plan.hazard_count == 0u);
  assert(hazards.accesses[2].anonymous);

  fgfx_display_list_deinit(&offscreen_list);
  fgfx_display_list_deinit(&final_list);
}

static void test_hazard_plan_capacity_failure(void)
{
  uint8_t pixels[4 * 4 * 4];
  fgfx_surface_t target = make_surface(4, 4, pixels);
  fgfx_display_list_t list;
  fgfx_frame_graph_pass_t pass;
  fgfx_frame_graph_t graph;
  fgfx_frame_graph_hazard_plan_t hazards;

  memset(pixels, 0, sizeof(pixels));
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 0)) == FGFX_OK);

  memset(&pass, 0, sizeof(pass));
  pass.target = &target;
  pass.list = &list;
  graph.passes = &pass;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));
  fgfx_frame_graph_hazard_plan_init(&hazards, NULL, 0, NULL, 0);

  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards, &graph) ==
         FGFX_ERR_OVERFLOW);
  assert(hazards.access_overflow);

  fgfx_display_list_deinit(&list);
}

static void test_layer_workspace_required(void)
{
  uint8_t pixels[16 * 16 * 4];
  uint8_t workspace_pixels[16 * 16 * 4];
  fgfx_surface_t target = make_surface(16, 16, pixels);
  fgfx_display_list_t list;
  fgfx_frame_graph_pass_t pass;
  fgfx_frame_graph_t graph;
  fgfx_layer_workspace_t workspace;
  fgfx_context_t ctx;
  frame_plan_storage_t plan_storage;
  fgfx_frame_graph_pass_plan_t pass_plans[1];
  fgfx_frame_graph_plan_t graph_plan;

  memset(pixels, 0, sizeof(pixels));
  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){2, 2, 8, 8}, 128,
                             FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){2, 2, 8, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);

  memset(&pass, 0, sizeof(pass));
  pass.target = &target;
  pass.list = &list;
  graph.passes = &pass;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));
  assert(fgfx_frame_graph_validate(&graph) == FGFX_ERR_INVALID);
  init_frame_plan_storage(&plan_storage);
  pass_plans[0].plan = &plan_storage.plan;
  fgfx_frame_graph_plan_init(&graph_plan, pass_plans, 1);
  fgfx_context_init(&ctx);
  assert(fgfx_context_render_frame_graph_planned(&ctx, &graph, &graph_plan,
                                                 fgfx_soft_backend(),
                                                 NULL) == FGFX_ERR_INVALID);

  fgfx_layer_workspace_init(&workspace, workspace_pixels,
                            sizeof(workspace_pixels));
  pass.layer_workspace = &workspace;
  assert(fgfx_frame_graph_validate(&graph) == FGFX_OK);
  assert(fgfx_context_render_frame_graph(&ctx, &graph) == FGFX_OK);
  assert(graph.stats.rendered_pass_count == 1u);
  assert(fgfx_context_render_frame_graph_planned(&ctx, &graph, &graph_plan,
                                                 fgfx_soft_backend(),
                                                 NULL) == FGFX_OK);
  assert(graph_plan.stats.planned_pass_count == 1u);
  assert(graph_plan.stats.rendered_pass_count == 1u);

  fgfx_display_list_deinit(&list);
}

static void test_prepare_callback_refreshes_feedback_texture(void)
{
  uint8_t offscreen_pixels[4 * 4 * 4];
  uint8_t final_pixels[4 * 4 * 4];
  fgfx_resource_entry_t entries[1];
  fgfx_resource_registry_t registry;
  fgfx_surface_t offscreen = make_surface(4, 4, offscreen_pixels);
  fgfx_surface_t final = make_surface(4, 4, final_pixels);
  fgfx_texture_t texture;
  fgfx_display_list_t offscreen_list;
  fgfx_display_list_t final_list;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  fgfx_context_t ctx;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  memset(&texture, 0, sizeof(texture));
  fgfx_resource_registry_init(&registry, entries, 1);
  assert(fgfx_resource_registry_register_render_target(&registry,
                                                       &offscreen,
                                                       0) == FGFX_OK);

  assert(fgfx_display_list_init(&offscreen_list, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&final_list, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&offscreen_list, rgba(8, 9, 10, 255)) == FGFX_OK);
  assert(fgfx_dl_clear(&final_list, rgba(0, 0, 0, 255)) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &offscreen_list;
  passes[1].target = &final;
  passes[1].list = &final_list;
  passes[1].prepare = prepare_feedback_texture;
  passes[1].userdata = &texture;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  fgfx_context_init(&ctx);
  assert(fgfx_context_render_frame_graph(&ctx, &graph) == FGFX_OK);
  assert(texture.surface == &offscreen);
  assert(texture.resource_id == offscreen.resource_id);
  assert(texture.generation == offscreen.generation);

  fgfx_display_list_deinit(&offscreen_list);
  fgfx_display_list_deinit(&final_list);
}

static void test_prepare_callback_can_mutate_pass_list(void)
{
  uint8_t pixels[4 * 4 * 4];
  fgfx_surface_t target = make_surface(4, 4, pixels);
  fgfx_display_list_t list;
  fgfx_frame_graph_pass_t pass;
  fgfx_frame_graph_t graph;
  fgfx_context_t ctx;

  memset(pixels, 0, sizeof(pixels));
  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);

  memset(&pass, 0, sizeof(pass));
  pass.target = &target;
  pass.list = &list;
  pass.prepare = prepare_append_fill;
  graph.passes = &pass;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));

  fgfx_context_init(&ctx);
  assert(fgfx_context_render_frame_graph(&ctx, &graph) == FGFX_OK);
  assert(same_color(read_pixel(&target, 0, 0), rgba(1, 2, 3, 255)));

  fgfx_display_list_deinit(&list);
}

static void test_prepared_plan_does_not_run_prepare(void)
{
  uint8_t pixels[4 * 4 * 4];
  fgfx_surface_t target = make_surface(4, 4, pixels);
  fgfx_display_list_t list;
  fgfx_frame_graph_pass_t pass;
  fgfx_frame_graph_t graph;
  frame_plan_storage_t storage;
  fgfx_frame_graph_pass_plan_t pass_plans[1];
  fgfx_frame_graph_plan_t graph_plan;

  memset(pixels, 0, sizeof(pixels));
  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);

  memset(&pass, 0, sizeof(pass));
  pass.target = &target;
  pass.list = &list;
  pass.prepare = prepare_append_fill;
  graph.passes = &pass;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_frame_plan_storage(&storage);
  pass_plans[0].plan = &storage.plan;
  fgfx_frame_graph_plan_init(&graph_plan, pass_plans, 1);
  assert(fgfx_frame_graph_plan_build_prepared(&graph_plan, &graph,
                                              fgfx_soft_backend(),
                                              NULL) == FGFX_OK);
  assert(graph_plan.stats.pass_count == 1u);
  assert(graph_plan.stats.planned_pass_count == 1u);
  assert(graph_plan.count == 1u);
  assert(list.count == 1u);

  fgfx_display_list_deinit(&list);
}

static void test_planned_render_runs_prepare_and_aggregates_plan(void)
{
  uint8_t offscreen_pixels[8 * 8 * 4];
  uint8_t final_pixels[16 * 16 * 4];
  fgfx_resource_entry_t entries[1];
  fgfx_resource_registry_t registry;
  fgfx_context_t ctx;
  fgfx_surface_t offscreen = make_surface(8, 8, offscreen_pixels);
  fgfx_surface_t final = make_surface(16, 16, final_pixels);
  fgfx_texture_t texture;
  fgfx_display_list_t offscreen_list;
  fgfx_display_list_t final_list;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  frame_plan_storage_t storage0;
  frame_plan_storage_t storage1;
  hazard_plan_storage_t hazards;
  fgfx_frame_graph_pass_plan_t pass_plans[2];
  fgfx_frame_graph_plan_t graph_plan;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  memset(&texture, 0, sizeof(texture));
  fgfx_resource_registry_init(&registry, entries, 1);
  assert(fgfx_resource_registry_register_render_target(&registry,
                                                       &offscreen,
                                                       0) == FGFX_OK);

  assert(fgfx_display_list_init(&offscreen_list, 2) == FGFX_OK);
  assert(fgfx_display_list_init(&final_list, 2) == FGFX_OK);
  assert(fgfx_dl_clear(&offscreen_list, rgba(0, 0, 0, 0)) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&offscreen_list, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(224, 32, 48, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_clear(&final_list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_blit(&final_list, &offscreen, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){4, 4, 8, 8}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &offscreen_list;
  passes[1].target = &final;
  passes[1].list = &final_list;
  passes[1].prepare = prepare_feedback_texture;
  passes[1].userdata = &texture;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_frame_plan_storage(&storage0);
  init_frame_plan_storage(&storage1);
  pass_plans[0].plan = &storage0.plan;
  pass_plans[1].plan = &storage1.plan;
  init_hazard_plan_storage(&hazards);
  fgfx_frame_graph_plan_init(&graph_plan, pass_plans, 2);
  fgfx_frame_graph_plan_set_hazard_plan(&graph_plan, &hazards.plan);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render_frame_graph_planned(&ctx, &graph, &graph_plan,
                                                 fgfx_soft_backend(),
                                                 NULL) == FGFX_OK);
  assert(graph_plan.stats.pass_count == 2u);
  assert(graph_plan.stats.planned_pass_count == 2u);
  assert(graph_plan.stats.rendered_pass_count == 2u);
  assert(graph_plan.stats.feedback_read_count == 1u);
  assert(graph_plan.stats.resource_read_count == 1u);
  assert(graph_plan.stats.resource_write_count == 2u);
  assert(graph_plan.stats.hazard_count == 0u);
  assert(graph_plan.stats.same_pass_feedback_count == 0u);
  assert(graph_plan.stats.future_feedback_count == 0u);
  assert(graph_plan.stats.stale_feedback_count == 0u);
  assert(graph_plan.stats.anonymous_feedback_count == 0u);
  assert(graph_plan.stats.generation_sync_count == 1u);
  assert(hazards.plan.access_count >= 3u);
  assert(hazards.plan.hazard_count == 0u);
  assert(graph_plan.stats.cost.cpu_cycles > 0u);
  assert(graph_plan.stats.outcomes.software_op > 0u);
  assert(graph_plan.count == 2u);
  assert(texture.surface == &offscreen);
  assert(texture.generation == offscreen.generation);
  assert(same_color(read_pixel(&final, 5, 5), rgba(224, 32, 48, 255)));

  fgfx_display_list_deinit(&offscreen_list);
  fgfx_display_list_deinit(&final_list);
}

static void test_planned_render_rejects_same_pass_feedback(void)
{
  uint8_t pixels[8 * 8 * 4];
  fgfx_surface_t target = make_surface(8, 8, pixels);
  fgfx_display_list_t list;
  fgfx_frame_graph_pass_t pass;
  fgfx_frame_graph_t graph;
  fgfx_context_t ctx;
  frame_plan_storage_t storage;
  fgfx_frame_graph_pass_plan_t pass_plans[1];
  fgfx_frame_graph_plan_t graph_plan;

  memset(pixels, 0, sizeof(pixels));
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &target, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){1, 1, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(&pass, 0, sizeof(pass));
  pass.target = &target;
  pass.list = &list;
  graph.passes = &pass;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_frame_plan_storage(&storage);
  pass_plans[0].plan = &storage.plan;
  fgfx_frame_graph_plan_init(&graph_plan, pass_plans, 1);
  fgfx_context_init(&ctx);
  assert(fgfx_context_render_frame_graph_planned(&ctx, &graph, &graph_plan,
                                                 fgfx_soft_backend(),
                                                 NULL) ==
         FGFX_ERR_UNSUPPORTED);
  assert(graph.stats.validation_failure_count == 1u);
  assert(graph_plan.stats.validation_failure_count == 1u);

  fgfx_display_list_deinit(&list);
}

static void test_graph_plan_capacity_failure(void)
{
  uint8_t pixels0[4 * 4 * 4];
  uint8_t pixels1[4 * 4 * 4];
  fgfx_surface_t target0 = make_surface(4, 4, pixels0);
  fgfx_surface_t target1 = make_surface(4, 4, pixels1);
  fgfx_display_list_t list0;
  fgfx_display_list_t list1;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  frame_plan_storage_t storage;
  fgfx_frame_graph_pass_plan_t pass_plans[1];
  fgfx_frame_graph_plan_t graph_plan;

  memset(pixels0, 0, sizeof(pixels0));
  memset(pixels1, 0, sizeof(pixels1));
  assert(fgfx_display_list_init(&list0, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&list1, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&list0, rgba(1, 2, 3, 255)) == FGFX_OK);
  assert(fgfx_dl_clear(&list1, rgba(4, 5, 6, 255)) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &target0;
  passes[0].list = &list0;
  passes[1].target = &target1;
  passes[1].list = &list1;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_frame_plan_storage(&storage);
  pass_plans[0].plan = &storage.plan;
  fgfx_frame_graph_plan_init(&graph_plan, pass_plans, 1);
  assert(fgfx_frame_graph_plan_build_prepared(&graph_plan, &graph,
                                              fgfx_soft_backend(),
                                              NULL) == FGFX_ERR_INVALID);
  assert(graph_plan.stats.validation_failure_count == 1u);

  fgfx_display_list_deinit(&list0);
  fgfx_display_list_deinit(&list1);
}

static void test_graph_barrier_flushes_cpu_write_for_native_read(void)
{
  uint8_t offscreen_pixels[8 * 8 * 4];
  uint8_t final_pixels[8 * 8 * 4];
  fgfx_surface_t offscreen = make_surface(8, 8, offscreen_pixels);
  fgfx_surface_t final = make_surface(8, 8, final_pixels);
  fgfx_display_list_t list0;
  fgfx_display_list_t list1;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  frame_plan_storage_t storage0;
  frame_plan_storage_t storage1;
  hazard_plan_storage_t hazards;
  graph_barrier_storage_t graph_barriers;
  fgfx_frame_graph_pass_plan_t pass_plans[2];
  fgfx_frame_graph_plan_t graph_plan;
  fgfx_blitter2d_backend_t backend;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  assert(fgfx_display_list_init(&list0, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&list1, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list0, (fgfx_rect_t){0, 0, 8, 8},
                               rgba(1, 2, 3, 255),
                               rgba(4, 5, 6, 255), false,
                               FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_blit(&list1, &offscreen, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){0, 0, 8, 8}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &list0;
  passes[1].target = &final;
  passes[1].list = &list1;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_frame_plan_storage(&storage0);
  init_frame_plan_storage(&storage1);
  init_hazard_plan_storage(&hazards);
  init_graph_barrier_storage(&graph_barriers);
  pass_plans[0].plan = &storage0.plan;
  pass_plans[1].plan = &storage1.plan;
  fgfx_frame_graph_plan_init(&graph_plan, pass_plans, 2);
  fgfx_frame_graph_plan_set_hazard_plan(&graph_plan, &hazards.plan);
  fgfx_frame_graph_plan_set_barrier_plan(&graph_plan, &graph_barriers.plan);
  fgfx_blitter2d_backend_init(&backend, NULL, frame_graph_blitter_caps());

  assert(fgfx_frame_graph_plan_build_prepared(
           &graph_plan, &graph, fgfx_blitter2d_backend_as_backend(&backend),
           NULL) == FGFX_OK);
  assert(graph_barriers.plan.transition_count >= 3u);
  assert(graph_barriers.plan.barriers.count >= 2u);
  assert(barrier_plan_has_op(&graph_barriers.plan.barriers,
                             FGFX_BARRIER_FLUSH_CPU));
  assert(barrier_plan_has_op(&graph_barriers.plan.barriers,
                             FGFX_BARRIER_OWNERSHIP_TRANSFER));
  assert(graph_plan.stats.graph_barrier_count ==
         graph_barriers.plan.barriers.count);
  assert(graph_plan.stats.resource_transition_count ==
         graph_barriers.plan.transition_count);
  assert(graph_plan.stats.resource_read_count == 1u);
  assert(graph_plan.stats.resource_write_count == 2u);
  assert(graph_plan.stats.feedback_read_count == 1u);
  assert(graph_plan.stats.anonymous_feedback_count == 1u);
  assert(!graph_plan.stats.hazard_overflow);
  assert(!graph_plan.stats.graph_barrier_overflow);
  {
    const fgfx_frame_graph_resource_transition_t *transition = NULL;
    size_t i;

    for (i = 0; i < graph_barriers.plan.transition_count; i++)
      {
        if (graph_barriers.plan.transitions[i].target_pass_index == 0u &&
            graph_barriers.plan.transitions[i].barrier_count > 0u)
          {
            transition = &graph_barriers.plan.transitions[i];
            break;
          }
      }

    assert(transition != NULL);
    assert(transition->pass_index == 1u);
    assert(transition->desired_access == FGFX_SURFACE_GPU_READ);
    assert(transition->barrier_first == 0u);
    assert(transition->barrier_count == 2u);
    assert(graph_barriers.plan.barriers.ops[0] == FGFX_BARRIER_FLUSH_CPU);
    assert(graph_barriers.plan.barriers.ops[1] ==
           FGFX_BARRIER_OWNERSHIP_TRANSFER);
  }

  fgfx_display_list_deinit(&list0);
  fgfx_display_list_deinit(&list1);
}

static void test_graph_barrier_waits_for_gpu_write_before_software_read(void)
{
  uint8_t offscreen_pixels[8 * 8 * 4];
  uint8_t final_pixels[8 * 8 * 4];
  fgfx_surface_t offscreen = make_surface(8, 8, offscreen_pixels);
  fgfx_surface_t final = make_surface(8, 8, final_pixels);
  fgfx_display_list_t list0;
  fgfx_display_list_t list1;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  frame_plan_storage_t storage0;
  frame_plan_storage_t storage1;
  hazard_plan_storage_t hazards;
  graph_barrier_storage_t graph_barriers;
  fgfx_frame_graph_pass_plan_t pass_plans[2];
  fgfx_frame_graph_plan_t graph_plan;
  fgfx_blitter2d_backend_t backend;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  assert(fgfx_display_list_init(&list0, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&list1, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list0, (fgfx_rect_t){0, 0, 8, 8},
                           rgba(20, 30, 40, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list1, &offscreen, (fgfx_rect_t){0, 0, 8, 8},
                            (fgfx_rect_t){0, 0, 8, 8},
                            rgba(200, 10, 20, 255),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &list0;
  passes[1].target = &final;
  passes[1].list = &list1;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_frame_plan_storage(&storage0);
  init_frame_plan_storage(&storage1);
  init_hazard_plan_storage(&hazards);
  init_graph_barrier_storage(&graph_barriers);
  pass_plans[0].plan = &storage0.plan;
  pass_plans[1].plan = &storage1.plan;
  fgfx_frame_graph_plan_init(&graph_plan, pass_plans, 2);
  fgfx_frame_graph_plan_set_hazard_plan(&graph_plan, &hazards.plan);
  fgfx_frame_graph_plan_set_barrier_plan(&graph_plan, &graph_barriers.plan);
  fgfx_blitter2d_backend_init(&backend, NULL, frame_graph_blitter_caps());

  assert(fgfx_frame_graph_plan_build_prepared(
           &graph_plan, &graph, fgfx_blitter2d_backend_as_backend(&backend),
           NULL) == FGFX_OK);
  assert(barrier_plan_has_op(&graph_barriers.plan.barriers,
                             FGFX_BARRIER_WAIT_GPU));
  assert(barrier_plan_has_op(&graph_barriers.plan.barriers,
                             FGFX_BARRIER_INVALIDATE_CPU));
  assert(barrier_plan_has_op(&graph_barriers.plan.barriers,
                             FGFX_BARRIER_OWNERSHIP_TRANSFER));
  assert(graph_plan.stats.graph_barrier_count ==
         graph_barriers.plan.barriers.count);
  assert(graph_plan.stats.resource_transition_count ==
         graph_barriers.plan.transition_count);
  assert(graph_plan.stats.resource_read_count == 1u);
  assert(graph_plan.stats.resource_write_count == 2u);
  assert(graph_plan.stats.feedback_read_count == 1u);
  assert(graph_plan.stats.anonymous_feedback_count == 1u);

  fgfx_display_list_deinit(&list0);
  fgfx_display_list_deinit(&list1);
}

static void test_graph_barrier_capacity_failure(void)
{
  uint8_t offscreen_pixels[8 * 8 * 4];
  uint8_t final_pixels[8 * 8 * 4];
  fgfx_surface_t offscreen = make_surface(8, 8, offscreen_pixels);
  fgfx_surface_t final = make_surface(8, 8, final_pixels);
  fgfx_display_list_t list0;
  fgfx_display_list_t list1;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  frame_plan_storage_t storage0;
  frame_plan_storage_t storage1;
  hazard_plan_storage_t hazards;
  fgfx_frame_graph_resource_transition_t transitions[1];
  fgfx_barrier_op_t barrier_ops[1];
  fgfx_frame_graph_barrier_plan_t graph_barriers;
  fgfx_frame_graph_pass_plan_t pass_plans[2];
  fgfx_frame_graph_plan_t graph_plan;
  fgfx_blitter2d_backend_t backend;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  assert(fgfx_display_list_init(&list0, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&list1, 1) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list0, (fgfx_rect_t){0, 0, 8, 8},
                               rgba(1, 2, 3, 255),
                               rgba(4, 5, 6, 255), false,
                               FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_blit(&list1, &offscreen, (fgfx_rect_t){0, 0, 8, 8},
                      (fgfx_rect_t){0, 0, 8, 8}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &list0;
  passes[1].target = &final;
  passes[1].list = &list1;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_frame_plan_storage(&storage0);
  init_frame_plan_storage(&storage1);
  init_hazard_plan_storage(&hazards);
  fgfx_frame_graph_barrier_plan_init(&graph_barriers, transitions,
                                     sizeof(transitions) /
                                     sizeof(transitions[0]),
                                     barrier_ops,
                                     sizeof(barrier_ops) /
                                     sizeof(barrier_ops[0]));
  pass_plans[0].plan = &storage0.plan;
  pass_plans[1].plan = &storage1.plan;
  fgfx_frame_graph_plan_init(&graph_plan, pass_plans, 2);
  fgfx_frame_graph_plan_set_hazard_plan(&graph_plan, &hazards.plan);
  fgfx_frame_graph_plan_set_barrier_plan(&graph_plan, &graph_barriers);
  fgfx_blitter2d_backend_init(&backend, NULL, frame_graph_blitter_caps());

  {
    fgfx_status_t ret = fgfx_frame_graph_plan_build_prepared(
           &graph_plan, &graph, fgfx_blitter2d_backend_as_backend(&backend),
           NULL);
    assert(ret == FGFX_ERR_OVERFLOW);
  }
  assert(graph_barriers.transition_overflow || graph_barriers.barriers.overflow);
  assert(graph_plan.stats.graph_barrier_overflow);
  assert(graph_plan.stats.validation_failure_count == 1u);

  fgfx_display_list_deinit(&list0);
  fgfx_display_list_deinit(&list1);
}

static void test_dependency_plan_records_previous_feedback_and_schedule(void)
{
  uint8_t offscreen_pixels[4 * 4 * 4];
  uint8_t final_pixels[4 * 4 * 4];
  fgfx_surface_t offscreen = make_surface(4, 4, offscreen_pixels);
  fgfx_surface_t final = make_surface(4, 4, final_pixels);
  fgfx_display_list_t list0;
  fgfx_display_list_t list1;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;
  fgfx_frame_graph_dependency_t deps[2];
  uint32_t schedule[2];
  fgfx_frame_graph_dependency_plan_t plan;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  fgfx_surface_set_resource(&offscreen, 301, 7);
  assert(fgfx_display_list_init(&list0, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&list1, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&list0, rgba(1, 2, 3, 255)) == FGFX_OK);
  assert(fgfx_dl_blit(&list1, &offscreen, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &list0;
  passes[1].target = &final;
  passes[1].list = &list1;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_hazard_plan_storage(&hazards);
  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan,
                                                   &graph) == FGFX_OK);
  fgfx_frame_graph_dependency_plan_init(&plan, deps, 2, schedule, 2);
  assert(fgfx_frame_graph_build_dependencies_prepared(
           &plan, &graph, &hazards.plan) == FGFX_OK);

  assert(plan.dependency_count == 1);
  assert(plan.dependencies[0].producer_pass_index == 0);
  assert(plan.dependencies[0].consumer_pass_index == 1);
  assert(plan.dependencies[0].resource_id == 301);
  assert(plan.dependencies[0].generation == 7);
  assert(!plan.dependencies[0].anonymous);
  assert(plan.dependencies[0].access_index < hazards.plan.access_count);
  assert(plan.dependencies[0].command_kind ==
         hazards.plan.accesses[plan.dependencies[0].access_index].command_kind);
  assert(plan.schedule_count == 2);
  assert(plan.schedule[0] == 0 && plan.schedule[1] == 1);
  assert(!plan.dependency_overflow);
  assert(!plan.schedule_overflow);

  fgfx_frame_graph_dependency_plan_clear(&plan);
  assert(plan.dependency_count == 0 && plan.schedule_count == 0);

  fgfx_display_list_deinit(&list0);
  fgfx_display_list_deinit(&list1);
}

static void test_dependency_plan_records_anonymous_feedback(void)
{
  uint8_t offscreen_pixels[4 * 4 * 4];
  uint8_t final_pixels[4 * 4 * 4];
  fgfx_surface_t offscreen = make_surface(4, 4, offscreen_pixels);
  fgfx_surface_t final = make_surface(4, 4, final_pixels);
  fgfx_surface_t anonymous_source;
  fgfx_display_list_t list0;
  fgfx_display_list_t list1;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;
  fgfx_frame_graph_dependency_t deps[1];
  uint32_t schedule[2];
  fgfx_frame_graph_dependency_plan_t plan;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  anonymous_source = offscreen;
  assert(fgfx_display_list_init(&list0, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&list1, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&list0, rgba(1, 2, 3, 255)) == FGFX_OK);
  assert(fgfx_dl_blit(&list1, &anonymous_source,
                      (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &list0;
  passes[1].target = &final;
  passes[1].list = &list1;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_hazard_plan_storage(&hazards);
  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan,
                                                   &graph) == FGFX_OK);
  fgfx_frame_graph_dependency_plan_init(&plan, deps, 1, schedule, 2);
  assert(fgfx_frame_graph_build_dependencies_prepared(
           &plan, &graph, &hazards.plan) == FGFX_OK);

  assert(plan.dependency_count == 1);
  assert(plan.dependencies[0].producer_pass_index == 0);
  assert(plan.dependencies[0].consumer_pass_index == 1);
  assert(plan.dependencies[0].resource_id == 0);
  assert(plan.dependencies[0].anonymous);
  assert(plan.schedule_count == 2);
  assert(plan.schedule[0] == 0 && plan.schedule[1] == 1);

  fgfx_display_list_deinit(&list0);
  fgfx_display_list_deinit(&list1);
}

static void test_dependency_plan_ignores_external_reads(void)
{
  uint8_t source_pixels[4 * 4 * 4];
  uint8_t target_pixels[4 * 4 * 4];
  fgfx_surface_t source = make_surface(4, 4, source_pixels);
  fgfx_surface_t target = make_surface(4, 4, target_pixels);
  fgfx_display_list_t list;
  fgfx_frame_graph_pass_t pass;
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;
  fgfx_frame_graph_dependency_t deps[1];
  uint32_t schedule[1];
  fgfx_frame_graph_dependency_plan_t plan;

  memset(source_pixels, 0, sizeof(source_pixels));
  memset(target_pixels, 0, sizeof(target_pixels));
  fgfx_surface_set_resource(&source, 401, 1);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(&pass, 0, sizeof(pass));
  pass.target = &target;
  pass.list = &list;
  graph.passes = &pass;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_hazard_plan_storage(&hazards);
  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan,
                                                   &graph) == FGFX_OK);
  fgfx_frame_graph_dependency_plan_init(&plan, deps, 1, schedule, 1);
  assert(fgfx_frame_graph_build_dependencies_prepared(
           &plan, &graph, &hazards.plan) == FGFX_OK);
  assert(plan.dependency_count == 0);
  assert(plan.schedule_count == 1 && plan.schedule[0] == 0);

  fgfx_display_list_deinit(&list);
}

static void test_dependency_plan_capacity_failures(void)
{
  uint8_t offscreen_pixels[4 * 4 * 4];
  uint8_t final_pixels[4 * 4 * 4];
  fgfx_surface_t offscreen = make_surface(4, 4, offscreen_pixels);
  fgfx_surface_t final = make_surface(4, 4, final_pixels);
  fgfx_display_list_t list0;
  fgfx_display_list_t list1;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;
  fgfx_frame_graph_dependency_t deps[1];
  uint32_t schedule[2];
  fgfx_frame_graph_dependency_plan_t plan;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  fgfx_surface_set_resource(&offscreen, 501, 1);
  assert(fgfx_display_list_init(&list0, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&list1, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&list0, rgba(1, 2, 3, 255)) == FGFX_OK);
  assert(fgfx_dl_blit(&list1, &offscreen, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &list0;
  passes[1].target = &final;
  passes[1].list = &list1;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_hazard_plan_storage(&hazards);
  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan,
                                                   &graph) == FGFX_OK);

  fgfx_frame_graph_dependency_plan_init(&plan, NULL, 0, schedule, 2);
  assert(fgfx_frame_graph_build_dependencies_prepared(
           &plan, &graph, &hazards.plan) == FGFX_ERR_OVERFLOW);
  assert(plan.dependency_overflow);

  fgfx_frame_graph_dependency_plan_init(&plan, deps, 1, schedule, 1);
  assert(fgfx_frame_graph_build_dependencies_prepared(
           &plan, &graph, &hazards.plan) == FGFX_ERR_OVERFLOW);
  assert(plan.dependency_count == 1);
  assert(plan.schedule_overflow);

  fgfx_display_list_deinit(&list0);
  fgfx_display_list_deinit(&list1);
}

static void test_dependency_plan_rejects_hazardous_graph(void)
{
  uint8_t pixels[4 * 4 * 4];
  fgfx_surface_t target = make_surface(4, 4, pixels);
  fgfx_surface_t source;
  fgfx_display_list_t list;
  fgfx_frame_graph_pass_t pass;
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;
  fgfx_frame_graph_dependency_t deps[1];
  uint32_t schedule[1];
  fgfx_frame_graph_dependency_plan_t plan;

  memset(pixels, 0, sizeof(pixels));
  fgfx_surface_set_resource(&target, 601, 1);
  source = target;
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(&pass, 0, sizeof(pass));
  pass.target = &target;
  pass.list = &list;
  graph.passes = &pass;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_hazard_plan_storage(&hazards);
  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan,
                                                   &graph) ==
         FGFX_ERR_UNSUPPORTED);
  assert(hazards.plan.hazard_count == 1);
  fgfx_frame_graph_dependency_plan_init(&plan, deps, 1, schedule, 1);
  assert(fgfx_frame_graph_build_dependencies_prepared(
           &plan, &graph, &hazards.plan) == FGFX_ERR_UNSUPPORTED);

  fgfx_display_list_deinit(&list);
}

static void test_schedule_preview_orders_previous_feedback_dependency(void)
{
  uint8_t offscreen_pixels[4 * 4 * 4];
  uint8_t final_pixels[4 * 4 * 4];
  fgfx_surface_t offscreen = make_surface(4, 4, offscreen_pixels);
  fgfx_surface_t final = make_surface(4, 4, final_pixels);
  fgfx_display_list_t list0;
  fgfx_display_list_t list1;
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;
  fgfx_frame_graph_dependency_t deps[1];
  uint32_t dep_schedule[2];
  fgfx_frame_graph_dependency_plan_t dependencies;
  fgfx_frame_graph_schedule_step_t steps[2];
  uint32_t scratch[2];
  fgfx_frame_graph_schedule_plan_t schedule;

  memset(offscreen_pixels, 0, sizeof(offscreen_pixels));
  memset(final_pixels, 0, sizeof(final_pixels));
  fgfx_surface_set_resource(&offscreen, 701, 1);
  assert(fgfx_display_list_init(&list0, 1) == FGFX_OK);
  assert(fgfx_display_list_init(&list1, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&list0, rgba(1, 2, 3, 255)) == FGFX_OK);
  assert(fgfx_dl_blit(&list1, &offscreen, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(passes, 0, sizeof(passes));
  passes[0].target = &offscreen;
  passes[0].list = &list0;
  passes[1].target = &final;
  passes[1].list = &list1;
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_hazard_plan_storage(&hazards);
  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan,
                                                   &graph) == FGFX_OK);
  fgfx_frame_graph_dependency_plan_init(&dependencies, deps, 1,
                                        dep_schedule, 2);
  assert(fgfx_frame_graph_build_dependencies_prepared(
           &dependencies, &graph, &hazards.plan) == FGFX_OK);
  fgfx_frame_graph_schedule_plan_init(&schedule, steps, 2, scratch, 2);
  assert(fgfx_frame_graph_build_schedule_prepared(
           &schedule, &graph, &dependencies) == FGFX_OK);

  assert(schedule.step_count == 2);
  assert(schedule.steps[0].pass_index == 0);
  assert(schedule.steps[0].dependency_count == 0);
  assert(schedule.steps[1].pass_index == 1);
  assert(schedule.steps[1].dependency_count == 1);
  assert(schedule.scratch_count == 2);
  assert(!schedule.dependency_overflow);
  assert(!schedule.schedule_overflow);
  assert(!schedule.scratch_overflow);
  assert(!schedule.cycle_detected);

  fgfx_frame_graph_schedule_plan_clear(&schedule);
  assert(schedule.step_count == 0 && schedule.scratch_count == 0);

  fgfx_display_list_deinit(&list0);
  fgfx_display_list_deinit(&list1);
}

static void test_schedule_preview_preserves_independent_order(void)
{
  fgfx_frame_graph_pass_t passes[3];
  fgfx_frame_graph_t graph;
  fgfx_frame_graph_dependency_plan_t dependencies;
  fgfx_frame_graph_schedule_step_t steps[3];
  uint32_t scratch[3];
  fgfx_frame_graph_schedule_plan_t schedule;

  memset(passes, 0, sizeof(passes));
  graph.passes = passes;
  graph.pass_count = 3;
  memset(&graph.stats, 0, sizeof(graph.stats));

  fgfx_frame_graph_dependency_plan_init(&dependencies, NULL, 0, NULL, 0);
  fgfx_frame_graph_schedule_plan_init(&schedule, steps, 3, scratch, 3);
  assert(fgfx_frame_graph_build_schedule_prepared(
           &schedule, &graph, &dependencies) == FGFX_OK);

  assert(schedule.step_count == 3);
  assert(schedule.steps[0].pass_index == 0);
  assert(schedule.steps[1].pass_index == 1);
  assert(schedule.steps[2].pass_index == 2);
  assert(schedule.steps[0].dependency_count == 0);
  assert(schedule.steps[1].dependency_count == 0);
  assert(schedule.steps[2].dependency_count == 0);
}

static void test_schedule_preview_tracks_multiple_producers(void)
{
  fgfx_frame_graph_pass_t passes[3];
  fgfx_frame_graph_t graph;
  fgfx_frame_graph_dependency_t deps[2];
  fgfx_frame_graph_dependency_plan_t dependencies;
  fgfx_frame_graph_schedule_step_t steps[3];
  uint32_t scratch[3];
  fgfx_frame_graph_schedule_plan_t schedule;

  memset(passes, 0, sizeof(passes));
  graph.passes = passes;
  graph.pass_count = 3;
  memset(&graph.stats, 0, sizeof(graph.stats));
  memset(deps, 0, sizeof(deps));
  deps[0].producer_pass_index = 0;
  deps[0].consumer_pass_index = 2;
  deps[1].producer_pass_index = 1;
  deps[1].consumer_pass_index = 2;

  fgfx_frame_graph_dependency_plan_init(&dependencies, deps, 2, NULL, 0);
  dependencies.dependency_count = 2;
  fgfx_frame_graph_schedule_plan_init(&schedule, steps, 3, scratch, 3);
  assert(fgfx_frame_graph_build_schedule_prepared(
           &schedule, &graph, &dependencies) == FGFX_OK);

  assert(schedule.step_count == 3);
  assert(schedule.steps[0].pass_index == 0);
  assert(schedule.steps[1].pass_index == 1);
  assert(schedule.steps[2].pass_index == 2);
  assert(schedule.steps[2].dependency_count == 2);
}

static void test_schedule_preview_ignores_external_reads(void)
{
  uint8_t source_pixels[4 * 4 * 4];
  uint8_t target_pixels[4 * 4 * 4];
  fgfx_surface_t source = make_surface(4, 4, source_pixels);
  fgfx_surface_t target = make_surface(4, 4, target_pixels);
  fgfx_display_list_t list;
  fgfx_frame_graph_pass_t pass;
  fgfx_frame_graph_t graph;
  hazard_plan_storage_t hazards;
  fgfx_frame_graph_dependency_t deps[1];
  uint32_t dep_schedule[1];
  fgfx_frame_graph_dependency_plan_t dependencies;
  fgfx_frame_graph_schedule_step_t steps[1];
  uint32_t scratch[1];
  fgfx_frame_graph_schedule_plan_t schedule;

  memset(source_pixels, 0, sizeof(source_pixels));
  memset(target_pixels, 0, sizeof(target_pixels));
  fgfx_surface_set_resource(&source, 801, 1);
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &source, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){0, 0, 4, 4}, FGFX_FILTER_NEAREST,
                      FGFX_BLEND_REPLACE, FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  memset(&pass, 0, sizeof(pass));
  pass.target = &target;
  pass.list = &list;
  graph.passes = &pass;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_hazard_plan_storage(&hazards);
  assert(fgfx_frame_graph_analyze_hazards_prepared(&hazards.plan,
                                                   &graph) == FGFX_OK);
  fgfx_frame_graph_dependency_plan_init(&dependencies, deps, 1,
                                        dep_schedule, 1);
  assert(fgfx_frame_graph_build_dependencies_prepared(
           &dependencies, &graph, &hazards.plan) == FGFX_OK);
  fgfx_frame_graph_schedule_plan_init(&schedule, steps, 1, scratch, 1);
  assert(fgfx_frame_graph_build_schedule_prepared(
           &schedule, &graph, &dependencies) == FGFX_OK);

  assert(dependencies.dependency_count == 0);
  assert(schedule.step_count == 1);
  assert(schedule.steps[0].pass_index == 0);
  assert(schedule.steps[0].dependency_count == 0);

  fgfx_display_list_deinit(&list);
}

static void test_schedule_preview_capacity_failures(void)
{
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  fgfx_frame_graph_dependency_plan_t dependencies;
  fgfx_frame_graph_schedule_step_t steps[2];
  uint32_t scratch[2];
  fgfx_frame_graph_schedule_plan_t schedule;

  memset(passes, 0, sizeof(passes));
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));
  fgfx_frame_graph_dependency_plan_init(&dependencies, NULL, 0, NULL, 0);

  fgfx_frame_graph_schedule_plan_init(&schedule, steps, 1, scratch, 2);
  assert(fgfx_frame_graph_build_schedule_prepared(
           &schedule, &graph, &dependencies) == FGFX_ERR_OVERFLOW);
  assert(schedule.schedule_overflow);

  fgfx_frame_graph_schedule_plan_init(&schedule, steps, 2, scratch, 1);
  assert(fgfx_frame_graph_build_schedule_prepared(
           &schedule, &graph, &dependencies) == FGFX_ERR_OVERFLOW);
  assert(schedule.scratch_overflow);
}

static void test_schedule_preview_propagates_dependency_overflow(void)
{
  fgfx_frame_graph_pass_t passes[1];
  fgfx_frame_graph_t graph;
  fgfx_frame_graph_dependency_plan_t dependencies;
  fgfx_frame_graph_schedule_step_t step;
  uint32_t scratch;
  fgfx_frame_graph_schedule_plan_t schedule;

  memset(passes, 0, sizeof(passes));
  graph.passes = passes;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));
  fgfx_frame_graph_dependency_plan_init(&dependencies, NULL, 0, NULL, 0);
  dependencies.dependency_overflow = true;

  fgfx_frame_graph_schedule_plan_init(&schedule, &step, 1, &scratch, 1);
  assert(fgfx_frame_graph_build_schedule_prepared(
           &schedule, &graph, &dependencies) == FGFX_ERR_OVERFLOW);
  assert(schedule.dependency_overflow);
}

static void test_schedule_preview_rejects_cycles(void)
{
  fgfx_frame_graph_pass_t passes[2];
  fgfx_frame_graph_t graph;
  fgfx_frame_graph_dependency_t deps[2];
  fgfx_frame_graph_dependency_plan_t dependencies;
  fgfx_frame_graph_schedule_step_t steps[2];
  uint32_t scratch[2];
  fgfx_frame_graph_schedule_plan_t schedule;

  memset(passes, 0, sizeof(passes));
  graph.passes = passes;
  graph.pass_count = 2;
  memset(&graph.stats, 0, sizeof(graph.stats));
  memset(deps, 0, sizeof(deps));
  deps[0].producer_pass_index = 0;
  deps[0].consumer_pass_index = 1;
  deps[1].producer_pass_index = 1;
  deps[1].consumer_pass_index = 0;

  fgfx_frame_graph_dependency_plan_init(&dependencies, deps, 2, NULL, 0);
  dependencies.dependency_count = 2;
  fgfx_frame_graph_schedule_plan_init(&schedule, steps, 2, scratch, 2);
  assert(fgfx_frame_graph_build_schedule_prepared(
           &schedule, &graph, &dependencies) == FGFX_ERR_UNSUPPORTED);
  assert(schedule.cycle_detected);
}

static void test_schedule_preview_rejects_out_of_range_dependency(void)
{
  fgfx_frame_graph_pass_t passes[1];
  fgfx_frame_graph_t graph;
  fgfx_frame_graph_dependency_t dep;
  fgfx_frame_graph_dependency_plan_t dependencies;
  fgfx_frame_graph_schedule_step_t step;
  uint32_t scratch;
  fgfx_frame_graph_schedule_plan_t schedule;

  memset(passes, 0, sizeof(passes));
  graph.passes = passes;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));
  memset(&dep, 0, sizeof(dep));
  dep.producer_pass_index = 0;
  dep.consumer_pass_index = 7;

  fgfx_frame_graph_dependency_plan_init(&dependencies, &dep, 1, NULL, 0);
  dependencies.dependency_count = 1;
  fgfx_frame_graph_schedule_plan_init(&schedule, &step, 1, &scratch, 1);
  assert(fgfx_frame_graph_build_schedule_prepared(
           &schedule, &graph, &dependencies) == FGFX_ERR_INVALID);
}

int main(void)
{
  test_offscreen_pass_feedback_and_stats();
  test_same_pass_feedback_rejected();
  test_hazard_plan_records_previous_feedback();
  test_stale_generation_feedback_rejected();
  test_future_pass_feedback_rejected();
  test_anonymous_previous_feedback_records_diagnostic();
  test_hazard_plan_capacity_failure();
  test_layer_workspace_required();
  test_prepare_callback_refreshes_feedback_texture();
  test_prepare_callback_can_mutate_pass_list();
  test_prepared_plan_does_not_run_prepare();
  test_planned_render_runs_prepare_and_aggregates_plan();
  test_planned_render_rejects_same_pass_feedback();
  test_graph_plan_capacity_failure();
  test_graph_barrier_flushes_cpu_write_for_native_read();
  test_graph_barrier_waits_for_gpu_write_before_software_read();
  test_graph_barrier_capacity_failure();
  test_dependency_plan_records_previous_feedback_and_schedule();
  test_dependency_plan_records_anonymous_feedback();
  test_dependency_plan_ignores_external_reads();
  test_dependency_plan_capacity_failures();
  test_dependency_plan_rejects_hazardous_graph();
  test_schedule_preview_orders_previous_feedback_dependency();
  test_schedule_preview_preserves_independent_order();
  test_schedule_preview_tracks_multiple_producers();
  test_schedule_preview_ignores_external_reads();
  test_schedule_preview_capacity_failures();
  test_schedule_preview_propagates_dependency_overflow();
  test_schedule_preview_rejects_cycles();
  test_schedule_preview_rejects_out_of_range_dependency();
  printf("fgfx frame graph tests passed\n");
  return 0;
}
