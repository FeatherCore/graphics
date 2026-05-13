/*
 * FGFX source note / FGFX 源码说明:
 * C regression coverage for public semantics and planning invariants.
 * C 回归测试，覆盖公共语义和计划层不变量。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include <assert.h>
#include <string.h>

#include "fgfx/fgfx.h"

enum mock_event_e
{
  EV_FRAME_BEGIN = 1,
  EV_CAPS,
  EV_SUMMARY,
  EV_BARRIER,
  EV_PASS_BEGIN,
  EV_OP0,
  EV_OP1,
  EV_PASS_END,
  EV_FALLBACK,
  EV_COMPOSITE,
  EV_FRAME_END
};

struct mock_encoder_s
{
  int events[32];
  size_t count;
  bool consume_pass;
  bool abort_on_op;
};

static void mock_push(struct mock_encoder_s *mock, int event)
{
  assert(mock->count < sizeof(mock->events) / sizeof(mock->events[0]));
  mock->events[mock->count++] = event;
}

static struct mock_encoder_s *mock_from_encoder(fgfx_plan_encoder_t *encoder)
{
  return (struct mock_encoder_s *)encoder->userdata;
}

static fgfx_encode_result_t mock_frame_begin(fgfx_plan_encoder_t *encoder,
                                             const fgfx_display_list_t *list,
                                             const fgfx_surface_t *target,
                                             const fgfx_frame_plan_t *plan)
{
  (void)list;
  (void)target;
  (void)plan;
  mock_push(mock_from_encoder(encoder), EV_FRAME_BEGIN);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t mock_caps(fgfx_plan_encoder_t *encoder,
                                      const fgfx_display_list_t *list,
                                      const fgfx_surface_t *target,
                                      const fgfx_frame_plan_t *plan)
{
  (void)list;
  (void)target;
  (void)plan;
  mock_push(mock_from_encoder(encoder), EV_CAPS);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t mock_summary(fgfx_plan_encoder_t *encoder,
                                         const fgfx_display_list_t *list,
                                         const fgfx_surface_t *target,
                                         const fgfx_frame_plan_t *plan)
{
  (void)list;
  (void)target;
  (void)plan;
  mock_push(mock_from_encoder(encoder), EV_SUMMARY);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t mock_barrier(fgfx_plan_encoder_t *encoder,
                                         uint32_t pass_index,
                                         uint32_t barrier_index,
                                         fgfx_barrier_op_t op,
                                         const fgfx_display_list_t *list,
                                         const fgfx_surface_t *target,
                                         const fgfx_frame_plan_t *plan)
{
  (void)pass_index;
  (void)barrier_index;
  (void)op;
  (void)list;
  (void)target;
  (void)plan;
  mock_push(mock_from_encoder(encoder), EV_BARRIER);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t mock_pass_begin(fgfx_plan_encoder_t *encoder,
                                           uint32_t pass_index,
                                           const fgfx_render_pass_t *pass,
                                           const fgfx_display_list_t *list,
                                           const fgfx_surface_t *target,
                                           const fgfx_frame_plan_t *plan)
{
  struct mock_encoder_s *mock = mock_from_encoder(encoder);

  (void)pass_index;
  (void)pass;
  (void)list;
  (void)target;
  (void)plan;
  mock_push(mock, EV_PASS_BEGIN);
  return mock->consume_pass ? FGFX_ENCODE_PASS_CONSUMED :
         FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t mock_op(fgfx_plan_encoder_t *encoder,
                                    uint32_t pass_index,
                                    uint32_t op_index,
                                    const fgfx_render_pass_t *pass,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_frame_plan_t *plan)
{
  struct mock_encoder_s *mock = mock_from_encoder(encoder);

  (void)pass_index;
  (void)pass;
  (void)list;
  (void)target;
  (void)plan;
  if (mock->abort_on_op)
    {
      return FGFX_ENCODE_ABORT;
    }

  mock_push(mock, op_index == 0 ? EV_OP0 : EV_OP1);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t mock_pass_end(fgfx_plan_encoder_t *encoder,
                                          uint32_t pass_index,
                                          const fgfx_render_pass_t *pass,
                                          const fgfx_display_list_t *list,
                                          const fgfx_surface_t *target,
                                          const fgfx_frame_plan_t *plan)
{
  (void)pass_index;
  (void)pass;
  (void)list;
  (void)target;
  (void)plan;
  mock_push(mock_from_encoder(encoder), EV_PASS_END);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t mock_fallback(fgfx_plan_encoder_t *encoder,
                              uint32_t surface_index,
                              const fgfx_fallback_surface_t *surface,
                              const fgfx_display_list_t *list,
                              const fgfx_surface_t *target,
                              const fgfx_frame_plan_t *plan)
{
  (void)surface_index;
  (void)surface;
  (void)list;
  (void)target;
  (void)plan;
  mock_push(mock_from_encoder(encoder), EV_FALLBACK);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t mock_composite(fgfx_plan_encoder_t *encoder,
                              uint32_t composite_index,
                              const fgfx_composite_t *composite,
                              const fgfx_display_list_t *list,
                              const fgfx_surface_t *target,
                              const fgfx_frame_plan_t *plan)
{
  (void)composite_index;
  (void)composite;
  (void)list;
  (void)target;
  (void)plan;
  mock_push(mock_from_encoder(encoder), EV_COMPOSITE);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t mock_frame_end(fgfx_plan_encoder_t *encoder,
                                           const fgfx_display_list_t *list,
                                           const fgfx_surface_t *target,
                                           const fgfx_frame_plan_t *plan)
{
  (void)list;
  (void)target;
  (void)plan;
  mock_push(mock_from_encoder(encoder), EV_FRAME_END);
  return FGFX_ENCODE_CONTINUE;
}

static void init_encoder(fgfx_plan_encoder_t *encoder,
                         struct mock_encoder_s *mock)
{
  memset(mock, 0, sizeof(*mock));
  memset(encoder, 0, sizeof(*encoder));
  encoder->userdata = mock;
  encoder->frame_begin = mock_frame_begin;
  encoder->caps = mock_caps;
  encoder->plan_summary = mock_summary;
  encoder->barrier = mock_barrier;
  encoder->pass_begin = mock_pass_begin;
  encoder->op = mock_op;
  encoder->pass_end = mock_pass_end;
  encoder->fallback_surface = mock_fallback;
  encoder->synthetic_composite = mock_composite;
  encoder->frame_end = mock_frame_end;
}

static void init_list(fgfx_display_list_t *list)
{
  assert(fgfx_display_list_init(list, 2) == FGFX_OK);
  assert(fgfx_dl_clear(list, (fgfx_color_t){1, 2, 3, 255}) == FGFX_OK);
  assert(fgfx_dl_fill_rect(list, (fgfx_rect_t){1, 1, 4, 4},
                           (fgfx_color_t){4, 5, 6, 255},
                           FGFX_BLEND_REPLACE) == FGFX_OK);
}

static fgfx_surface_t make_target(void)
{
  fgfx_surface_t target;

  memset(&target, 0, sizeof(target));
  target.width = 16;
  target.height = 16;
  target.stride = 16 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  return target;
}

static void init_plan(fgfx_frame_plan_t *plan,
                      fgfx_region_t *dirty,
                      fgfx_region_t *tiles,
                      fgfx_barrier_plan_t *barriers,
                      fgfx_barrier_op_t *barrier_ops,
                      fgfx_render_pass_plan_t *passes,
                      fgfx_render_pass_t *pass_storage,
                      fgfx_fallback_surface_plan_t *fallbacks,
                      fgfx_fallback_surface_t *fallback_storage,
                      fgfx_composite_plan_t *composites,
                      fgfx_composite_t *composite_storage)
{
  fgfx_region_init(dirty, NULL, 0);
  fgfx_region_init(tiles, NULL, 0);
  fgfx_barrier_plan_init(barriers, barrier_ops, 4);
  fgfx_frame_plan_init(plan, dirty, tiles, barriers);
  fgfx_render_pass_plan_init(passes, pass_storage, 2);
  fgfx_frame_plan_set_pass_plan(plan, passes);
  fgfx_fallback_surface_plan_init(fallbacks, fallback_storage, 1);
  fgfx_composite_plan_init(composites, composite_storage, 1);
  fgfx_frame_plan_set_fallback_plans(plan, fallbacks, composites);
}

static void test_pass_consumed_skips_ops(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = make_target();
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_op_t barrier_ops[4];
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_t pass_storage[2];
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_t fallback_storage[1];
  fgfx_fallback_surface_plan_t fallbacks;
  fgfx_composite_t composite_storage[1];
  fgfx_composite_plan_t composites;
  fgfx_plan_encoder_t encoder;
  struct mock_encoder_s mock;
  int expected[] =
    {
      EV_FRAME_BEGIN, EV_CAPS, EV_SUMMARY, EV_BARRIER, EV_BARRIER,
      EV_PASS_BEGIN, EV_PASS_END, EV_FALLBACK, EV_COMPOSITE, EV_FRAME_END
    };

  init_list(&list);
  init_plan(&plan, &dirty, &tiles, &barriers, barrier_ops, &passes,
            pass_storage, &fallbacks, fallback_storage, &composites,
            composite_storage);
  assert(fgfx_barrier_plan_add(&barriers, FGFX_BARRIER_WAIT_GPU) == FGFX_OK);
  assert(fgfx_barrier_plan_add(&barriers, FGFX_BARRIER_FLUSH_CPU) == FGFX_OK);
  pass_storage[0] = (fgfx_render_pass_t)
    {
      .kind = FGFX_RENDER_PASS_SOFTWARE,
      .first_op = 0,
      .op_count = 2,
      .barrier_first = 0,
      .barrier_count = 2
    };
  passes.count = 1;
  fallback_storage[0] = (fgfx_fallback_surface_t){.id = 7};
  fallbacks.count = 1;
  composite_storage[0] = (fgfx_composite_t){.source_surface_id = 7};
  composites.count = 1;
  init_encoder(&encoder, &mock);
  mock.consume_pass = true;

  assert(fgfx_encode_frame_plan(&encoder, &list, &target, &plan) == FGFX_OK);
  assert(mock.count == sizeof(expected) / sizeof(expected[0]));
  assert(memcmp(mock.events, expected, sizeof(expected)) == 0);

  fgfx_display_list_deinit(&list);
}

static void test_continue_visits_ops(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = make_target();
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_op_t barrier_ops[1];
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_t pass_storage[2];
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_t fallback_storage[1];
  fgfx_fallback_surface_plan_t fallbacks;
  fgfx_composite_t composite_storage[1];
  fgfx_composite_plan_t composites;
  fgfx_plan_encoder_t encoder;
  struct mock_encoder_s mock;
  int expected[] =
    {
      EV_FRAME_BEGIN, EV_CAPS, EV_SUMMARY, EV_PASS_BEGIN, EV_OP0, EV_OP1,
      EV_PASS_END, EV_FRAME_END
    };

  init_list(&list);
  init_plan(&plan, &dirty, &tiles, &barriers, barrier_ops, &passes,
            pass_storage, &fallbacks, fallback_storage, &composites,
            composite_storage);
  pass_storage[0] = (fgfx_render_pass_t)
    {
      .kind = FGFX_RENDER_PASS_NATIVE,
      .first_op = 0,
      .op_count = 2
    };
  passes.count = 1;
  init_encoder(&encoder, &mock);

  assert(fgfx_encode_frame_plan(&encoder, &list, &target, &plan) == FGFX_OK);
  assert(mock.count == sizeof(expected) / sizeof(expected[0]));
  assert(memcmp(mock.events, expected, sizeof(expected)) == 0);

  fgfx_display_list_deinit(&list);
}

static void test_abort_stops_walk(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = make_target();
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_op_t barrier_ops[1];
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_t pass_storage[2];
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_t fallback_storage[1];
  fgfx_fallback_surface_plan_t fallbacks;
  fgfx_composite_t composite_storage[1];
  fgfx_composite_plan_t composites;
  fgfx_plan_encoder_t encoder;
  struct mock_encoder_s mock;

  init_list(&list);
  init_plan(&plan, &dirty, &tiles, &barriers, barrier_ops, &passes,
            pass_storage, &fallbacks, fallback_storage, &composites,
            composite_storage);
  pass_storage[0] = (fgfx_render_pass_t)
    {
      .kind = FGFX_RENDER_PASS_NATIVE,
      .first_op = 0,
      .op_count = 1
    };
  passes.count = 1;
  init_encoder(&encoder, &mock);
  mock.abort_on_op = true;

  assert(fgfx_encode_frame_plan(&encoder, &list, &target, &plan) ==
         FGFX_ERR_UNSUPPORTED);
  assert(mock.events[mock.count - 1] == EV_PASS_BEGIN);

  fgfx_display_list_deinit(&list);
}

int main(void)
{
  test_pass_consumed_skips_ops();
  test_continue_visits_ops();
  test_abort_stops_walk();
  return 0;
}
