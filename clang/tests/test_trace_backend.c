/*
 * FGFX source note / FGFX 源码说明:
 * C regression coverage for public semantics and planning invariants.
 * C 回归测试，覆盖公共语义和计划层不变量。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include <assert.h>
#include <string.h>

#include "../src/core/fgfx_internal.h"
#include <fgfx/fgfx.h>

static fgfx_surface_t target_surface(uint8_t *pixels)
{
  return (fgfx_surface_t)
  {
    32, 32, 32u * 4u, FGFX_FORMAT_RGBA8888,
    pixels, NULL, 0, NULL, 0, FGFX_SURFACE_GPU_WRITE |
    FGFX_SURFACE_DIRTY_GPU, 0, 0, NULL
  };
}

static fgfx_caps_t trace_caps(void)
{
  fgfx_caps_t caps;

  memset(&caps, 0, sizeof(caps));
  caps.profile_2d = true;
  caps.clear = true;
  caps.fill_rect = true;
  caps.line = true;
  caps.blit = true;
  caps.filter_nearest = true;
  caps.surface_formats = 1u << FGFX_FORMAT_RGBA8888;
  caps.texture_formats = caps.surface_formats;
  caps.blend_modes = (1u << FGFX_BLEND_REPLACE) |
                     (1u << FGFX_BLEND_SRC_OVER) |
                     (1u << FGFX_BLEND_ADD);
  caps.clip = true;
  caps.command_list = true;
  return caps;
}

static void init_full_plan(fgfx_frame_plan_t *plan,
                           fgfx_region_t *dirty,
                           fgfx_region_t *tiles,
                           fgfx_barrier_plan_t *barriers,
                           fgfx_render_pass_plan_t *passes,
                           fgfx_fallback_surface_plan_t *surfaces,
                           fgfx_composite_plan_t *composites)
{
  static fgfx_rect_t dirty_storage[8];
  static fgfx_rect_t tile_storage[32];
  static fgfx_barrier_op_t barrier_storage[16];
  static fgfx_render_pass_t pass_storage[8];
  static fgfx_fallback_surface_t surface_storage[4];
  static fgfx_composite_t composite_storage[4];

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

static void build_mixed_list(fgfx_display_list_t *list)
{
  fgfx_color_t red = {255, 0, 0, 255};
  fgfx_color_t green = {0, 255, 0, 255};
  fgfx_color_t blue = {0, 0, 255, 255};

  assert(fgfx_display_list_init(list, 4) == FGFX_OK);
  assert(fgfx_dl_fill_rect(list, (fgfx_rect_t){0, 0, 8, 8}, red,
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(list, (fgfx_rect_t){8, 0, 8, 8}, green,
                               blue, false, FGFX_BLEND_SRC_OVER) ==
         FGFX_OK);
}

static bool has_event(const fgfx_trace_buffer_t *trace,
                      fgfx_trace_event_kind_t kind)
{
  size_t i;

  for (i = 0; i < trace->count; i++)
    {
      if (trace->events[i].kind == kind)
        {
          return true;
        }
    }

  return false;
}

static size_t count_event(const fgfx_trace_buffer_t *trace,
                          fgfx_trace_event_kind_t kind)
{
  size_t count = 0;
  size_t i;

  for (i = 0; i < trace->count; i++)
    {
      if (trace->events[i].kind == kind)
        {
          count++;
        }
    }

  return count;
}

static const fgfx_trace_event_t *find_event(
                          const fgfx_trace_buffer_t *trace,
                          fgfx_trace_event_kind_t kind)
{
  size_t i;

  for (i = 0; i < trace->count; i++)
    {
      if (trace->events[i].kind == kind)
        {
          return &trace->events[i];
        }
    }

  return NULL;
}

static void test_trace_backend_records_plan(void)
{
  uint8_t pixels[32u * 32u * 4u];
  fgfx_surface_t target = target_surface(pixels);
  fgfx_display_list_t list;
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_trace_event_t events[32];
  fgfx_trace_buffer_t trace;
  fgfx_trace_backend_t trace_backend;

  build_mixed_list(&list);
  init_full_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
                 &composites);
  fgfx_trace_buffer_init(&trace, events, sizeof(events) / sizeof(events[0]));
  fgfx_trace_backend_init(&trace_backend, &trace, trace_caps());

  assert(fgfx_frame_plan_build(&plan, &list, &target,
                               fgfx_trace_backend_as_backend(&trace_backend),
                               NULL) == FGFX_OK);
  assert(plan.caps.profile_2d);
  assert(!plan.caps.gradient);
  assert(plan.passes->count == 2);
  assert(plan.passes->passes[0].kind == FGFX_RENDER_PASS_NATIVE);
  assert(plan.passes->passes[1].kind == FGFX_RENDER_PASS_SOFTWARE);
  assert(plan.fallback_surfaces->count == 1);
  assert(plan.composites->count == 1);

  assert(fgfx_trace_encode_plan(&trace_backend, &list, &target, &plan) ==
         FGFX_OK);
  assert(trace.count > 0);
  assert(trace.events[0].kind == FGFX_TRACE_FRAME_BEGIN);
  assert(has_event(&trace, FGFX_TRACE_CAPS));
  assert(has_event(&trace, FGFX_TRACE_PLAN_SUMMARY));
  assert(has_event(&trace, FGFX_TRACE_PASS_BEGIN));
  assert(has_event(&trace, FGFX_TRACE_PASS_END));
  assert(has_event(&trace, FGFX_TRACE_BARRIER));
  assert(has_event(&trace, FGFX_TRACE_OP_ENCODE));
  assert(has_event(&trace, FGFX_TRACE_FALLBACK_SURFACE));
  assert(has_event(&trace, FGFX_TRACE_SYNTHETIC_COMPOSITE));
  assert(trace.events[trace.count - 1].kind == FGFX_TRACE_FRAME_END);
  {
    const fgfx_trace_event_t *summary =
      find_event(&trace, FGFX_TRACE_PLAN_SUMMARY);
    const fgfx_trace_event_t *native_pass = NULL;
    const fgfx_trace_event_t *fallback_pass = NULL;
    const fgfx_trace_event_t *fallback_surface = NULL;
    const fgfx_trace_event_t *composite = NULL;
    size_t i;

    assert(summary != NULL);
    assert(summary->count == plan.passes->count);
    assert(summary->backend_kind == (uint32_t)plan.backend_kind);
    assert(memcmp(&summary->cost, &plan.cost, sizeof(summary->cost)) == 0);
    assert(summary->flags == 0u);

    for (i = 0; i < trace.count; i++)
      {
        const fgfx_trace_event_t *event = &trace.events[i];

        if (event->kind == FGFX_TRACE_PASS_BEGIN &&
            event->pass_kind == FGFX_RENDER_PASS_NATIVE)
          {
            native_pass = event;
          }
        else if (event->kind == FGFX_TRACE_PASS_BEGIN &&
                 event->fallback == FGFX_FALLBACK_INDEPENDENT_PRERENDER)
          {
            fallback_pass = event;
          }
        else if (event->kind == FGFX_TRACE_FALLBACK_SURFACE)
          {
            fallback_surface = event;
          }
        else if (event->kind == FGFX_TRACE_SYNTHETIC_COMPOSITE)
          {
            composite = event;
          }
      }

    assert(native_pass != NULL);
    assert(native_pass->flags == FGFX_TRACE_PASS_FLAG_NATIVE);

    assert(fallback_pass != NULL);
    assert((fallback_pass->flags & FGFX_TRACE_PASS_FLAG_SOFTWARE) != 0u);
    assert((fallback_pass->flags &
            FGFX_TRACE_PASS_FLAG_INDEPENDENT_PRERENDER) != 0u);
    assert((fallback_pass->flags &
            FGFX_TRACE_PASS_FLAG_ORDERED_DIRECT_SOFTWARE) == 0u);

    assert(fallback_surface != NULL);
    assert(fallback_surface->pass_index ==
           plan.fallback_surfaces->surfaces[0].producer_pass_index);
    assert(fallback_surface->op_index == plan.fallback_surfaces->surfaces[0].id);
    assert(fallback_surface->count ==
           plan.fallback_surfaces->surfaces[0].estimated_bytes);
    assert((fallback_surface->flags & FGFX_TRACE_FALLBACK_CACHE_HINT_MASK) ==
           (uint32_t)plan.fallback_surfaces->surfaces[0].cache_hint);
    assert(((fallback_surface->flags &
             FGFX_TRACE_FALLBACK_CACHE_KEY_STABLE) != 0u) ==
           plan.fallback_surfaces->surfaces[0].cache_key_stable);

    assert(composite != NULL);
    assert(composite->op_index == plan.composites->composites[0].insert_after_op);
    assert(composite->count ==
           plan.composites->composites[0].source_surface_id);
    assert(composite->backend_kind ==
           (uint32_t)plan.composites->composites[0].eligible_backend);
  }

  fgfx_display_list_deinit(&list);
}

static void test_trace_unsupported_and_overflow(void)
{
  uint8_t pixels[32u * 32u * 4u];
  fgfx_surface_t target = target_surface(pixels);
  fgfx_display_list_t list;
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_render_pass_t pass_storage[1];
  fgfx_trace_event_t events[4];
  fgfx_trace_event_t large_events[16];
  fgfx_trace_buffer_t trace;
  fgfx_trace_backend_t trace_backend;
  fgfx_color_t color = {255, 0, 0, 255};

  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 8, 8}, color,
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
    0, 1, {0, 0, 8, 8}, {0}, 0, 0, FGFX_FALLBACK_NONE
  };
  passes.count = 1;
  plan.stats.pass_count = 1;
  plan.stats.unsupported_ops = 1;
  plan.stats.dirty_overflow = true;
  plan.stats.tile_overflow = true;
  plan.stats.barrier_overflow = true;
  plan.stats.pass_overflow = true;
  plan.stats.fallback_surface_overflow = true;
  plan.stats.synthetic_composite_overflow = true;
  plan.backend_kind = FGFX_PLAN_BACKEND_NATIVE;
  plan.planned_surface_state = FGFX_SURFACE_GPU_WRITE;
  plan.cost.gpu_cycles = 7u;
  plan.cost.submit_count = 1u;

  fgfx_trace_buffer_init(&trace, events, sizeof(events) / sizeof(events[0]));
  fgfx_trace_backend_init(&trace_backend, &trace, trace_caps());
  assert(fgfx_trace_encode_plan(&trace_backend, &list, &target, &plan) ==
         FGFX_ERR_OVERFLOW);
  assert(trace.overflow);
  assert(has_event(&trace, FGFX_TRACE_OVERFLOW));

  fgfx_trace_buffer_clear(&trace);
  assert(trace.count == 0);
  assert(!trace.overflow);

  fgfx_trace_buffer_init(&trace, large_events,
                         sizeof(large_events) / sizeof(large_events[0]));
  assert(fgfx_trace_encode_plan(&trace_backend, &list, &target, &plan) ==
         FGFX_OK);
  assert(has_event(&trace, FGFX_TRACE_UNSUPPORTED_OP));
  {
    const fgfx_trace_event_t *summary =
      find_event(&trace, FGFX_TRACE_PLAN_SUMMARY);
    const fgfx_trace_event_t *pass =
      find_event(&trace, FGFX_TRACE_PASS_BEGIN);
    assert(summary != NULL);
    assert(summary->flags ==
           (FGFX_TRACE_PLAN_FLAG_DIRTY_OVERFLOW |
            FGFX_TRACE_PLAN_FLAG_TILE_OVERFLOW |
            FGFX_TRACE_PLAN_FLAG_BARRIER_OVERFLOW |
            FGFX_TRACE_PLAN_FLAG_PASS_OVERFLOW |
            FGFX_TRACE_PLAN_FLAG_FALLBACK_SURFACE_OVERFLOW |
            FGFX_TRACE_PLAN_FLAG_SYNTHETIC_COMPOSITE_OVERFLOW));
    assert(summary->backend_kind == FGFX_PLAN_BACKEND_NATIVE);
    assert(summary->cost.gpu_cycles == 7u);
    assert(pass != NULL);
    assert((pass->flags & FGFX_TRACE_PASS_FLAG_UNSUPPORTED) != 0u);
  }

  fgfx_display_list_deinit(&list);
}

static void test_trace_backend_records_layer_fallback_pass_flag(void)
{
  uint8_t pixels[32u * 32u * 4u];
  fgfx_surface_t target = target_surface(pixels);
  fgfx_display_list_t list;
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_trace_event_t events[32];
  fgfx_trace_buffer_t trace;
  fgfx_trace_backend_t trace_backend;
  const fgfx_trace_event_t *layer_pass = NULL;
  size_t i;

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){4, 4, 16, 16},
                             192, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){5, 5, 6, 6},
                           (fgfx_color_t){255, 0, 0, 255},
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);

  init_full_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
                 &composites);
  fgfx_trace_buffer_init(&trace, events, sizeof(events) / sizeof(events[0]));
  fgfx_trace_backend_init(&trace_backend, &trace, trace_caps());
  assert(fgfx_frame_plan_build(&plan, &list, &target,
                               fgfx_trace_backend_as_backend(&trace_backend),
                               NULL) == FGFX_OK);
  assert(plan.stats.layer_pass_count == 1u);
  assert(plan.stats.layer_fallback_count == 1u);

  assert(fgfx_trace_encode_plan(&trace_backend, &list, &target, &plan) ==
         FGFX_OK);
  for (i = 0; i < trace.count; i++)
    {
      if (trace.events[i].kind == FGFX_TRACE_PASS_BEGIN &&
          (trace.events[i].flags & FGFX_TRACE_PASS_FLAG_LAYER_FALLBACK) != 0u)
        {
          layer_pass = &trace.events[i];
        }
    }

  assert(layer_pass != NULL);
  assert((layer_pass->flags & FGFX_TRACE_PASS_FLAG_SOFTWARE) != 0u);
  assert((layer_pass->flags &
          FGFX_TRACE_PASS_FLAG_ORDERED_DIRECT_SOFTWARE) != 0u);

  fgfx_display_list_deinit(&list);
}

static void test_trace_backend_records_frame_graph_plan(void)
{
  uint8_t pixels[32u * 32u * 4u];
  fgfx_surface_t target = target_surface(pixels);
  fgfx_display_list_t list;
  fgfx_frame_graph_pass_t pass;
  fgfx_frame_graph_t graph;
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_frame_graph_pass_plan_t graph_pass_plans[1];
  fgfx_frame_graph_plan_t graph_plan;
  fgfx_frame_graph_resource_access_t access_storage[8];
  fgfx_frame_graph_hazard_t hazard_storage[2];
  fgfx_frame_graph_hazard_plan_t hazard_plan;
  fgfx_frame_graph_resource_transition_t transition_storage[8];
  fgfx_barrier_op_t graph_barrier_storage[8];
  fgfx_frame_graph_barrier_plan_t graph_barrier_plan;
  fgfx_trace_event_t events[64];
  fgfx_trace_event_t tiny_events[1];
  fgfx_trace_buffer_t trace;
  fgfx_trace_backend_t trace_backend;

  build_mixed_list(&list);
  memset(&pass, 0, sizeof(pass));
  pass.target = &target;
  pass.list = &list;
  graph.passes = &pass;
  graph.pass_count = 1;
  memset(&graph.stats, 0, sizeof(graph.stats));

  init_full_plan(&plan, &dirty, &tiles, &barriers, &passes, &surfaces,
                 &composites);
  graph_pass_plans[0].plan = &plan;
  fgfx_frame_graph_hazard_plan_init(&hazard_plan, access_storage,
                                    sizeof(access_storage) /
                                    sizeof(access_storage[0]),
                                    hazard_storage,
                                    sizeof(hazard_storage) /
                                    sizeof(hazard_storage[0]));
  fgfx_frame_graph_barrier_plan_init(&graph_barrier_plan,
                                     transition_storage,
                                     sizeof(transition_storage) /
                                     sizeof(transition_storage[0]),
                                     graph_barrier_storage,
                                     sizeof(graph_barrier_storage) /
                                     sizeof(graph_barrier_storage[0]));
  fgfx_frame_graph_plan_init(&graph_plan, graph_pass_plans, 1);
  fgfx_frame_graph_plan_set_hazard_plan(&graph_plan, &hazard_plan);
  fgfx_frame_graph_plan_set_barrier_plan(&graph_plan, &graph_barrier_plan);
  fgfx_trace_buffer_init(&trace, events, sizeof(events) / sizeof(events[0]));
  fgfx_trace_backend_init(&trace_backend, &trace, trace_caps());

  assert(fgfx_frame_graph_plan_build_prepared(
           &graph_plan, &graph, fgfx_trace_backend_as_backend(&trace_backend),
           NULL) == FGFX_OK);
  assert(graph_plan.count == 1);
  assert(graph_plan.stats.planned_pass_count == 1);
  assert(hazard_plan.access_count == 1u);
  access_storage[1] = (fgfx_frame_graph_resource_access_t){
    FGFX_FRAME_GRAPH_ACCESS_SOURCE_READ,
    0,
    0,
    FGFX_CMD_BLIT,
    0,
    9,
    1,
    false
  };
  hazard_plan.access_count = 2u;
  hazard_plan.hazards[0] = (fgfx_frame_graph_hazard_t){
    FGFX_FRAME_GRAPH_HAZARD_STALE_GENERATION,
    0,
    0,
    FGFX_CMD_BLIT,
    0,
    9,
    2,
    1,
    false
  };
  hazard_plan.hazard_count = 1u;
  transition_storage[0] = (fgfx_frame_graph_resource_transition_t){
    0,
    1,
    0,
    9,
    1,
    FGFX_SURFACE_GPU_READ,
    0,
    0,
    1,
    false
  };
  graph_barrier_plan.transition_count = 1u;
  graph_barrier_plan.barriers.ops[0] = FGFX_BARRIER_OWNERSHIP_TRANSFER;
  graph_barrier_plan.barriers.count = 1u;

  fgfx_trace_buffer_clear(&trace);
  assert(fgfx_trace_encode_frame_graph_plan(&trace_backend, &graph,
                                            &graph_plan) == FGFX_OK);
  assert(trace.events[0].kind == FGFX_TRACE_FRAME_BEGIN);
  assert(trace.events[0].count == 1u);
  assert(trace.events[trace.count - 1].kind == FGFX_TRACE_FRAME_END);
  assert(count_event(&trace, FGFX_TRACE_FRAME_BEGIN) == 1u);
  assert(count_event(&trace, FGFX_TRACE_FRAME_END) == 1u);
  assert(has_event(&trace, FGFX_TRACE_PLAN_SUMMARY));
  assert(has_event(&trace, FGFX_TRACE_PASS_BEGIN));
  assert(has_event(&trace, FGFX_TRACE_FALLBACK_SURFACE));
  assert(has_event(&trace, FGFX_TRACE_SYNTHETIC_COMPOSITE));
  assert(has_event(&trace, FGFX_TRACE_RESOURCE_ACCESS));
  assert(has_event(&trace, FGFX_TRACE_RESOURCE_HAZARD));
  assert(has_event(&trace, FGFX_TRACE_RESOURCE_TRANSITION));
  {
    const fgfx_trace_event_t *source_access = NULL;
    const fgfx_trace_event_t *hazard = NULL;
    const fgfx_trace_event_t *transition = NULL;
    const fgfx_trace_event_t *graph_barrier = NULL;
    size_t i;

    for (i = 0; i < trace.count; i++)
      {
        const fgfx_trace_event_t *event = &trace.events[i];

        if (event->kind == FGFX_TRACE_RESOURCE_ACCESS &&
            event->pass_index == 0u && event->op_index == 0u)
          {
            source_access = event;
          }
        else if (event->kind == FGFX_TRACE_RESOURCE_HAZARD)
          {
            hazard = event;
          }
        else if (event->kind == FGFX_TRACE_RESOURCE_TRANSITION &&
                 event->op_index == 1u)
          {
            transition = event;
          }
        else if (event->kind == FGFX_TRACE_BARRIER &&
                 event->pass_index == 0u &&
                 event->op_index == 1u &&
                 event->barrier == FGFX_BARRIER_OWNERSHIP_TRANSFER)
          {
            graph_barrier = event;
          }
      }

    assert(source_access != NULL);
    assert(source_access->command_kind == FGFX_CMD_BLIT);
    assert(source_access->count == 0u);
    assert((source_access->flags & FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) ==
           FGFX_TRACE_RESOURCE_ACCESS_SOURCE_READ);
    assert((source_access->flags & FGFX_TRACE_RESOURCE_FLAG_ANONYMOUS) == 0u);

    assert(hazard != NULL);
    assert(hazard->command_kind == FGFX_CMD_BLIT);
    assert(hazard->count == 0u);
    assert((hazard->flags & FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) ==
           FGFX_TRACE_RESOURCE_HAZARD_STALE_GENERATION);
    assert((hazard->flags & FGFX_TRACE_RESOURCE_FLAG_ANONYMOUS) == 0u);

    assert(transition != NULL);
    assert(transition->pass_index == 0u);
    assert(transition->count == 0u);
    assert(transition->command_kind == 1u);
    assert(((transition->flags >>
             FGFX_TRACE_RESOURCE_FLAG_DESIRED_ACCESS_SHIFT) &
            FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) == FGFX_SURFACE_GPU_READ);
    assert(((transition->flags >>
             FGFX_TRACE_RESOURCE_FLAG_COMPLETED_ACCESS_SHIFT) &
            FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) == 0u);
    assert((transition->flags & FGFX_TRACE_RESOURCE_FLAG_ANONYMOUS) == 0u);

    assert(graph_barrier != NULL);
    assert(graph_barrier->pass_index == 0u);
    assert(graph_barrier->count == 0u);
    assert(graph_barrier->command_kind == 0u);
    assert(graph_barrier->barrier == FGFX_BARRIER_OWNERSHIP_TRANSFER);
  }

  fgfx_trace_buffer_init(&trace, tiny_events,
                         sizeof(tiny_events) / sizeof(tiny_events[0]));
  fgfx_trace_backend_init(&trace_backend, &trace, trace_caps());
  assert(fgfx_trace_encode_frame_graph_plan(&trace_backend, &graph,
                                            &graph_plan) ==
         FGFX_ERR_OVERFLOW);
  assert(trace.overflow);
  assert(has_event(&trace, FGFX_TRACE_OVERFLOW));

  fgfx_display_list_deinit(&list);
}

int main(void)
{
  test_trace_backend_records_plan();
  test_trace_unsupported_and_overflow();
  test_trace_backend_records_layer_fallback_pass_flag();
  test_trace_backend_records_frame_graph_plan();
  return 0;
}
