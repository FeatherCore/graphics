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

static fgfx_color_t pixel(const uint8_t *buffer, uint32_t width,
                          uint32_t x, uint32_t y)
{
  const uint8_t *p = buffer + (y * width + x) * 4;
  return rgba(p[0], p[1], p[2], p[3]);
}

static void test_2d(void)
{
  uint8_t buffer[32 * 32 * 4];
  uint8_t mask_pixels[8 * 8];
  fgfx_surface_t target;
  fgfx_surface_t mask;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_point_t path[3] = {{20, 20}, {28, 20}, {24, 28}};
  fgfx_color_t p;

  memset(buffer, 0, sizeof(buffer));
  memset(mask_pixels, 255, sizeof(mask_pixels));
  memset(&target, 0, sizeof(target));
  memset(&mask, 0, sizeof(mask));

  target.width = 32;
  target.height = 32;
  target.stride = 32 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;
  target.depth = NULL;
  target.depth_stride = 0;
  target.stencil = NULL;
  target.stencil_stride = 0;
  target.state = 0;

  mask.width = 8;
  mask.height = 8;
  mask.stride = 8;
  mask.format = FGFX_FORMAT_A8;
  mask.pixels = mask_pixels;
  mask.depth = NULL;
  mask.depth_stride = 0;
  mask.stencil = NULL;
  mask.stencil_stride = 0;
  mask.state = 0;

  assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 5, 10, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){16, 4, 8, 8},
                               rgba(0, 0, 0, 255),
                               rgba(0, 255, 0, 255), true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&list, &mask, (fgfx_rect_t){0, 0, 8, 8},
                            (fgfx_rect_t){2, 20, 8, 8},
                            rgba(0, 0, 255, 128),
                            FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_path(&list, path, 3, rgba(255, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);
  assert(ctx.diag.op_count == 5);

  p = pixel(buffer, 32, 6, 6);
  assert(p.r == 255 && p.g == 0 && p.b == 0 && p.a == 255);

  p = pixel(buffer, 32, 3, 22);
  assert(p.b > 100 && p.a == 255);

  p = pixel(buffer, 32, 24, 22);
  assert(p.r == 255 && p.g == 255 && p.b == 0);

  fgfx_display_list_deinit(&list);
}

static void test_3d(void)
{
  uint8_t buffer[32 * 32 * 4];
  float depth[32 * 32];
  fgfx_surface_t target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t vertices[3];
  fgfx_color_t p;
  size_t i;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));
  for (i = 0; i < 32 * 32; i++)
    {
      depth[i] = 1.0f;
    }

  target.width = 32;
  target.height = 32;
  target.stride = 32 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;
  target.depth = depth;
  target.depth_stride = 32;
  target.stencil = NULL;
  target.stencil_stride = 0;
  target.state = 0;

  vertices[0] = (fgfx_vertex_t){-0.8f, -0.8f, 0.2f, 1.0f, 0.0f, 0.0f,
                                {255, 0, 0, 255}};
  vertices[1] = (fgfx_vertex_t){0.8f, -0.8f, 0.2f, 1.0f, 1.0f, 0.0f,
                                {0, 255, 0, 255}};
  vertices[2] = (fgfx_vertex_t){0.0f, 0.8f, 0.2f, 1.0f, 0.5f, 1.0f,
                                {0, 0, 255, 255}};

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices(&list, FGFX_PRIMITIVE_TRIANGLES,
                               vertices, 3, NULL, 0, NULL, NULL,
                               FGFX_CULL_NONE, FGFX_DEPTH_LESS, true,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 32, 16, 16);
  assert(p.r != 0 || p.g != 0 || p.b != 0);
  assert(depth[16 * 32 + 16] < 1.0f);

  fgfx_display_list_deinit(&list);
}

static void test_3d_material_modes(void)
{
  uint8_t solid_buffer[32 * 32 * 4];
  uint8_t textured_buffer[32 * 32 * 4];
  uint8_t texture_pixels[2 * 2 * 4];
  fgfx_surface_t solid_target;
  fgfx_surface_t textured_target;
  fgfx_surface_t texture_surface;
  fgfx_texture_t texture;
  fgfx_material_t solid_material;
  fgfx_material_t textured_material;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t vertices[3];
  fgfx_vertex_buffer_t vb;
  uint16_t indices[3] = {0, 1, 2};
  fgfx_index_buffer_t ib;
  fgfx_mesh_t mesh;
  fgfx_color_t p;
  size_t i;

  memset(solid_buffer, 0, sizeof(solid_buffer));
  memset(textured_buffer, 0, sizeof(textured_buffer));
  for (i = 0; i < sizeof(texture_pixels) / 4; i++)
    {
      texture_pixels[i * 4 + 0] = 24;
      texture_pixels[i * 4 + 1] = 192;
      texture_pixels[i * 4 + 2] = 64;
      texture_pixels[i * 4 + 3] = 255;
    }

  solid_target = (fgfx_surface_t){32, 32, 32 * 4, FGFX_FORMAT_RGBA8888,
                                  solid_buffer, NULL, 0, NULL, 0, 0, 0, 0,
                                  NULL};
  textured_target = (fgfx_surface_t){32, 32, 32 * 4, FGFX_FORMAT_RGBA8888,
                                     textured_buffer, NULL, 0, NULL, 0, 0, 0,
                                     0, NULL};
  texture_surface = (fgfx_surface_t){2, 2, 2 * 4, FGFX_FORMAT_RGBA8888,
                                     texture_pixels, NULL, 0, NULL, 0, 0, 0,
                                     0, NULL};
  texture = (fgfx_texture_t){&texture_surface, 0, 0, NULL};

  vertices[0] = (fgfx_vertex_t){-0.8f, -0.8f, 0.2f, 1.0f, 0.0f, 0.0f,
                                {255, 0, 0, 255}};
  vertices[1] = (fgfx_vertex_t){0.8f, -0.8f, 0.2f, 1.0f, 1.0f, 0.0f,
                                {0, 255, 0, 255}};
  vertices[2] = (fgfx_vertex_t){0.0f, 0.8f, 0.2f, 1.0f, 0.5f, 1.0f,
                                {0, 0, 255, 255}};
  vb = (fgfx_vertex_buffer_t){vertices, 3, 0, 0, NULL};
  ib = (fgfx_index_buffer_t){indices, 3, FGFX_INDEX_U16, 0, 0, NULL};
  mesh = (fgfx_mesh_t){FGFX_PRIMITIVE_TRIANGLES, vb, &ib, 0, 0, NULL};

  solid_material = (fgfx_material_t){FGFX_MATERIAL_SOLID_COLOR,
                                     {180, 48, 220, 255},
                                     NULL,
                                     {FGFX_FILTER_NEAREST,
                                      FGFX_TEXTURE_WRAP_CLAMP,
                                      FGFX_TEXTURE_WRAP_CLAMP},
                                     0,
                                     0,
                                     NULL};
  textured_material = (fgfx_material_t){FGFX_MATERIAL_TEXTURED,
                                        {128, 255, 128, 255},
                                        &texture,
                                        {FGFX_FILTER_NEAREST,
                                         FGFX_TEXTURE_WRAP_CLAMP,
                                         FGFX_TEXTURE_WRAP_CLAMP},
                                        0,
                                        0,
                                        NULL};

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_mesh_material_ex(&list, &mesh, &solid_material, NULL,
                                       NULL) == FGFX_OK);
  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &solid_target) == FGFX_OK);
  p = pixel(solid_buffer, 32, 16, 16);
  assert(p.r == 180 && p.g == 48 && p.b == 220 && p.a == 255);
  fgfx_display_list_deinit(&list);

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_mesh_material_ex(&list, &mesh, &textured_material,
                                       NULL, NULL) == FGFX_OK);
  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &textured_target) == FGFX_OK);
  p = pixel(textured_buffer, 32, 16, 16);
  assert(p.r == 12 && p.g == 192 && p.b == 32 && p.a == 255);
  fgfx_display_list_deinit(&list);
}

static void test_3d_lambert_lighting(void)
{
  uint8_t directional_buffer[32 * 32 * 4];
  uint8_t point_buffer[32 * 32 * 4];
  fgfx_surface_t directional_target;
  fgfx_surface_t point_target;
  fgfx_material_t material;
  fgfx_3d_state_t state;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t vertices[3];
  fgfx_vertex_buffer_t vb;
  fgfx_mesh_t mesh;
  fgfx_color_t p;

  memset(directional_buffer, 0, sizeof(directional_buffer));
  memset(point_buffer, 0, sizeof(point_buffer));
  directional_target = (fgfx_surface_t){32, 32, 32 * 4,
                                        FGFX_FORMAT_RGBA8888,
                                        directional_buffer,
                                        NULL, 0, NULL, 0, 0, 0, 0, NULL};
  point_target = (fgfx_surface_t){32, 32, 32 * 4,
                                  FGFX_FORMAT_RGBA8888,
                                  point_buffer,
                                  NULL, 0, NULL, 0, 0, 0, 0, NULL};

  vertices[0] = (fgfx_vertex_t){-0.8f, -0.8f, 0.2f, 1.0f,
                                0.0f, 0.0f, {255, 255, 255, 255},
                                0.0f, 0.0f, 1.0f};
  vertices[1] = (fgfx_vertex_t){0.8f, -0.8f, 0.2f, 1.0f,
                                1.0f, 0.0f, {255, 255, 255, 255},
                                0.0f, 0.0f, 1.0f};
  vertices[2] = (fgfx_vertex_t){0.0f, 0.8f, 0.2f, 1.0f,
                                0.5f, 1.0f, {255, 255, 255, 255},
                                0.0f, 0.0f, 1.0f};
  vb = (fgfx_vertex_buffer_t){vertices, 3, 0, 0, NULL};
  mesh = (fgfx_mesh_t){FGFX_PRIMITIVE_TRIANGLES, vb, NULL, 0, 0, NULL};
  material = (fgfx_material_t){FGFX_MATERIAL_SOLID_COLOR,
                               {200, 100, 50, 255},
                               NULL,
                               {FGFX_FILTER_NEAREST,
                                FGFX_TEXTURE_WRAP_CLAMP,
                                FGFX_TEXTURE_WRAP_CLAMP},
                               0, 0, NULL,
                               FGFX_MATERIAL_SHADING_LAMBERT};

  state = fgfx_3d_state_default();
  state.lights[0] = (fgfx_light_t){FGFX_LIGHT_DIRECTIONAL,
                                   {255, 255, 255, 255},
                                   0.0f, 0.0f, 1.0f, 0.0f};
  state.light_count = 1;

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_mesh_material_ex(&list, &mesh, &material, NULL,
                                       &state) == FGFX_OK);
  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &directional_target) == FGFX_OK);
  p = pixel(directional_buffer, 32, 16, 16);
  assert(p.r == 200 && p.g == 100 && p.b == 50 && p.a == 255);
  fgfx_display_list_deinit(&list);

  state = fgfx_3d_state_default();
  state.ambient_light = (fgfx_color_t){32, 32, 32, 255};
  state.lights[0] = (fgfx_light_t){FGFX_LIGHT_POINT,
                                   {255, 255, 255, 255},
                                   0.0f, 0.0f, 1.0f, 4.0f};
  state.light_count = 1;

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_mesh_material_ex(&list, &mesh, &material, NULL,
                                       &state) == FGFX_OK);
  assert(fgfx_context_render(&ctx, &list, &point_target) == FGFX_OK);
  p = pixel(point_buffer, 32, 16, 16);
  assert(p.r > 32 && p.g > 16 && p.b > 8 && p.a == 255);
  fgfx_display_list_deinit(&list);
}

static void test_3d_points_lines_respect_clip_and_mask(void)
{
  uint8_t buffer[16 * 16 * 4];
  fgfx_surface_t target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t points[2];
  fgfx_vertex_t line[2];
  fgfx_3d_state_t state;
  fgfx_color_t p;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));

  target.width = 16;
  target.height = 16;
  target.stride = 16 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;

  points[0] = (fgfx_vertex_t){-0.733333f, 0.733333f, 0.2f, 1.0f,
                              0.0f, 0.0f, {255, 0, 0, 255}};
  points[1] = (fgfx_vertex_t){-0.333333f, 0.333333f, 0.2f, 1.0f,
                              0.0f, 0.0f, {255, 0, 0, 255}};

  line[0] = (fgfx_vertex_t){-0.466667f, -0.466667f, 0.2f, 1.0f,
                            0.0f, 0.0f, {255, 255, 0, 255}};
  line[1] = (fgfx_vertex_t){0.466667f, 0.466667f, 0.2f, 1.0f,
                            0.0f, 0.0f, {255, 255, 0, 255}};

  state = fgfx_3d_state_default();
  state.blend = FGFX_BLEND_REPLACE;

  assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_push_state(&list) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){4, 4, 8, 8}) == FGFX_OK);
  assert(fgfx_dl_draw_vertices_ex(&list, FGFX_PRIMITIVE_POINTS,
                                  points, 2, NULL, 0, NULL, NULL,
                                  &state) == FGFX_OK);
  state.color_write_mask = FGFX_COLOR_WRITE_G;
  assert(fgfx_dl_draw_vertices_ex(&list, FGFX_PRIMITIVE_LINES,
                                  line, 2, NULL, 0, NULL, NULL,
                                  &state) == FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 16, 2, 2);
  assert(p.r == 0 && p.g == 0 && p.b == 0 && p.a == 255);

  p = pixel(buffer, 16, 5, 5);
  assert(p.r == 255 && p.g == 0 && p.b == 0 && p.a == 255);

  p = pixel(buffer, 16, 8, 7);
  assert(p.r == 0 && p.g == 255 && p.b == 0 && p.a == 255);

  fgfx_display_list_deinit(&list);
}

static void test_3d_rgb565_texture_src_over(void)
{
  uint8_t buffer[24 * 24 * 4];
  uint8_t texture_pixels[2 * 2 * 2];
  fgfx_surface_t target;
  fgfx_surface_t texture;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t vertices[3];
  fgfx_3d_state_t state;
  fgfx_color_t p;
  size_t i;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));
  memset(&texture, 0, sizeof(texture));

  for (i = 0; i < sizeof(texture_pixels); i += 2)
    {
      texture_pixels[i] = 0x1fu;
      texture_pixels[i + 1] = 0x00u;
    }

  target.width = 24;
  target.height = 24;
  target.stride = 24 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;

  texture.width = 2;
  texture.height = 2;
  texture.stride = 4;
  texture.format = FGFX_FORMAT_RGB565;
  texture.pixels = texture_pixels;

  vertices[0] = (fgfx_vertex_t){-0.8f, -0.8f, 0.2f, 1.0f, 0.0f, 0.0f,
                                {255, 255, 255, 128}};
  vertices[1] = (fgfx_vertex_t){0.8f, -0.8f, 0.2f, 1.0f, 1.0f, 0.0f,
                                {255, 255, 255, 128}};
  vertices[2] = (fgfx_vertex_t){0.0f, 0.8f, 0.2f, 1.0f, 0.5f, 1.0f,
                                {255, 255, 255, 128}};

  state = fgfx_3d_state_default();
  state.blend = FGFX_BLEND_SRC_OVER;

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(255, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices_ex(&list, FGFX_PRIMITIVE_TRIANGLES,
                                  vertices, 3, NULL, 0, &texture, NULL,
                                  &state) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 24, 12, 12);
  assert(p.r >= 126 && p.r <= 128);
  assert(p.g == 0);
  assert(p.b >= 127 && p.b <= 129);
  assert(p.a == 255);

  fgfx_display_list_deinit(&list);
}

static void test_3d_near_plane_line_clip(void)
{
  uint8_t buffer[16 * 16 * 4];
  fgfx_surface_t target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t line[2];
  fgfx_color_t p;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));

  target.width = 16;
  target.height = 16;
  target.stride = 16 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;

  line[0] = (fgfx_vertex_t){0.0f, 0.0f, 0.0f, -0.000001f,
                            0.0f, 0.0f, {255, 0, 0, 255}};
  line[1] = (fgfx_vertex_t){0.2f, 0.0f, 0.0f, 1.0f,
                            0.0f, 0.0f, {0, 255, 0, 255}};

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices(&list, FGFX_PRIMITIVE_LINES,
                               line, 2, NULL, 0, NULL, NULL,
                               FGFX_CULL_NONE, FGFX_DEPTH_ALWAYS, false,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 16, 10, 8);
  assert(p.r != 0 || p.g != 0 || p.b != 0);

  fgfx_display_list_deinit(&list);
}

static void test_3d_near_plane_triangle_clip(void)
{
  uint8_t buffer[24 * 24 * 4];
  fgfx_surface_t target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t vertices[3];
  fgfx_color_t p;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));

  target.width = 24;
  target.height = 24;
  target.stride = 24 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;

  vertices[0] = (fgfx_vertex_t){0.0f, 0.0f, 0.0f, -0.000001f,
                                0.0f, 0.0f, {255, 0, 0, 255}};
  vertices[1] = (fgfx_vertex_t){-0.4f, -0.4f, 0.0f, 1.0f,
                                0.0f, 0.0f, {0, 255, 0, 255}};
  vertices[2] = (fgfx_vertex_t){0.4f, -0.4f, 0.0f, 1.0f,
                                0.0f, 0.0f, {0, 0, 255, 255}};

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices(&list, FGFX_PRIMITIVE_TRIANGLES,
                               vertices, 3, NULL, 0, NULL, NULL,
                               FGFX_CULL_NONE, FGFX_DEPTH_ALWAYS, false,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 24, 12, 18);
  assert(p.r != 0 || p.g != 0 || p.b != 0);

  fgfx_display_list_deinit(&list);
}

static void test_3d_near_plane_all_behind_noop(void)
{
  uint8_t buffer[16 * 16 * 4];
  fgfx_surface_t target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t vertices[3];
  fgfx_color_t p;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));

  target.width = 16;
  target.height = 16;
  target.stride = 16 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;

  vertices[0] = (fgfx_vertex_t){-0.2f, -0.2f, 0.0f, -0.000001f,
                                0.0f, 0.0f, {255, 0, 0, 255}};
  vertices[1] = (fgfx_vertex_t){0.2f, -0.2f, 0.0f, -0.000001f,
                                0.0f, 0.0f, {255, 0, 0, 255}};
  vertices[2] = (fgfx_vertex_t){0.0f, 0.2f, 0.0f, -0.000001f,
                                0.0f, 0.0f, {255, 0, 0, 255}};

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices(&list, FGFX_PRIMITIVE_TRIANGLES,
                               vertices, 3, NULL, 0, NULL, NULL,
                               FGFX_CULL_NONE, FGFX_DEPTH_ALWAYS, false,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 16, 8, 8);
  assert(p.r == 0 && p.g == 0 && p.b == 0 && p.a == 255);

  fgfx_display_list_deinit(&list);
}

static void test_3d_frustum_point_z_rejected(void)
{
  uint8_t buffer[16 * 16 * 4];
  fgfx_surface_t target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t point;
  fgfx_color_t p;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));

  target.width = 16;
  target.height = 16;
  target.stride = 16 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;

  point = (fgfx_vertex_t){0.0f, 0.0f, 2.0f, 1.0f,
                          0.0f, 0.0f, {255, 0, 0, 255}};

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices(&list, FGFX_PRIMITIVE_POINTS,
                               &point, 1, NULL, 0, NULL, NULL,
                               FGFX_CULL_NONE, FGFX_DEPTH_ALWAYS, false,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 16, 8, 8);
  assert(p.r == 0 && p.g == 0 && p.b == 0 && p.a == 255);

  fgfx_display_list_deinit(&list);
}

static void test_3d_depth_clip_mode_clamp_allows_far_point(void)
{
  uint8_t buffer[16 * 16 * 4];
  fgfx_surface_t target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t point;
  fgfx_3d_state_t state;
  fgfx_color_t p;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));

  target.width = 16;
  target.height = 16;
  target.stride = 16 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;

  point = (fgfx_vertex_t){0.0f, 0.0f, 2.0f, 1.0f,
                          0.0f, 0.0f, {255, 0, 0, 255}};
  state = fgfx_3d_state_default();
  state.depth_clip_mode = FGFX_DEPTH_CLIP_MODE_CLAMP;
  state.depth_clip = true;

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices_ex(&list, FGFX_PRIMITIVE_POINTS,
                                  &point, 1, NULL, 0, NULL, NULL,
                                  &state) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 16, 8, 8);
  assert(p.r == 255 && p.g == 0 && p.b == 0 && p.a == 255);

  fgfx_display_list_deinit(&list);
}

static void test_3d_depth_clip_mode_disabled_keeps_depth_clip_guard(void)
{
  uint8_t buffer[16 * 16 * 4];
  fgfx_surface_t target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t point;
  fgfx_3d_state_t state;
  fgfx_color_t p;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));

  target.width = 16;
  target.height = 16;
  target.stride = 16 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;

  point = (fgfx_vertex_t){0.0f, 0.0f, 2.0f, 1.0f,
                          0.0f, 0.0f, {255, 0, 0, 255}};
  state = fgfx_3d_state_default();
  state.depth_clip_mode = FGFX_DEPTH_CLIP_MODE_DISABLED;
  state.depth_clip = true;

  assert(fgfx_display_list_init(&list, 6) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices_ex(&list, FGFX_PRIMITIVE_POINTS,
                                  &point, 1, NULL, 0, NULL, NULL,
                                  &state) == FGFX_OK);
  point.color = rgba(0, 255, 0, 255);
  state.depth_clip = false;
  assert(fgfx_dl_draw_vertices_ex(&list, FGFX_PRIMITIVE_POINTS,
                                  &point, 1, NULL, 0, NULL, NULL,
                                  &state) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 16, 8, 8);
  assert(p.r == 0 && p.g == 255 && p.b == 0 && p.a == 255);

  fgfx_display_list_deinit(&list);
}

static void test_3d_frustum_line_xy_clip(void)
{
  uint8_t buffer[16 * 16 * 4];
  fgfx_surface_t target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t line[2];
  fgfx_color_t p;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));

  target.width = 16;
  target.height = 16;
  target.stride = 16 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;

  line[0] = (fgfx_vertex_t){-0.2f, 0.0f, 0.0f, 1.0f,
                            0.0f, 0.0f, {0, 255, 0, 255}};
  line[1] = (fgfx_vertex_t){2.0f, 0.0f, 0.0f, 1.0f,
                            0.0f, 0.0f, {255, 0, 0, 255}};

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices(&list, FGFX_PRIMITIVE_LINES,
                               line, 2, NULL, 0, NULL, NULL,
                               FGFX_CULL_NONE, FGFX_DEPTH_ALWAYS, false,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 16, 9, 8);
  assert(p.r != 0 || p.g != 0 || p.b != 0);

  fgfx_display_list_deinit(&list);
}

static void test_3d_frustum_triangle_z_clip(void)
{
  uint8_t buffer[16 * 16 * 4];
  fgfx_surface_t target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t vertices[3];
  fgfx_color_t p;

  memset(buffer, 0, sizeof(buffer));
  memset(&target, 0, sizeof(target));

  target.width = 16;
  target.height = 16;
  target.stride = 16 * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  target.pixels = buffer;

  vertices[0] = (fgfx_vertex_t){0.0f, 0.8f, 2.0f, 1.0f,
                                0.5f, 1.0f, {255, 0, 0, 255}};
  vertices[1] = (fgfx_vertex_t){-0.6f, -0.6f, 0.0f, 1.0f,
                                0.0f, 0.0f, {0, 255, 0, 255}};
  vertices[2] = (fgfx_vertex_t){0.6f, -0.6f, 0.0f, 1.0f,
                                1.0f, 0.0f, {0, 0, 255, 255}};

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices(&list, FGFX_PRIMITIVE_TRIANGLES,
                               vertices, 3, NULL, 0, NULL, NULL,
                               FGFX_CULL_NONE, FGFX_DEPTH_ALWAYS, false,
                               FGFX_BLEND_REPLACE) == FGFX_OK);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);

  p = pixel(buffer, 16, 8, 10);
  assert(p.r != 0 || p.g != 0 || p.b != 0);

  fgfx_display_list_deinit(&list);
}

static void test_3d_draw_mesh_matches_draw_vertices(void)
{
  uint8_t vertices_pixels[16 * 16 * 4];
  uint8_t mesh_pixels[16 * 16 * 4];
  uint8_t vertex_array_pixels[16 * 16 * 4];
  fgfx_surface_t vertices_target;
  fgfx_surface_t mesh_target;
  fgfx_surface_t vertex_array_target;
  fgfx_display_list_t list;
  fgfx_context_t ctx;
  fgfx_vertex_t vertices[3];
  float va_positions[9];
  uint8_t va_colors[12];
  fgfx_vertex_stream_t va_streams[2];
  fgfx_vertex_attribute_desc_t va_attrs[2];
  fgfx_vertex_attribute_desc_t invalid_va_attrs[1];
  fgfx_vertex_array_t vertex_array;
  fgfx_vertex_array_t invalid_vertex_array;
  uint16_t indices[3] = {0, 1, 2};
  fgfx_vertex_buffer_t vb;
  fgfx_index_buffer_t ib;
  uint16_t invalid_indices[3] = {0, 1, 4};
  fgfx_index_buffer_t invalid_ib;
  fgfx_mesh_t mesh;
  fgfx_mesh_t invalid_mesh;

  memset(vertices_pixels, 0, sizeof(vertices_pixels));
  memset(mesh_pixels, 0, sizeof(mesh_pixels));
  memset(vertex_array_pixels, 0, sizeof(vertex_array_pixels));
  memset(&vertices_target, 0, sizeof(vertices_target));
  memset(&mesh_target, 0, sizeof(mesh_target));
  memset(&vertex_array_target, 0, sizeof(vertex_array_target));

  vertices_target.width = mesh_target.width = vertex_array_target.width = 16;
  vertices_target.height = mesh_target.height = vertex_array_target.height = 16;
  vertices_target.stride = mesh_target.stride = vertex_array_target.stride =
    16 * 4;
  vertices_target.format = mesh_target.format = vertex_array_target.format =
    FGFX_FORMAT_RGBA8888;
  vertices_target.pixels = vertices_pixels;
  mesh_target.pixels = mesh_pixels;
  vertex_array_target.pixels = vertex_array_pixels;

  vertices[0] = (fgfx_vertex_t){-0.8f, -0.8f, 0.2f, 1.0f,
                                0.0f, 0.0f, {255, 0, 0, 255}};
  vertices[1] = (fgfx_vertex_t){0.8f, -0.8f, 0.2f, 1.0f,
                                0.0f, 0.0f, {255, 0, 0, 255}};
  vertices[2] = (fgfx_vertex_t){0.0f, 0.8f, 0.2f, 1.0f,
                                0.0f, 0.0f, {255, 0, 0, 255}};
  memcpy(va_positions,
         (float[]){-0.8f, -0.8f, 0.2f,
                   0.8f, -0.8f, 0.2f,
                   0.0f, 0.8f, 0.2f},
         sizeof(va_positions));
  memset(va_colors, 0, sizeof(va_colors));
  va_colors[0] = va_colors[4] = va_colors[8] = 255;
  va_colors[3] = va_colors[7] = va_colors[11] = 255;
  va_streams[0] = (fgfx_vertex_stream_t){va_positions, sizeof(float) * 3};
  va_streams[1] = (fgfx_vertex_stream_t){va_colors, 4};
  va_attrs[0] = (fgfx_vertex_attribute_desc_t)
    {FGFX_VERTEX_ATTR_POSITION, FGFX_VERTEX_FORMAT_FLOAT3, 0, 0};
  va_attrs[1] = (fgfx_vertex_attribute_desc_t)
    {FGFX_VERTEX_ATTR_COLOR0, FGFX_VERTEX_FORMAT_U8X4_UNORM, 1, 0};
  invalid_va_attrs[0] = (fgfx_vertex_attribute_desc_t)
    {FGFX_VERTEX_ATTR_COLOR0, FGFX_VERTEX_FORMAT_U8X4_UNORM, 1, 0};
  vb = (fgfx_vertex_buffer_t){vertices, 3, 0, 0, NULL};
  ib = (fgfx_index_buffer_t){indices, 3, FGFX_INDEX_U16, 0, 0, NULL};
  vertex_array = (fgfx_vertex_array_t){FGFX_PRIMITIVE_TRIANGLES, va_streams,
                                       2, va_attrs, 2, 3, &ib};
  invalid_vertex_array =
    (fgfx_vertex_array_t){FGFX_PRIMITIVE_TRIANGLES, va_streams,
                          2, invalid_va_attrs, 1, 3, &ib};
  mesh = (fgfx_mesh_t){FGFX_PRIMITIVE_TRIANGLES, vb, &ib, 0, 0, NULL};
  invalid_ib = (fgfx_index_buffer_t){invalid_indices, 3, FGFX_INDEX_U16,
                                     0, 0, NULL};
  invalid_mesh = (fgfx_mesh_t){FGFX_PRIMITIVE_TRIANGLES, vb, &invalid_ib,
                               0, 0, NULL};

  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertices(&list, FGFX_PRIMITIVE_TRIANGLES,
                               vertices, 3, NULL, 0, NULL, NULL,
                               FGFX_CULL_NONE, FGFX_DEPTH_ALWAYS, false,
                               FGFX_BLEND_REPLACE) == FGFX_OK);
  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &list, &vertices_target) == FGFX_OK);
  fgfx_display_list_clear(&list);

  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_mesh(&list, &mesh, NULL, NULL, FGFX_CULL_NONE,
                           FGFX_DEPTH_ALWAYS, false,
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_context_render(&ctx, &list, &mesh_target) == FGFX_OK);

  assert(memcmp(vertices_pixels, mesh_pixels, sizeof(vertices_pixels)) == 0);
  fgfx_display_list_clear(&list);
  assert(fgfx_dl_clear(&list, rgba(0, 0, 0, 255)) == FGFX_OK);
  assert(fgfx_dl_draw_vertex_array_ex(&list, &vertex_array, NULL, NULL,
                                      NULL) == FGFX_OK);
  assert(fgfx_context_render(&ctx, &list, &vertex_array_target) == FGFX_OK);

  assert(memcmp(vertices_pixels, vertex_array_pixels,
                sizeof(vertices_pixels)) == 0);
  assert(fgfx_dl_draw_mesh(&list, &invalid_mesh, NULL, NULL, FGFX_CULL_NONE,
                           FGFX_DEPTH_ALWAYS, false,
                           FGFX_BLEND_REPLACE) == FGFX_ERR_INVALID);
  assert(fgfx_dl_draw_vertex_array_ex(&list, &invalid_vertex_array, NULL,
                                      NULL, NULL) == FGFX_ERR_INVALID);
  fgfx_display_list_deinit(&list);
}

#include "fgfx_vector_tests.inc"

int main(void)
{
  test_2d();
  test_3d();
  test_3d_material_modes();
  test_3d_lambert_lighting();
  test_3d_points_lines_respect_clip_and_mask();
  test_3d_rgb565_texture_src_over();
  test_3d_near_plane_line_clip();
  test_3d_near_plane_triangle_clip();
  test_3d_near_plane_all_behind_noop();
  test_3d_frustum_point_z_rejected();
  test_3d_depth_clip_mode_clamp_allows_far_point();
  test_3d_depth_clip_mode_disabled_keeps_depth_clip_guard();
  test_3d_frustum_line_xy_clip();
  test_3d_frustum_triangle_z_clip();
  test_3d_draw_mesh_matches_draw_vertices();
  fgfx_run_vector_tests();
  puts("fgfx Clang/C smoke tests passed");
  return 0;
}
