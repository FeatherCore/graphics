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

static bool rect_eq(fgfx_rect_t a, fgfx_rect_t b)
{
  a = fgfx_rect_normalize(a);
  b = fgfx_rect_normalize(b);
  return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static bool region_contains(const fgfx_region_t *region, fgfx_rect_t rect)
{
  size_t i;

  for (i = 0; i < region->count; i++)
    {
      if (rect_eq(region->rects[i], rect))
        {
          return true;
        }
    }

  return false;
}

static fgfx_surface_t target_surface(uint32_t width, uint32_t height)
{
  fgfx_surface_t target;

  memset(&target, 0, sizeof(target));
  target.width = width;
  target.height = height;
  target.stride = width * 4;
  target.format = FGFX_FORMAT_RGBA8888;
  return target;
}

static void test_rect_helpers(void)
{
  fgfx_rect_t a = fgfx_rect_normalize((fgfx_rect_t){10, 12, -4, -6});
  fgfx_rect_t b = fgfx_rect_intersection((fgfx_rect_t){4, 4, 8, 8},
                                         (fgfx_rect_t){8, 2, 8, 8});

  assert(rect_eq(a, (fgfx_rect_t){6, 6, 4, 6}));
  assert(rect_eq(b, (fgfx_rect_t){8, 4, 4, 6}));
  assert(fgfx_rect_touches_or_overlaps((fgfx_rect_t){0, 0, 4, 4},
                                       (fgfx_rect_t){4, 0, 4, 4}));
  assert(rect_eq(fgfx_rect_union((fgfx_rect_t){0, 0, 4, 4},
                                 (fgfx_rect_t){8, 8, 2, 2}),
                 (fgfx_rect_t){0, 0, 10, 10}));
}

static void test_region_overflow(void)
{
  fgfx_rect_t storage[1];
  fgfx_region_t region;

  fgfx_region_init(&region, storage, 1);
  assert(fgfx_region_add_rect(&region, (fgfx_rect_t){0, 0, 4, 4}) == FGFX_OK);
  assert(fgfx_region_add_rect(&region, (fgfx_rect_t){10, 10, 2, 2}) == FGFX_OK);
  assert(region.overflow);
  assert(region.count == 1);
  assert(rect_eq(region.rects[0], (fgfx_rect_t){0, 0, 12, 12}));
}

static void test_dirty_analysis(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(128, 96);
  fgfx_rect_t dirty_storage[8];
  fgfx_region_t dirty;
  fgfx_point_t path[3] = {{60, 10}, {70, 10}, {65, 20}};
  uint8_t src_pixels[4 * 4 * 4];
  fgfx_surface_t src;

  memset(src_pixels, 0, sizeof(src_pixels));
  src = target_surface(4, 4);
  src.pixels = src_pixels;

  fgfx_region_init(&dirty, dirty_storage, 8);
  assert(fgfx_display_list_init(&list, 4) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 5, 10, 8},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_line(&list, 20, 20, 25, 22, rgba(0, 255, 0, 255),
                      FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_path(&list, path, 3, rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_blit(&list, &src, (fgfx_rect_t){0, 0, 4, 4},
                      (fgfx_rect_t){90, 40, 20, 10},
                      FGFX_FILTER_NEAREST, FGFX_BLEND_REPLACE,
                      FGFX_ALPHA_STRAIGHT) == FGFX_OK);

  assert(fgfx_display_list_analyze_dirty(&list, &target, &dirty) == FGFX_OK);
  assert(!dirty.overflow);
  assert(dirty.count == 4);
  assert(region_contains(&dirty, (fgfx_rect_t){4, 5, 10, 8}));
  assert(region_contains(&dirty, (fgfx_rect_t){20, 20, 6, 3}));
  assert(region_contains(&dirty, (fgfx_rect_t){60, 10, 11, 11}));
  assert(region_contains(&dirty, (fgfx_rect_t){90, 40, 20, 10}));

  fgfx_display_list_deinit(&list);
}

static void test_dirty_analysis_replays_path_state(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64);
  fgfx_rect_t dirty_storage[4];
  fgfx_region_t dirty;
  fgfx_point_t path[3] = {{2, 2}, {10, 2}, {6, 10}};
  fgfx_transform2d_t transform =
    {
      65536, 0, 4 * 65536,
      0, 65536, 2 * 65536
    };

  fgfx_region_init(&dirty, dirty_storage, 4);
  assert(fgfx_display_list_init(&list, 5) == FGFX_OK);
  assert(fgfx_dl_push_state(&list) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){8, 4, 4, 8}) ==
         FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_fill_path(&list, path, 3, rgba(0, 0, 255, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_OK);

  assert(fgfx_display_list_analyze_dirty(&list, &target, &dirty) == FGFX_OK);
  assert(!dirty.overflow);
  assert(dirty.count == 1);
  assert(region_contains(&dirty, (fgfx_rect_t){8, 4, 4, 8}));

  fgfx_display_list_deinit(&list);
}

static void test_dirty_analysis_replays_shape_state(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64);
  fgfx_rect_t dirty_storage[4];
  fgfx_region_t dirty;
  fgfx_transform2d_t transform =
    {
      65536, 0, 4 * 65536,
      0, 65536, 2 * 65536
    };

  fgfx_region_init(&dirty, dirty_storage, 4);
  assert(fgfx_display_list_init(&list, 5) == FGFX_OK);
  assert(fgfx_dl_push_state(&list) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){8, 7, 10, 4}) ==
         FGFX_OK);
  assert(fgfx_dl_fill_rounded_rect(&list, (fgfx_rect_t){2, 3, 10, 7},
                                   3, rgba(255, 0, 0, 255),
                                   FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_stroke_ellipse(&list, (fgfx_rect_t){40, 40, 8, 8},
                                2, rgba(0, 255, 0, 255),
                                FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_OK);

  assert(fgfx_display_list_analyze_dirty(&list, &target, &dirty) == FGFX_OK);
  assert(!dirty.overflow);
  assert(dirty.count == 1);
  assert(region_contains(&dirty, (fgfx_rect_t){12, 9, 4, 3}));

  fgfx_display_list_deinit(&list);
}

static void test_dirty_analysis_layer_composite_bounds(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64);
  fgfx_rect_t dirty_storage[4];
  fgfx_region_t dirty;

  fgfx_region_init(&dirty, dirty_storage, 4);
  assert(fgfx_display_list_init(&list, 5) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){12, 10, 16, 14},
                             192, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 64, 64},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){16, 14, 4, 4},
                             128, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){16, 14, 4, 4},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);

  assert(fgfx_display_list_analyze_dirty(&list, &target, &dirty) == FGFX_OK);
  assert(!dirty.overflow);
  assert(dirty.count == 1);
  assert(region_contains(&dirty, (fgfx_rect_t){12, 10, 16, 14}));

  fgfx_display_list_deinit(&list);
}

static void test_dirty_analysis_layer_replays_state_prefix(void)
{
  fgfx_display_list_t list;
  fgfx_surface_t target = target_surface(64, 64);
  fgfx_rect_t dirty_storage[4];
  fgfx_region_t dirty;
  fgfx_transform2d_t transform =
    {
      65536, 0, 4 * 65536,
      0, 65536, 2 * 65536
    };

  fgfx_region_init(&dirty, dirty_storage, 4);
  assert(fgfx_display_list_init(&list, 8) == FGFX_OK);
  assert(fgfx_dl_push_state(&list) == FGFX_OK);
  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){10, 10, 12, 12}) ==
         FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){8, 8, 16, 16},
                             255, FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){0, 0, 64, 64},
                           rgba(255, 0, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_OK);

  assert(fgfx_display_list_analyze_dirty(&list, &target, &dirty) == FGFX_OK);
  assert(!dirty.overflow);
  assert(dirty.count == 1);
  assert(region_contains(&dirty, (fgfx_rect_t){10, 10, 12, 12}));

  fgfx_display_list_deinit(&list);

  fgfx_region_clear(&dirty);
  assert(fgfx_display_list_init(&list, 6) == FGFX_OK);
  assert(fgfx_dl_push_state(&list) == FGFX_OK);
  assert(fgfx_dl_set_transform(&list, transform) == FGFX_OK);
  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){4, 4, 8, 8},
                             255, FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){4, 4, 8, 8},
                           rgba(0, 255, 0, 255),
                           FGFX_BLEND_REPLACE) == FGFX_OK);
  assert(fgfx_dl_end_layer(&list) == FGFX_OK);
  assert(fgfx_dl_pop_state(&list) == FGFX_OK);

  assert(fgfx_display_list_analyze_dirty(&list, &target, &dirty) == FGFX_OK);
  assert(!dirty.overflow);
  assert(dirty.count == 1);
  assert(region_contains(&dirty, (fgfx_rect_t){8, 6, 8, 8}));

  fgfx_display_list_deinit(&list);
}

static void test_tile_split(void)
{
  fgfx_surface_t target = target_surface(128, 96);
  fgfx_rect_t dirty_storage[1];
  fgfx_rect_t tile_storage[4];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_tile_policy_t policy = {32, 32};

  fgfx_region_init(&dirty, dirty_storage, 1);
  fgfx_region_init(&tiles, tile_storage, 4);
  assert(fgfx_region_add_rect(&dirty, (fgfx_rect_t){60, 60, 10, 10}) == FGFX_OK);
  assert(fgfx_region_build_tiles(&dirty, &target, &policy, &tiles) == FGFX_OK);
  assert(!tiles.overflow);
  assert(tiles.count == 4);
  assert(region_contains(&tiles, (fgfx_rect_t){60, 60, 4, 4}));
  assert(region_contains(&tiles, (fgfx_rect_t){64, 60, 6, 4}));
  assert(region_contains(&tiles, (fgfx_rect_t){60, 64, 4, 6}));
  assert(region_contains(&tiles, (fgfx_rect_t){64, 64, 6, 6}));
}

static void test_tile_overflow_fallback(void)
{
  fgfx_surface_t target = target_surface(128, 96);
  fgfx_rect_t dirty_storage[1];
  fgfx_rect_t tile_storage[1];
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_tile_policy_t policy = {16, 16};

  fgfx_region_init(&dirty, dirty_storage, 1);
  fgfx_region_init(&tiles, tile_storage, 1);
  assert(fgfx_region_add_rect(&dirty, (fgfx_rect_t){20, 20, 40, 40}) == FGFX_OK);
  assert(fgfx_region_build_tiles(&dirty, &target, &policy, &tiles) == FGFX_OK);
  assert(tiles.overflow);
  assert(tiles.count == 1);
  assert(rect_eq(tiles.rects[0], (fgfx_rect_t){20, 20, 40, 40}));
}

int main(void)
{
  test_rect_helpers();
  test_region_overflow();
  test_dirty_analysis();
  test_dirty_analysis_replays_path_state();
  test_dirty_analysis_replays_shape_state();
  test_dirty_analysis_layer_composite_bounds();
  test_dirty_analysis_layer_replays_state_prefix();
  test_tile_split();
  test_tile_overflow_fallback();
  puts("fgfx Clang/C planner tests passed");
  return 0;
}
