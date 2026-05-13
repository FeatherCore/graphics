/*
 * FGFX source note / FGFX 源码说明:
 * C regression coverage for public semantics and planning invariants.
 * C 回归测试，覆盖公共语义和计划层不变量。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include <fgfx/fgfx.h>

#include <assert.h>
#include <stdint.h>
#include <string.h>

static fgfx_color_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
  fgfx_color_t color = {r, g, b, a};
  return color;
}

static fgfx_surface_t make_surface(uint8_t *pixels)
{
  fgfx_surface_t surface;

  memset(&surface, 0, sizeof(surface));
  surface.width = 8;
  surface.height = 8;
  surface.stride = 8u * 4u;
  surface.format = FGFX_FORMAT_RGBA8888;
  surface.pixels = pixels;
  return surface;
}

static fgfx_caps_t trace_caps(void)
{
  fgfx_caps_t caps;

  memset(&caps, 0, sizeof(caps));
  caps.profile_2d = true;
  caps.clear = true;
  caps.surface_formats = 1u << FGFX_FORMAT_RGBA8888;
  caps.texture_formats = caps.surface_formats;
  caps.blend_modes = 1u << FGFX_BLEND_REPLACE;
  caps.command_list = true;
  return caps;
}

static void test_status_values_match_public_contract(void)
{
  assert((int)FGFX_OK == 0);
  assert((int)FGFX_ERR_INVALID == -1);
  assert((int)FGFX_ERR_NOMEM == -2);
  assert((int)FGFX_ERR_UNSUPPORTED == -3);
  assert((int)FGFX_ERR_OVERFLOW == -4);
}

static void test_display_list_invalid_and_overflow_contracts(void)
{
  fgfx_display_list_t list;
  fgfx_stroke_style_t invalid_style;
  size_t i;

  assert(fgfx_display_list_init(NULL, 1) == FGFX_ERR_INVALID);
  /*
   * Public allocation helpers must reject impossible capacities before size
   * multiplication can wrap.
   *
   * 公共分配 helper 必须在 size 乘法回绕前拒绝不可能的容量。
   */
  assert(fgfx_display_list_init(&list, SIZE_MAX) == FGFX_ERR_NOMEM);
  assert(fgfx_display_list_init(&list, FGFX_STATE_STACK_MAX + 1u) ==
         FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_ERR_INVALID);
  invalid_style = (fgfx_stroke_style_t){0, FGFX_STROKE_CAP_BUTT,
                                        FGFX_STROKE_JOIN_MITER, 4, {0}, 0,
                                        0};
  assert(fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){0, 0, 4, 4},
                                    &invalid_style, rgba(1, 2, 3, 255),
                                    FGFX_BLEND_REPLACE) ==
         FGFX_ERR_INVALID);

  for (i = 0; i < FGFX_STATE_STACK_MAX; i++)
    {
      assert(fgfx_dl_push_state(&list) == FGFX_OK);
    }

  assert(fgfx_dl_push_state(&list) == FGFX_ERR_OVERFLOW);
  fgfx_display_list_deinit(&list);

  assert(fgfx_display_list_init(&list, FGFX_LAYER_STACK_MAX + 1u) ==
         FGFX_OK);
  for (i = 0; i < FGFX_LAYER_STACK_MAX; i++)
    {
      assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){0, 0, 4, 4}, 255,
                                 FGFX_BLEND_REPLACE) == FGFX_OK);
    }
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){0, 0, 4, 4}, 255,
                             FGFX_BLEND_REPLACE) == FGFX_ERR_OVERFLOW);
  fgfx_display_list_deinit(&list);
}

static void test_resource_capacity_nomem_contract(void)
{
  fgfx_resource_entry_t entries[1];
  fgfx_resource_registry_t registry;
  uint8_t pixels_a[8u * 8u * 4u];
  uint8_t pixels_b[8u * 8u * 4u];
  fgfx_surface_t surface_a = make_surface(pixels_a);
  fgfx_surface_t surface_b = make_surface(pixels_b);

  fgfx_resource_registry_init(&registry, entries, 1);
  assert(fgfx_resource_registry_register_surface(&registry, &surface_a,
                                                 FGFX_RESOURCE_SURFACE,
                                                 0) == FGFX_OK);
  assert(fgfx_resource_registry_register_surface(&registry, &surface_b,
                                                 FGFX_RESOURCE_SURFACE,
                                                 0) == FGFX_ERR_NOMEM);
  assert(fgfx_resource_registry_release(&registry, 9999) ==
         FGFX_ERR_INVALID);
}

static void test_trace_backend_unsupported_contract(void)
{
  uint8_t pixels[8u * 8u * 4u];
  fgfx_surface_t target = make_surface(pixels);
  fgfx_display_list_t list;
  fgfx_trace_event_t events[1];
  fgfx_trace_buffer_t trace;
  fgfx_trace_backend_t trace_backend;
  const fgfx_backend_t *backend;
  fgfx_diagnostics_t diag;

  memset(pixels, 0, sizeof(pixels));
  assert(fgfx_display_list_init(&list, 1) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(1, 2, 3, 255)) == FGFX_OK);
  fgfx_trace_buffer_init(&trace, events, 1);
  fgfx_trace_backend_init(&trace_backend, &trace, trace_caps());
  backend = fgfx_trace_backend_as_backend(&trace_backend);

  assert(backend->render(backend, &list, &target, &diag) ==
         FGFX_ERR_UNSUPPORTED);
  assert(diag.op_count == 1);
  assert(diag.unsupported_ops == 1);
  assert(trace.count == 1);
  assert(trace.events[0].kind == FGFX_TRACE_UNSUPPORTED_OP);

  fgfx_display_list_deinit(&list);
}

static void test_geometry_material_invalid_contracts(void)
{
  fgfx_display_list_t list;
  fgfx_vertex_t vertices[3];
  float positions[9];
  uint8_t colors[12];
  fgfx_vertex_stream_t streams[2];
  fgfx_vertex_attribute_desc_t color_only_attr;
  fgfx_vertex_array_t invalid_array;
  fgfx_material_t invalid_material;

  vertices[0] = (fgfx_vertex_t){-0.5f, -0.5f, 0.2f, 1.0f,
                                0.0f, 0.0f, {255, 255, 255, 255}};
  vertices[1] = (fgfx_vertex_t){0.5f, -0.5f, 0.2f, 1.0f,
                                1.0f, 0.0f, {255, 255, 255, 255}};
  vertices[2] = (fgfx_vertex_t){0.0f, 0.5f, 0.2f, 1.0f,
                                0.5f, 1.0f, {255, 255, 255, 255}};
  memcpy(positions,
         (float[]){-0.5f, -0.5f, 0.2f,
                   0.5f, -0.5f, 0.2f,
                   0.0f, 0.5f, 0.2f},
         sizeof(positions));
  memset(colors, 255, sizeof(colors));
  streams[0] = (fgfx_vertex_stream_t){positions, sizeof(float) * 3u};
  streams[1] = (fgfx_vertex_stream_t){colors, 4u};
  color_only_attr = (fgfx_vertex_attribute_desc_t)
    {FGFX_VERTEX_ATTR_COLOR0, FGFX_VERTEX_FORMAT_U8X4_UNORM, 1u, 0u};
  invalid_array = (fgfx_vertex_array_t)
    {FGFX_PRIMITIVE_TRIANGLES, streams, 2u, &color_only_attr, 1u, 3u, NULL};
  invalid_material = (fgfx_material_t)
    {FGFX_MATERIAL_TEXTURED, rgba(255, 255, 255, 255), NULL,
     {FGFX_FILTER_NEAREST, FGFX_TEXTURE_WRAP_CLAMP,
      FGFX_TEXTURE_WRAP_CLAMP}, 0u, 0u, NULL,
     FGFX_MATERIAL_SHADING_UNLIT};

  assert(fgfx_display_list_init(&list, 2) == FGFX_OK);
  assert(fgfx_dl_draw_vertex_array_ex(&list, &invalid_array, NULL, NULL,
                                      NULL) == FGFX_ERR_INVALID);
  assert(fgfx_dl_draw_vertices_material(&list, FGFX_PRIMITIVE_TRIANGLES,
                                        vertices, 3u, NULL, 0u,
                                        &invalid_material, NULL,
                                        FGFX_CULL_NONE,
                                        FGFX_DEPTH_ALWAYS, false,
                                        FGFX_BLEND_REPLACE) ==
         FGFX_ERR_INVALID);
  fgfx_display_list_deinit(&list);
}

int main(void)
{
  test_status_values_match_public_contract();
  test_display_list_invalid_and_overflow_contracts();
  test_resource_capacity_nomem_contract();
  test_trace_backend_unsupported_contract();
  test_geometry_material_invalid_contracts();
  return 0;
}
