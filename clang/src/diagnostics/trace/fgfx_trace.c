/*
 * FGFX source note / FGFX 源码说明:
 * Diagnostics recorder; Trace observes planning and never draws pixels.
 * 诊断记录器；Trace 只观察计划过程，不绘制像素。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "../../core/fgfx_internal.h"

#include <string.h>

static uint64_t trace_region_area(const fgfx_region_t *region)
{
  uint64_t area = 0;
  size_t i;

  if (region == NULL)
    {
      return 0;
    }

  for (i = 0; i < region->count; i++)
    {
      fgfx_rect_t rect = fgfx_rect_normalize(region->rects[i]);
      if (!fgfx_rect_is_empty(rect))
        {
          area += (uint64_t)rect.w * (uint64_t)rect.h;
        }
    }

  return area;
}

static uint32_t trace_plan_flags(const fgfx_frame_plan_t *plan)
{
  if (plan == NULL)
    {
      return 0u;
    }

  return (plan->stats.dirty_overflow ?
          FGFX_TRACE_PLAN_FLAG_DIRTY_OVERFLOW : 0u) |
         (plan->stats.tile_overflow ?
          FGFX_TRACE_PLAN_FLAG_TILE_OVERFLOW : 0u) |
         (plan->stats.barrier_overflow ?
          FGFX_TRACE_PLAN_FLAG_BARRIER_OVERFLOW : 0u) |
         (plan->stats.pass_overflow ?
          FGFX_TRACE_PLAN_FLAG_PASS_OVERFLOW : 0u) |
         (plan->stats.fallback_surface_overflow ?
          FGFX_TRACE_PLAN_FLAG_FALLBACK_SURFACE_OVERFLOW : 0u) |
         (plan->stats.synthetic_composite_overflow ?
          FGFX_TRACE_PLAN_FLAG_SYNTHETIC_COMPOSITE_OVERFLOW : 0u);
}

static uint32_t trace_pass_flags(const fgfx_render_pass_t *pass,
                                 const fgfx_frame_plan_t *plan)
{
  uint32_t flags = 0u;

  if (pass == NULL)
    {
      return 0u;
    }

  switch (pass->kind)
    {
      case FGFX_RENDER_PASS_NATIVE:
        flags |= FGFX_TRACE_PASS_FLAG_NATIVE;
        break;

      case FGFX_RENDER_PASS_SOFTWARE:
        flags |= FGFX_TRACE_PASS_FLAG_SOFTWARE;
        break;

      case FGFX_RENDER_PASS_UNSUPPORTED:
      default:
        flags |= FGFX_TRACE_PASS_FLAG_UNSUPPORTED;
        break;
    }

  switch (pass->fallback)
    {
      case FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE:
        flags |= FGFX_TRACE_PASS_FLAG_ORDERED_DIRECT_SOFTWARE;
        break;

      case FGFX_FALLBACK_INDEPENDENT_PRERENDER:
        flags |= FGFX_TRACE_PASS_FLAG_INDEPENDENT_PRERENDER;
        break;

      case FGFX_FALLBACK_READBACK_REQUIRED:
      case FGFX_FALLBACK_NONE:
      default:
        break;
    }

  if (plan != NULL && plan->stats.layer_fallback_count > 0 &&
      pass->kind == FGFX_RENDER_PASS_SOFTWARE)
    {
      flags |= FGFX_TRACE_PASS_FLAG_LAYER_FALLBACK;
    }

  return flags;
}

static void trace_mark_overflow(fgfx_trace_buffer_t *buffer)
{
  fgfx_trace_event_t event;

  if (buffer == NULL || buffer->overflow)
    {
      return;
    }

  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_OVERFLOW;
  buffer->overflow = true;

  if (buffer->count < buffer->capacity)
    {
      buffer->events[buffer->count++] = event;
    }
  else if (buffer->capacity > 0)
    {
      buffer->events[buffer->capacity - 1] = event;
      buffer->count = buffer->capacity;
    }
}

static void trace_push(fgfx_trace_buffer_t *buffer,
                       const fgfx_trace_event_t *event)
{
  if (buffer == NULL || event == NULL || buffer->overflow)
    {
      return;
    }

  if (buffer->count >= buffer->capacity)
    {
      trace_mark_overflow(buffer);
      return;
    }

  buffer->events[buffer->count++] = *event;
}

static fgfx_trace_buffer_t *trace_backend_buffer(
                                    const fgfx_trace_backend_t *trace_backend)
{
  return trace_backend == NULL ? NULL : trace_backend->trace;
}

static fgfx_caps_t trace_get_caps(const fgfx_backend_t *backend)
{
  const fgfx_trace_backend_t *trace_backend;
  fgfx_caps_t caps;

  memset(&caps, 0, sizeof(caps));
  if (backend == NULL)
    {
      return caps;
    }

  trace_backend = (const fgfx_trace_backend_t *)backend->userdata;
  return trace_backend == NULL ? caps : trace_backend->caps;
}

static fgfx_status_t trace_render(const fgfx_backend_t *backend,
                                  const fgfx_display_list_t *list,
                                  fgfx_surface_t *target,
                                  fgfx_diagnostics_t *diag)
{
  fgfx_trace_event_t event;
  fgfx_trace_backend_t *trace_backend;
  fgfx_trace_buffer_t *buffer;

  if (backend == NULL || list == NULL || target == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (diag != NULL)
    {
      /*
       * Trace is intentionally diagnostics-only. It records frame boundaries and
       * plan events, but never claims pixel ownership or hardware candidacy.
       *
       * Trace 有意保持 diagnostics-only。它记录 frame 边界和 plan 事件，但
       * 不声明像素所有权，也不作为硬件候选。
       */
      memset(diag, 0, sizeof(*diag));
      diag->op_count = (uint32_t)list->count;
      diag->unsupported_ops = (uint32_t)list->count;
    }

  trace_backend = (fgfx_trace_backend_t *)backend->userdata;
  buffer = trace_backend_buffer(trace_backend);
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_UNSUPPORTED_OP;
  event.count = (uint32_t)list->count;
  event.bounds = (fgfx_rect_t){0, 0, (int32_t)target->width,
                               (int32_t)target->height};
  trace_push(buffer, &event);
  return FGFX_ERR_UNSUPPORTED;
}

static fgfx_status_t trace_estimate(const fgfx_backend_t *backend,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_frame_plan_t *plan,
                                    fgfx_cost_t *cost)
{
  uint64_t dirty_area;
  uint64_t bytes_per_pixel;

  (void)backend;
  if (list == NULL || target == NULL || plan == NULL || cost == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(cost, 0, sizeof(*cost));
  dirty_area = trace_region_area(plan->dirty);
  bytes_per_pixel = target->format == FGFX_FORMAT_RGB565 ? 2u :
                    target->format == FGFX_FORMAT_A8 ? 1u : 4u;

  cost->gpu_cycles = (uint64_t)list->count * 48u + dirty_area * 4u;
  cost->bus_bytes_read = dirty_area * bytes_per_pixel;
  cost->bus_bytes_written = dirty_area * bytes_per_pixel;
  cost->submit_count = list->count == 0 ? 0u :
                       plan->passes != NULL && plan->passes->count > 0 ?
                       (uint32_t)plan->passes->count : 1u;
  cost->barrier_count = plan->barriers == NULL ? 0u :
                        (uint32_t)plan->barriers->count;
  cost->command_bytes = (uint32_t)list->count * 16u;
  cost->temporary_bytes = plan->stats.fallback_surface_count == 0 ? 0u :
                          plan->cost.temporary_bytes;
  return FGFX_OK;
}

void fgfx_trace_buffer_init(fgfx_trace_buffer_t *buffer,
                            fgfx_trace_event_t *events,
                            size_t capacity)
{
  if (buffer == NULL)
    {
      return;
    }

  buffer->events = events;
  buffer->count = 0;
  buffer->capacity = capacity;
  buffer->overflow = false;
}

void fgfx_trace_buffer_clear(fgfx_trace_buffer_t *buffer)
{
  if (buffer != NULL)
    {
      buffer->count = 0;
      buffer->overflow = false;
    }
}

void fgfx_trace_backend_init(fgfx_trace_backend_t *trace_backend,
                             fgfx_trace_buffer_t *trace,
                             fgfx_caps_t caps)
{
  if (trace_backend == NULL)
    {
      return;
    }

  memset(trace_backend, 0, sizeof(*trace_backend));
  trace_backend->caps = caps;
  trace_backend->trace = trace;
  trace_backend->backend.name = "fgfx-trace-c";
  trace_backend->backend.userdata = trace_backend;
  trace_backend->backend.get_caps = trace_get_caps;
  trace_backend->backend.render = trace_render;
  trace_backend->backend.estimate = trace_estimate;
}

const fgfx_backend_t *fgfx_trace_backend_as_backend(
                             const fgfx_trace_backend_t *trace_backend)
{
  return trace_backend == NULL ? NULL : &trace_backend->backend;
}

struct trace_encode_adapter_s
{
  fgfx_trace_backend_t *trace_backend;
  fgfx_trace_buffer_t *buffer;
  const fgfx_command_t *commands;
};

static struct trace_encode_adapter_s *trace_adapter(
                                      fgfx_plan_encoder_t *encoder)
{
  return encoder == NULL ? NULL :
    (struct trace_encode_adapter_s *)encoder->userdata;
}

static fgfx_encode_result_t trace_frame_begin(fgfx_plan_encoder_t *encoder,
                                      const fgfx_display_list_t *list,
                                      const fgfx_surface_t *target,
                                      const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s *adapter = trace_adapter(encoder);
  fgfx_trace_event_t event;

  (void)plan;
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_FRAME_BEGIN;
  event.count = (uint32_t)list->count;
  event.bounds = (fgfx_rect_t){0, 0, (int32_t)target->width,
                               (int32_t)target->height};
  trace_push(adapter == NULL ? NULL : adapter->buffer, &event);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t trace_caps(fgfx_plan_encoder_t *encoder,
                                       const fgfx_display_list_t *list,
                                       const fgfx_surface_t *target,
                                       const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s *adapter = trace_adapter(encoder);
  fgfx_trace_event_t event;

  (void)list;
  (void)target;
  (void)plan;
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_CAPS;
  event.caps = adapter == NULL || adapter->trace_backend == NULL ?
               (fgfx_caps_t){0} : adapter->trace_backend->caps;
  trace_push(adapter == NULL ? NULL : adapter->buffer, &event);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t trace_plan_summary(fgfx_plan_encoder_t *encoder,
                                       const fgfx_display_list_t *list,
                                       const fgfx_surface_t *target,
                                       const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s *adapter = trace_adapter(encoder);
  fgfx_trace_event_t event;

  (void)list;
  (void)target;
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_PLAN_SUMMARY;
  event.count = plan->stats.pass_count;
  event.backend_kind = (uint32_t)plan->backend_kind;
  event.cost = plan->cost;
  event.flags = trace_plan_flags(plan);
  trace_push(adapter == NULL ? NULL : adapter->buffer, &event);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t trace_barrier(fgfx_plan_encoder_t *encoder,
                                  uint32_t pass_index,
                                  uint32_t barrier_index,
                                  fgfx_barrier_op_t op,
                                  const fgfx_display_list_t *list,
                                  const fgfx_surface_t *target,
                                  const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s *adapter = trace_adapter(encoder);
  fgfx_trace_event_t event;

  (void)list;
  (void)target;
  (void)plan;
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_BARRIER;
  event.pass_index = pass_index;
  event.op_index = barrier_index;
  event.barrier = op;
  trace_push(adapter == NULL ? NULL : adapter->buffer, &event);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t trace_pass_begin(fgfx_plan_encoder_t *encoder,
                                     uint32_t pass_index,
                                     const fgfx_render_pass_t *pass,
                                     const fgfx_display_list_t *list,
                                     const fgfx_surface_t *target,
                                     const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s *adapter = trace_adapter(encoder);
  fgfx_trace_event_t event;

  (void)list;
  (void)target;
  (void)plan;
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_PASS_BEGIN;
  event.pass_index = pass_index;
  event.op_index = pass->first_op;
  event.count = pass->op_count;
  event.bounds = pass->bounds;
  event.pass_kind = (uint32_t)pass->kind;
  event.outcome = pass->outcome;
  event.fallback = (uint32_t)pass->fallback;
  event.cost = pass->cost;
  event.flags = trace_pass_flags(pass, plan);
  trace_push(adapter == NULL ? NULL : adapter->buffer, &event);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t trace_op(fgfx_plan_encoder_t *encoder,
                             uint32_t pass_index,
                             uint32_t op_index,
                             const fgfx_render_pass_t *pass,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s *adapter = trace_adapter(encoder);
  fgfx_trace_event_t event;

  (void)target;
  (void)plan;
  if (adapter == NULL || adapter->commands == NULL || op_index >= list->count)
    {
      return FGFX_ENCODE_CONTINUE;
    }

  memset(&event, 0, sizeof(event));
  event.kind = pass->kind == FGFX_RENDER_PASS_UNSUPPORTED ?
               FGFX_TRACE_UNSUPPORTED_OP : FGFX_TRACE_OP_ENCODE;
  event.pass_index = pass_index;
  event.op_index = op_index;
  event.command_kind = (uint32_t)adapter->commands[op_index].kind;
  event.bounds = pass->bounds;
  trace_push(adapter->buffer, &event);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t trace_pass_end(fgfx_plan_encoder_t *encoder,
                                   uint32_t pass_index,
                                   const fgfx_render_pass_t *pass,
                                   const fgfx_display_list_t *list,
                                   const fgfx_surface_t *target,
                                   const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s *adapter = trace_adapter(encoder);
  fgfx_trace_event_t event;

  (void)list;
  (void)target;
  (void)plan;
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_PASS_END;
  event.pass_index = pass_index;
  event.op_index = pass->first_op;
  event.count = pass->op_count;
  trace_push(adapter == NULL ? NULL : adapter->buffer, &event);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t trace_fallback_surface(
                             fgfx_plan_encoder_t *encoder,
                             uint32_t surface_index,
                             const fgfx_fallback_surface_t *surface,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s *adapter = trace_adapter(encoder);
  fgfx_trace_event_t event;

  (void)surface_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_FALLBACK_SURFACE;
  event.pass_index = surface->producer_pass_index;
  event.op_index = surface->id;
  event.count = surface->estimated_bytes;
  event.bounds = surface->bounds;
  event.flags = ((uint32_t)surface->cache_hint &
                 FGFX_TRACE_FALLBACK_CACHE_HINT_MASK) |
                (surface->cache_key_stable ?
                 FGFX_TRACE_FALLBACK_CACHE_KEY_STABLE : 0u);
  trace_push(adapter == NULL ? NULL : adapter->buffer, &event);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t trace_synthetic_composite(
                             fgfx_plan_encoder_t *encoder,
                             uint32_t composite_index,
                             const fgfx_composite_t *composite,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s *adapter = trace_adapter(encoder);
  fgfx_trace_event_t event;

  (void)composite_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_SYNTHETIC_COMPOSITE;
  event.op_index = composite->insert_after_op;
  event.count = composite->source_surface_id;
  event.bounds = composite->target_bounds;
  event.backend_kind = (uint32_t)composite->eligible_backend;
  trace_push(adapter == NULL ? NULL : adapter->buffer, &event);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t trace_frame_end(fgfx_plan_encoder_t *encoder,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s *adapter = trace_adapter(encoder);
  fgfx_trace_event_t event;

  (void)target;
  (void)plan;
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_FRAME_END;
  event.count = (uint32_t)list->count;
  trace_push(adapter == NULL ? NULL : adapter->buffer, &event);
  return FGFX_ENCODE_CONTINUE;
}

fgfx_status_t fgfx_trace_encode_plan(fgfx_trace_backend_t *trace_backend,
                                     const fgfx_display_list_t *list,
                                     const fgfx_surface_t *target,
                                     const fgfx_frame_plan_t *plan)
{
  struct trace_encode_adapter_s adapter;
  fgfx_plan_encoder_t encoder;
  fgfx_status_t status;

  if (trace_backend == NULL || list == NULL || target == NULL || plan == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(&adapter, 0, sizeof(adapter));
  adapter.trace_backend = trace_backend;
  adapter.buffer = trace_backend->trace;
  adapter.commands = (const fgfx_command_t *)list->commands;

  memset(&encoder, 0, sizeof(encoder));
  encoder.userdata = &adapter;
  encoder.frame_begin = trace_frame_begin;
  encoder.caps = trace_caps;
  encoder.plan_summary = trace_plan_summary;
  encoder.barrier = trace_barrier;
  encoder.pass_begin = trace_pass_begin;
  encoder.op = trace_op;
  encoder.pass_end = trace_pass_end;
  encoder.fallback_surface = trace_fallback_surface;
  encoder.synthetic_composite = trace_synthetic_composite;
  encoder.frame_end = trace_frame_end;

  status = fgfx_encode_frame_plan(&encoder, list, target, plan);
  if (status != FGFX_OK)
    {
      return status;
    }

  return trace_backend->trace != NULL && trace_backend->trace->overflow ?
         FGFX_ERR_OVERFLOW : FGFX_OK;
}

static void trace_frame_graph_hazards_for_pass(
                                      fgfx_trace_buffer_t *buffer,
                                      const fgfx_frame_graph_hazard_plan_t *plan,
                                      size_t pass_index)
{
  size_t i;

  if (buffer == NULL || plan == NULL)
    {
      return;
    }

  for (i = 0; i < plan->access_count; i++)
    {
      const fgfx_frame_graph_resource_access_t *access = &plan->accesses[i];
      fgfx_trace_event_t event;

      if (access->pass_index != pass_index)
        {
          continue;
        }

      memset(&event, 0, sizeof(event));
      event.kind = FGFX_TRACE_RESOURCE_ACCESS;
      event.pass_index = access->pass_index;
      event.op_index = access->op_index;
      event.command_kind = access->command_kind;
      event.count = access->target_pass_index;
      event.flags = ((uint32_t)access->kind &
                     FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) |
                    (access->anonymous ?
                     FGFX_TRACE_RESOURCE_FLAG_ANONYMOUS : 0u);
      trace_push(buffer, &event);
    }

  for (i = 0; i < plan->hazard_count; i++)
    {
      const fgfx_frame_graph_hazard_t *hazard = &plan->hazards[i];
      fgfx_trace_event_t event;

      if (hazard->pass_index != pass_index)
        {
          continue;
        }

      memset(&event, 0, sizeof(event));
      event.kind = FGFX_TRACE_RESOURCE_HAZARD;
      event.pass_index = hazard->pass_index;
      event.op_index = hazard->op_index;
      event.command_kind = hazard->command_kind;
      event.count = hazard->target_pass_index;
      event.flags = ((uint32_t)hazard->kind &
                     FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) |
                    (hazard->anonymous ?
                     FGFX_TRACE_RESOURCE_FLAG_ANONYMOUS : 0u);
      trace_push(buffer, &event);
    }
}

static void trace_frame_graph_transitions_for_pass(
                                      fgfx_trace_buffer_t *buffer,
                                      const fgfx_frame_graph_barrier_plan_t *plan,
                                      size_t pass_index)
{
  size_t i;

  if (buffer == NULL || plan == NULL)
    {
      return;
    }

  for (i = 0; i < plan->transition_count; i++)
    {
      const fgfx_frame_graph_resource_transition_t *transition =
        &plan->transitions[i];
      fgfx_trace_event_t event;
      size_t j;

      if (transition->pass_index != pass_index)
        {
          continue;
        }

      memset(&event, 0, sizeof(event));
      event.kind = FGFX_TRACE_RESOURCE_TRANSITION;
      event.pass_index = transition->pass_index;
      event.op_index = transition->access_index;
      event.count = transition->target_pass_index;
      event.command_kind = transition->barrier_count;
      event.flags =
        (transition->anonymous ?
         FGFX_TRACE_RESOURCE_FLAG_ANONYMOUS : 0u) |
        ((transition->desired_access & FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) <<
         FGFX_TRACE_RESOURCE_FLAG_DESIRED_ACCESS_SHIFT) |
        ((transition->completed_access & FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) <<
         FGFX_TRACE_RESOURCE_FLAG_COMPLETED_ACCESS_SHIFT);
      trace_push(buffer, &event);

      for (j = 0; j < transition->barrier_count; j++)
        {
          uint32_t barrier_index = transition->barrier_first + (uint32_t)j;

          if (barrier_index >= plan->barriers.count ||
              plan->barriers.ops == NULL)
            {
              continue;
            }

          memset(&event, 0, sizeof(event));
          event.kind = FGFX_TRACE_BARRIER;
          event.pass_index = transition->pass_index;
          event.op_index = transition->access_index;
          event.count = transition->target_pass_index;
          event.command_kind = barrier_index;
          event.barrier = plan->barriers.ops[barrier_index];
          trace_push(buffer, &event);
        }
    }
}

fgfx_status_t fgfx_trace_encode_frame_graph_plan(
                                      fgfx_trace_backend_t *trace_backend,
                                      const fgfx_frame_graph_t *graph,
                                      const fgfx_frame_graph_plan_t *plan)
{
  fgfx_trace_event_t event;
  fgfx_trace_buffer_t *buffer;
  size_t i;

  if (trace_backend == NULL || graph == NULL || plan == NULL ||
      graph->passes == NULL || plan->passes == NULL ||
      plan->count > graph->pass_count)
    {
      return FGFX_ERR_INVALID;
    }

  buffer = trace_backend->trace;
  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_FRAME_BEGIN;
  event.count = (uint32_t)plan->count;
  trace_push(buffer, &event);

  for (i = 0; i < plan->count; i++)
    {
      struct trace_encode_adapter_s adapter;
      fgfx_plan_encoder_t encoder;
      const fgfx_frame_graph_pass_t *pass = &graph->passes[i];
      const fgfx_frame_plan_t *pass_plan = plan->passes[i].plan;
      fgfx_status_t status;

      if (pass == NULL || pass->list == NULL || pass->target == NULL ||
          pass_plan == NULL)
        {
          return FGFX_ERR_INVALID;
        }

      memset(&adapter, 0, sizeof(adapter));
      adapter.trace_backend = trace_backend;
      adapter.buffer = buffer;
      adapter.commands = (const fgfx_command_t *)pass->list->commands;

      memset(&encoder, 0, sizeof(encoder));
      encoder.userdata = &adapter;
      encoder.caps = trace_caps;
      encoder.plan_summary = trace_plan_summary;
      encoder.barrier = trace_barrier;
      encoder.pass_begin = trace_pass_begin;
      encoder.op = trace_op;
      encoder.pass_end = trace_pass_end;
      encoder.fallback_surface = trace_fallback_surface;
      encoder.synthetic_composite = trace_synthetic_composite;

      trace_frame_graph_hazards_for_pass(buffer, plan->hazards, i);
      trace_frame_graph_transitions_for_pass(buffer, plan->graph_barriers, i);
      status = fgfx_encode_frame_plan(&encoder, pass->list, pass->target,
                                      pass_plan);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  memset(&event, 0, sizeof(event));
  event.kind = FGFX_TRACE_FRAME_END;
  event.count = (uint32_t)plan->count;
  trace_push(buffer, &event);

  return buffer != NULL && buffer->overflow ? FGFX_ERR_OVERFLOW : FGFX_OK;
}
