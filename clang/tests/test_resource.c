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

static fgfx_surface_t surface_with_state(uint32_t state)
{
  fgfx_surface_t surface;

  memset(&surface, 0, sizeof(surface));
  surface.width = 16;
  surface.height = 16;
  surface.stride = 16 * 4;
  surface.format = FGFX_FORMAT_RGBA8888;
  surface.state = state;
  return surface;
}

static fgfx_barrier_plan_t plan_with_storage(fgfx_barrier_op_t *ops,
                                             size_t capacity)
{
  fgfx_barrier_plan_t plan;

  fgfx_barrier_plan_init(&plan, ops, capacity);
  return plan;
}

static void test_cpu_write_to_gpu_read(void)
{
  fgfx_surface_t surface = surface_with_state(0);
  fgfx_barrier_op_t ops[4];
  fgfx_barrier_plan_t plan = plan_with_storage(ops, 4);

  fgfx_surface_set_resource(&surface, 42, 7);
  assert(fgfx_surface_commit(&surface, FGFX_SURFACE_CPU_WRITE) == FGFX_OK);
  assert((surface.state & FGFX_SURFACE_DIRTY_CPU) != 0);
  assert(surface.generation == 8);
  assert(fgfx_surface_prepare(&surface, FGFX_SURFACE_GPU_READ,
                              &plan) == FGFX_OK);

  assert(!plan.overflow);
  assert(plan.count == 2);
  assert(plan.ops[0] == FGFX_BARRIER_FLUSH_CPU);
  assert(plan.ops[1] == FGFX_BARRIER_OWNERSHIP_TRANSFER);
  assert((surface.state & FGFX_SURFACE_GPU_READ) != 0);
  assert((surface.state & FGFX_SURFACE_DIRTY_CPU) == 0);
}

static void test_gpu_write_to_cpu_read(void)
{
  fgfx_surface_t surface = surface_with_state(FGFX_SURFACE_GPU_WRITE |
                                              FGFX_SURFACE_DIRTY_GPU);
  fgfx_barrier_op_t ops[4];
  fgfx_barrier_plan_t plan = plan_with_storage(ops, 4);

  assert(fgfx_surface_prepare(&surface, FGFX_SURFACE_CPU_READ,
                              &plan) == FGFX_OK);

  assert(!plan.overflow);
  assert(plan.count == 3);
  assert(plan.ops[0] == FGFX_BARRIER_WAIT_GPU);
  assert(plan.ops[1] == FGFX_BARRIER_INVALIDATE_CPU);
  assert(plan.ops[2] == FGFX_BARRIER_OWNERSHIP_TRANSFER);
  assert((surface.state & FGFX_SURFACE_CPU_READ) != 0);
  assert((surface.state & FGFX_SURFACE_DIRTY_GPU) == 0);
}

static void test_surface_resource_identity_helpers(void)
{
  fgfx_surface_t surface = surface_with_state(0);

  assert(!fgfx_surface_has_resource_identity(&surface));
  fgfx_surface_set_resource(&surface, 123, 9);
  assert(fgfx_surface_has_resource_identity(&surface));
  assert(surface.resource_id == 123);
  assert(surface.generation == 9);
  fgfx_surface_bump_generation(&surface);
  assert(surface.generation == 10);
}

static void test_resource_registry_lifecycle(void)
{
  fgfx_resource_entry_t entries[1];
  fgfx_resource_registry_t registry;
  fgfx_surface_t surface = surface_with_state(0);
  fgfx_surface_t other = surface_with_state(0);
  fgfx_resource_entry_t *entry;
  uint64_t resource_id;
  uint64_t generation;

  fgfx_resource_registry_init(&registry, entries, 1);
  assert(fgfx_resource_registry_register_surface(&registry, &surface,
                                                 FGFX_RESOURCE_MASK,
                                                 0) == FGFX_OK);
  assert(fgfx_surface_has_resource_identity(&surface));
  assert(surface.resource_id == 1);
  assert(surface.generation == 1);
  assert(surface.resource_entry == &entries[0]);
  assert(entries[0].valid);
  assert(entries[0].kind == FGFX_RESOURCE_MASK);
  assert(registry.count == 1);
  assert(fgfx_resource_registry_set_cache_policy(
           &registry, surface.resource_id, FGFX_CACHE_CLASS_MASK,
           FGFX_CACHE_PRIORITY_PINNED, 256, 0x55) == FGFX_OK);
  assert(entries[0].cache_class == FGFX_CACHE_CLASS_MASK);
  assert(entries[0].cache_priority == FGFX_CACHE_PRIORITY_PINNED);
  assert(entries[0].cache_bytes == 256);
  assert(entries[0].cache_flags == 0x55);

  assert(fgfx_resource_registry_register_surface(&registry, &other,
                                                 FGFX_RESOURCE_SURFACE,
                                                 0) == FGFX_ERR_NOMEM);

  assert(fgfx_surface_commit(&surface, FGFX_SURFACE_CPU_WRITE) == FGFX_OK);
  assert(surface.generation == 2);
  assert(entries[0].generation == 2);

  resource_id = surface.resource_id;
  assert(fgfx_resource_registry_bump(&registry, resource_id,
                                     &generation) == FGFX_OK);
  assert(generation == 3);
  entry = fgfx_resource_registry_find(&registry, resource_id);
  assert(entry != NULL);
  fgfx_surface_attach_resource(&surface, entry);
  assert(surface.generation == 3);

  assert(fgfx_resource_registry_release(&registry, resource_id) == FGFX_OK);
  assert(registry.count == 0);
  assert(fgfx_resource_registry_find(&registry, resource_id) == NULL);
  assert(fgfx_resource_registry_release(&registry,
                                        resource_id) == FGFX_ERR_INVALID);
}

static fgfx_surface_t a8_surface(uint32_t width, uint32_t height,
                                 uint32_t stride, uint8_t *pixels,
                                 uint64_t resource_id, uint64_t generation)
{
  fgfx_surface_t surface;

  memset(&surface, 0, sizeof(surface));
  surface.width = width;
  surface.height = height;
  surface.stride = stride;
  surface.format = FGFX_FORMAT_A8;
  surface.pixels = pixels;
  fgfx_surface_set_resource(&surface, resource_id, generation);
  return surface;
}

static fgfx_surface_t rgba_surface(uint32_t width, uint32_t height,
                                   uint8_t *pixels)
{
  fgfx_surface_t surface;

  memset(&surface, 0, sizeof(surface));
  surface.width = width;
  surface.height = height;
  surface.stride = width * 4;
  surface.format = FGFX_FORMAT_RGBA8888;
  surface.pixels = pixels;
  return surface;
}

static bool pixels_equal(const uint8_t *a, const uint8_t *b, size_t len)
{
  return memcmp(a, b, len) == 0;
}

static void test_resource_cache_store_lookup_invalidate(void)
{
  uint8_t pixels[12] =
    {
      1, 2, 3, 4, 99, 99,
      5, 6, 7, 8, 88, 88
    };
  uint8_t cache_pixels[16];
  fgfx_resource_cache_entry_t entries[2];
  fgfx_resource_cache_t cache;
  fgfx_surface_t surface = a8_surface(4, 2, 6, pixels, 7, 3);
  fgfx_surface_t cached;
  fgfx_cache_decision_t decision = FGFX_CACHE_DECISION_REJECT;

  fgfx_resource_cache_init(&cache, entries, 2, cache_pixels,
                           sizeof(cache_pixels));
  assert(fgfx_resource_cache_store_surface(&cache, &surface,
                                           FGFX_CACHE_CLASS_MASK,
                                           FGFX_CACHE_PRIORITY_NORMAL,
                                           &decision) == FGFX_OK);
  assert(decision == FGFX_CACHE_DECISION_STORE);
  assert(cache.entry_count == 1);
  assert(cache.pixels_used == 8);

  assert(fgfx_resource_cache_lookup_surface(&cache, 7, 3,
                                            FGFX_CACHE_CLASS_MASK,
                                            &cached));
  assert(cached.width == 4);
  assert(cached.height == 2);
  assert(cached.stride == 4);
  assert(cached.pixels[0] == 1);
  assert(cached.pixels[3] == 4);
  assert(cached.pixels[4] == 5);
  assert(cached.pixels[7] == 8);
  assert(!fgfx_resource_cache_lookup_surface(&cache, 7, 4,
                                             FGFX_CACHE_CLASS_MASK,
                                             &cached));

  fgfx_resource_cache_invalidate_resource(&cache, 7);
  assert(!fgfx_resource_cache_lookup_surface(&cache, 7, 3,
                                             FGFX_CACHE_CLASS_MASK,
                                             &cached));
}

static void test_resource_cache_policy_and_budget(void)
{
  uint8_t pixels_a[4] = {1, 2, 3, 4};
  uint8_t pixels_b[4] = {5, 6, 7, 8};
  uint8_t cache_pixels[8];
  fgfx_resource_cache_entry_t entries[2];
  fgfx_resource_cache_t cache;
  fgfx_cache_policy_t policy;
  fgfx_surface_t a = a8_surface(2, 2, 2, pixels_a, 1, 1);
  fgfx_surface_t b = a8_surface(2, 2, 2, pixels_b, 2, 1);
  fgfx_surface_t cached;
  fgfx_cache_decision_t decision = FGFX_CACHE_DECISION_REJECT;

  fgfx_resource_cache_init(&cache, entries, 2, cache_pixels,
                           sizeof(cache_pixels));
  policy.cache_class = FGFX_CACHE_CLASS_MASK;
  policy.default_priority = FGFX_CACHE_PRIORITY_NORMAL;
  policy.byte_budget = 4;
  policy.entry_budget = 1;
  policy.allow_evict = true;
  policy.allow_store = true;
  fgfx_resource_cache_set_policy(&cache, &policy);

  assert(fgfx_resource_cache_store_surface(&cache, &a,
                                           FGFX_CACHE_CLASS_MASK,
                                           FGFX_CACHE_PRIORITY_NORMAL,
                                           &decision) == FGFX_OK);
  assert(decision == FGFX_CACHE_DECISION_STORE);
  assert(fgfx_resource_cache_store_surface(&cache, &b,
                                           FGFX_CACHE_CLASS_MASK,
                                           FGFX_CACHE_PRIORITY_NORMAL,
                                           &decision) == FGFX_OK);
  assert(decision == FGFX_CACHE_DECISION_EVICT_AND_STORE);
  assert(!fgfx_resource_cache_lookup_surface(&cache, 1, 1,
                                             FGFX_CACHE_CLASS_MASK,
                                             &cached));
  assert(fgfx_resource_cache_lookup_surface(&cache, 2, 1,
                                            FGFX_CACHE_CLASS_MASK,
                                            &cached));

  fgfx_resource_cache_clear(&cache);
  assert(fgfx_resource_cache_store_surface(&cache, &a,
                                           FGFX_CACHE_CLASS_MASK,
                                           FGFX_CACHE_PRIORITY_PINNED,
                                           &decision) == FGFX_OK);
  assert(fgfx_resource_cache_store_surface(&cache, &b,
                                           FGFX_CACHE_CLASS_MASK,
                                           FGFX_CACHE_PRIORITY_NORMAL,
                                           &decision) == FGFX_OK);
  assert(decision == FGFX_CACHE_DECISION_BYPASS);
  assert(!fgfx_resource_cache_lookup_surface(&cache, 2, 1,
                                             FGFX_CACHE_CLASS_MASK,
                                             &cached));

  fgfx_resource_cache_clear(&cache);
  policy.allow_store = false;
  fgfx_resource_cache_set_policy(&cache, &policy);
  assert(fgfx_resource_cache_store_surface(&cache, &a,
                                           FGFX_CACHE_CLASS_MASK,
                                           FGFX_CACHE_PRIORITY_NORMAL,
                                           &decision) == FGFX_OK);
  assert(decision == FGFX_CACHE_DECISION_BYPASS);
  assert(cache.entry_count == 0);

  fgfx_resource_cache_clear(&cache);
  fgfx_resource_cache_set_policy(&cache, NULL);
  assert(fgfx_resource_cache_store_surface(&cache, &a,
                                           FGFX_CACHE_CLASS_GLYPH_ATLAS,
                                           FGFX_CACHE_PRIORITY_NORMAL,
                                           &decision) == FGFX_OK);
  assert(fgfx_resource_cache_lookup_surface(&cache, 1, 1,
                                            FGFX_CACHE_CLASS_GLYPH_ATLAS,
                                            &cached));
}

static void test_resource_cache_pixel_arena_shortage(void)
{
  uint8_t pixels[16];
  uint8_t cache_pixels[3];
  fgfx_resource_cache_entry_t entries[1];
  fgfx_resource_cache_t cache;
  fgfx_surface_t surface = a8_surface(4, 1, 4, pixels, 11, 1);
  fgfx_cache_decision_t decision = FGFX_CACHE_DECISION_STORE;

  fgfx_resource_cache_init(&cache, entries, 1, cache_pixels,
                           sizeof(cache_pixels));
  assert(fgfx_resource_cache_store_surface(&cache, &surface,
                                           FGFX_CACHE_CLASS_MASK,
                                           FGFX_CACHE_PRIORITY_NORMAL,
                                           &decision) == FGFX_ERR_NOMEM);
  assert(decision == FGFX_CACHE_DECISION_REJECT);
  assert(cache.entry_count == 0);
}

static void test_glyph_atlas_allocate_upload_and_mask_view(void)
{
  uint8_t atlas_pixels[32];
  uint8_t glyph_a[6] = {1, 2, 3, 4, 5, 6};
  uint8_t glyph_b[8] = {7, 8, 9, 10, 11, 12, 13, 14};
  uint8_t glyph_c[6] = {15, 16, 17, 18, 19, 20};
  fgfx_glyph_atlas_entry_t atlas_entries[3];
  fgfx_resource_entry_t resource_entries[1];
  fgfx_resource_registry_t registry;
  fgfx_glyph_atlas_t atlas;
  fgfx_surface_t mask;
  fgfx_rect_t rect;
  fgfx_rect_t mask_rect;
  uint64_t atlas_resource_id;

  memset(atlas_pixels, 0, sizeof(atlas_pixels));
  fgfx_glyph_atlas_init(&atlas, atlas_pixels, 8, 4, 8,
                        atlas_entries, 3);
  fgfx_resource_registry_init(&registry, resource_entries, 1);
  assert(fgfx_resource_registry_register_surface(&registry, &atlas.surface,
                                                 FGFX_RESOURCE_GLYPH_ATLAS,
                                                 0) == FGFX_OK);
  atlas_resource_id = atlas.surface.resource_id;

  assert(fgfx_glyph_atlas_upload(&atlas, 10, 3, 2, glyph_a, 3,
                                 &rect) == FGFX_OK);
  assert(rect.x == 0 && rect.y == 0 && rect.w == 3 && rect.h == 2);
  assert(atlas.surface.generation == 2);
  assert(resource_entries[0].generation == 2);
  assert(atlas_pixels[0] == 1);
  assert(atlas_pixels[2] == 3);
  assert(atlas_pixels[8] == 4);

  assert(fgfx_glyph_atlas_upload(&atlas, 11, 4, 2, glyph_b, 4,
                                 &rect) == FGFX_OK);
  assert(rect.x == 3 && rect.y == 0 && rect.w == 4 && rect.h == 2);
  assert(fgfx_glyph_atlas_upload(&atlas, 12, 3, 2, glyph_c, 3,
                                 &rect) == FGFX_OK);
  assert(rect.x == 0 && rect.y == 2 && rect.w == 3 && rect.h == 2);

  assert(fgfx_glyph_atlas_query(&atlas, 11, &rect));
  assert(rect.x == 3 && rect.y == 0);
  assert(fgfx_glyph_atlas_mask_view(&atlas, 11, &mask, &mask_rect));
  assert(mask.width == 4);
  assert(mask.height == 2);
  assert(mask.stride == 8);
  assert(mask.format == FGFX_FORMAT_A8);
  assert(mask.pixels[0] == 7);
  assert(mask.pixels[8] == 11);
  assert(mask.resource_id == atlas_resource_id);
  assert(mask.generation == atlas.surface.generation);
  assert(mask_rect.x == 0 && mask_rect.y == 0 &&
         mask_rect.w == 4 && mask_rect.h == 2);
  assert(fgfx_glyph_atlas_allocate(&atlas, 13, 1, 1,
                                   &rect) == FGFX_ERR_NOMEM);
}

static void test_glyph_run_expands_to_mask_blends(void)
{
  uint8_t atlas_pixels[32];
  uint8_t glyph_a[4] = {255, 128, 64, 0};
  uint8_t glyph_b[4] = {0, 64, 128, 255};
  fgfx_glyph_atlas_entry_t atlas_entries[2];
  fgfx_glyph_atlas_t atlas;
  fgfx_display_list_t manual;
  fgfx_display_list_t expanded;
  fgfx_context_t ctx;
  uint8_t manual_pixels[8 * 5 * 4];
  uint8_t expanded_pixels[8 * 5 * 4];
  fgfx_surface_t manual_target = rgba_surface(8, 5, manual_pixels);
  fgfx_surface_t expanded_target = rgba_surface(8, 5, expanded_pixels);
  fgfx_surface_t manual_masks[2];
  fgfx_rect_t manual_mask_rects[2];
  fgfx_surface_t expanded_masks[2];
  fgfx_rect_t expanded_mask_rects[2];
  fgfx_glyph_run_expand_t storage;
  fgfx_glyph_instance_t glyphs[2] =
    {
      {1, 1, 1},
      {2, 4, 2}
    };
  fgfx_color_t clear = {4, 5, 6, 255};
  fgfx_color_t color = {200, 20, 40, 255};

  memset(atlas_pixels, 0, sizeof(atlas_pixels));
  fgfx_glyph_atlas_init(&atlas, atlas_pixels, 8, 4, 8,
                        atlas_entries, 2);
  assert(fgfx_glyph_atlas_upload(&atlas, 1, 2, 2, glyph_a, 2,
                                 NULL) == FGFX_OK);
  assert(fgfx_glyph_atlas_upload(&atlas, 2, 2, 2, glyph_b, 2,
                                 NULL) == FGFX_OK);

  assert(fgfx_display_list_init(&manual, 8) == FGFX_OK);
  assert(fgfx_display_list_init(&expanded, 8) == FGFX_OK);
  assert(fgfx_dl_clear(&manual, clear) == FGFX_OK);
  assert(fgfx_dl_clear(&expanded, clear) == FGFX_OK);

  assert(fgfx_glyph_atlas_mask_view(&atlas, 1, &manual_masks[0],
                                    &manual_mask_rects[0]));
  assert(fgfx_glyph_atlas_mask_view(&atlas, 2, &manual_masks[1],
                                    &manual_mask_rects[1]));
  assert(fgfx_dl_mask_blend(&manual, &manual_masks[0],
                            manual_mask_rects[0],
                            (fgfx_rect_t){1, 1, 2, 2},
                            color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&manual, &manual_masks[1],
                            manual_mask_rects[1],
                            (fgfx_rect_t){4, 2, 2, 2},
                            color, FGFX_BLEND_SRC_OVER) == FGFX_OK);

  storage.mask_views = expanded_masks;
  storage.mask_rects = expanded_mask_rects;
  storage.capacity = 2;
  storage.count = 99;
  assert(fgfx_dl_glyph_run_mask_blend(&expanded, &atlas, glyphs, 2,
                                      color, FGFX_BLEND_SRC_OVER,
                                      &storage) == FGFX_OK);
  assert(storage.count == 2);
  assert(fgfx_display_list_count(&expanded) == 3);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &manual, &manual_target) == FGFX_OK);
  assert(fgfx_context_render(&ctx, &expanded, &expanded_target) == FGFX_OK);
  assert(pixels_equal(manual_pixels, expanded_pixels,
                      sizeof(manual_pixels)));

  storage.capacity = 1;
  assert(fgfx_dl_glyph_run_mask_blend(&expanded, &atlas, glyphs, 2,
                                      color, FGFX_BLEND_SRC_OVER,
                                      &storage) == FGFX_ERR_INVALID);
  glyphs[0].glyph_id = 99;
  storage.capacity = 2;
  assert(fgfx_dl_glyph_run_mask_blend(&expanded, &atlas, glyphs, 1,
                                      color, FGFX_BLEND_SRC_OVER,
                                      &storage) == FGFX_ERR_INVALID);

  fgfx_display_list_deinit(&manual);
  fgfx_display_list_deinit(&expanded);
}

static void test_text_layout_and_text_mask_blend(void)
{
  uint8_t atlas_pixels[32];
  uint8_t glyph_a[4] = {255, 128, 64, 0};
  uint8_t glyph_b[4] = {0, 64, 128, 255};
  fgfx_glyph_atlas_entry_t atlas_entries[2];
  fgfx_glyph_atlas_t atlas;
  fgfx_display_list_t manual;
  fgfx_display_list_t text;
  fgfx_context_t ctx;
  uint8_t manual_pixels[10 * 6 * 4];
  uint8_t text_pixels[10 * 6 * 4];
  fgfx_surface_t manual_target = rgba_surface(10, 6, manual_pixels);
  fgfx_surface_t text_target = rgba_surface(10, 6, text_pixels);
  fgfx_surface_t manual_masks[2];
  fgfx_rect_t manual_mask_rects[2];
  fgfx_surface_t text_masks[2];
  fgfx_rect_t text_mask_rects[2];
  fgfx_glyph_run_expand_t storage;
  fgfx_glyph_instance_t instances[2];
  fgfx_text_glyph_t glyphs[2] =
    {
      {1, 3, 1, -1},
      {2, 4, 0, 0}
    };
  fgfx_text_layout_t layout;
  fgfx_text_layout_t empty;
  fgfx_color_t clear = {4, 5, 6, 255};
  fgfx_color_t color = {200, 20, 40, 255};

  memset(atlas_pixels, 0, sizeof(atlas_pixels));
  fgfx_glyph_atlas_init(&atlas, atlas_pixels, 8, 4, 8,
                        atlas_entries, 2);
  assert(fgfx_glyph_atlas_upload(&atlas, 1, 2, 2, glyph_a, 2,
                                 NULL) == FGFX_OK);
  assert(fgfx_glyph_atlas_upload(&atlas, 2, 2, 2, glyph_b, 2,
                                 NULL) == FGFX_OK);

  memset(&layout, 0, sizeof(layout));
  layout.baseline_x = 1;
  layout.baseline_y = 2;
  layout.glyphs = glyphs;
  layout.glyph_count = 2;
  layout.instances = instances;
  layout.capacity = 2;
  assert(fgfx_text_layout_glyphs(&layout) == FGFX_OK);
  assert(layout.count == 2);
  assert(instances[0].glyph_id == 1);
  assert(instances[0].x == 2 && instances[0].y == 1);
  assert(instances[1].glyph_id == 2);
  assert(instances[1].x == 4 && instances[1].y == 2);

  layout.capacity = 1;
  assert(fgfx_text_layout_glyphs(&layout) == FGFX_ERR_NOMEM);
  memset(&empty, 0, sizeof(empty));
  empty.count = 99;
  assert(fgfx_text_layout_glyphs(&empty) == FGFX_OK);
  assert(empty.count == 0);
  layout.capacity = 2;

  assert(fgfx_display_list_init(&manual, 8) == FGFX_OK);
  assert(fgfx_display_list_init(&text, 8) == FGFX_OK);
  assert(fgfx_dl_clear(&manual, clear) == FGFX_OK);
  assert(fgfx_dl_clear(&text, clear) == FGFX_OK);

  assert(fgfx_glyph_atlas_mask_view(&atlas, 1, &manual_masks[0],
                                    &manual_mask_rects[0]));
  assert(fgfx_glyph_atlas_mask_view(&atlas, 2, &manual_masks[1],
                                    &manual_mask_rects[1]));
  assert(fgfx_dl_mask_blend(&manual, &manual_masks[0],
                            manual_mask_rects[0],
                            (fgfx_rect_t){2, 1, 2, 2},
                            color, FGFX_BLEND_SRC_OVER) == FGFX_OK);
  assert(fgfx_dl_mask_blend(&manual, &manual_masks[1],
                            manual_mask_rects[1],
                            (fgfx_rect_t){4, 2, 2, 2},
                            color, FGFX_BLEND_SRC_OVER) == FGFX_OK);

  storage.mask_views = text_masks;
  storage.mask_rects = text_mask_rects;
  storage.capacity = 2;
  storage.count = 99;
  assert(fgfx_dl_text_mask_blend(&text, &atlas, &layout, color,
                                 FGFX_BLEND_SRC_OVER, &storage) == FGFX_OK);
  assert(storage.count == 2);
  assert(layout.count == 2);

  fgfx_context_init(&ctx);
  assert(fgfx_context_render(&ctx, &manual, &manual_target) == FGFX_OK);
  assert(fgfx_context_render(&ctx, &text, &text_target) == FGFX_OK);
  assert(pixels_equal(manual_pixels, text_pixels, sizeof(manual_pixels)));

  glyphs[0].glyph_id = 99;
  assert(fgfx_dl_text_mask_blend(&text, &atlas, &layout, color,
                                 FGFX_BLEND_SRC_OVER,
                                 &storage) == FGFX_ERR_INVALID);

  fgfx_display_list_deinit(&manual);
  fgfx_display_list_deinit(&text);
}

static void test_surface_conversion_and_converted_cache(void)
{
  uint8_t src_pixels[16] =
    {
      255, 0, 0, 255,
      0, 255, 0, 128,
      0, 0, 255, 64,
      255, 255, 255, 32
    };
  uint8_t rgb565_pixels[8];
  uint8_t a8_pixels[4];
  uint8_t cache_pixels[32];
  fgfx_resource_cache_entry_t entries[3];
  fgfx_resource_cache_t cache;
  fgfx_surface_t source = rgba_surface(2, 2, src_pixels);
  fgfx_surface_t rgb565;
  fgfx_surface_t alpha;
  fgfx_surface_t cached;
  fgfx_cache_decision_t decision;

  fgfx_surface_set_resource(&source, 70, 3);
  memset(&rgb565, 0, sizeof(rgb565));
  rgb565.width = 2;
  rgb565.height = 2;
  rgb565.stride = 4;
  rgb565.format = FGFX_FORMAT_RGB565;
  rgb565.pixels = rgb565_pixels;
  memset(&alpha, 0, sizeof(alpha));
  alpha.width = 2;
  alpha.height = 2;
  alpha.stride = 2;
  alpha.format = FGFX_FORMAT_A8;
  alpha.pixels = a8_pixels;

  assert(fgfx_convert_surface(&source, &rgb565) == FGFX_OK);
  assert(rgb565_pixels[0] == 0x00 && rgb565_pixels[1] == 0xf8);
  assert(rgb565_pixels[2] == 0xe0 && rgb565_pixels[3] == 0x07);
  assert(rgb565_pixels[4] == 0x1f && rgb565_pixels[5] == 0x00);
  assert(rgb565_pixels[6] == 0xff && rgb565_pixels[7] == 0xff);
  assert(fgfx_convert_surface(&source, &alpha) == FGFX_OK);
  assert(a8_pixels[0] == 255);
  assert(a8_pixels[1] == 128);
  assert(a8_pixels[2] == 64);
  assert(a8_pixels[3] == 32);

  fgfx_resource_cache_init(&cache, entries, 3, cache_pixels,
                           sizeof(cache_pixels));
  decision = FGFX_CACHE_DECISION_REJECT;
  assert(fgfx_resource_cache_store_converted(&cache, &source, &rgb565,
                                             FGFX_CACHE_PRIORITY_NORMAL,
                                             &decision) == FGFX_OK);
  assert(decision == FGFX_CACHE_DECISION_STORE);
  assert(fgfx_resource_cache_lookup_converted(&cache, 70, 3,
                                              FGFX_FORMAT_RGB565,
                                              &cached));
  assert(cached.format == FGFX_FORMAT_RGB565);
  assert(cached.width == 2 && cached.height == 2);
  assert(pixels_equal(cached.pixels, rgb565_pixels, 8));
  assert(!fgfx_resource_cache_lookup_converted(&cache, 70, 4,
                                               FGFX_FORMAT_RGB565,
                                               &cached));
  assert(!fgfx_resource_cache_lookup_converted(&cache, 70, 3,
                                               FGFX_FORMAT_A8,
                                               &cached));

  assert(fgfx_resource_cache_store_converted(&cache, &source, &alpha,
                                             FGFX_CACHE_PRIORITY_NORMAL,
                                             &decision) == FGFX_OK);
  assert(fgfx_resource_cache_lookup_converted(&cache, 70, 3,
                                              FGFX_FORMAT_A8,
                                              &cached));
  assert(cached.stride == 2);
  assert(pixels_equal(cached.pixels, a8_pixels, 4));
}

struct decode_state_s
{
  int calls;
  bool fail;
};

static fgfx_status_t test_decode_image(const fgfx_image_decode_desc_t *desc,
                                       fgfx_surface_t *surface,
                                       void *userdata)
{
  struct decode_state_s *state = (struct decode_state_s *)userdata;
  uint32_t x;
  uint32_t y;

  if (state == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  state->calls++;
  if (state->fail)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  if (desc->format != FGFX_FORMAT_RGBA8888)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  for (y = 0; y < surface->height; y++)
    {
      for (x = 0; x < surface->width; x++)
        {
          uint8_t *p = surface->pixels + y * surface->stride + x * 4;
          p[0] = (uint8_t)(10 + state->calls);
          p[1] = (uint8_t)(20 + x);
          p[2] = (uint8_t)(30 + y);
          p[3] = 255;
        }
    }

  return FGFX_OK;
}

static void test_image_decode_cached(void)
{
  uint8_t output_pixels[16];
  uint8_t second_pixels[16];
  uint8_t cache_pixels[16];
  fgfx_resource_cache_entry_t entries[1];
  fgfx_resource_cache_t cache;
  fgfx_surface_t output = rgba_surface(2, 2, output_pixels);
  fgfx_surface_t second = rgba_surface(2, 2, second_pixels);
  fgfx_cache_decision_t decision = FGFX_CACHE_DECISION_REJECT;
  struct decode_state_s state = {0, false};
  fgfx_image_decode_desc_t desc;
  fgfx_cache_policy_t policy;

  memset(output_pixels, 0, sizeof(output_pixels));
  memset(second_pixels, 0, sizeof(second_pixels));
  fgfx_resource_cache_init(&cache, entries, 1, cache_pixels,
                           sizeof(cache_pixels));
  memset(&desc, 0, sizeof(desc));
  desc.resource_id = 99;
  desc.generation = 1;
  desc.width = 2;
  desc.height = 2;
  desc.format = FGFX_FORMAT_RGBA8888;
  desc.priority = FGFX_CACHE_PRIORITY_NORMAL;
  desc.decode = test_decode_image;
  desc.userdata = &state;

  assert(fgfx_image_decode_cached(&cache, &desc, &output,
                                  &decision) == FGFX_OK);
  assert(state.calls == 1);
  assert(decision == FGFX_CACHE_DECISION_STORE);
  assert(output_pixels[0] == 11);

  assert(fgfx_image_decode_cached(&cache, &desc, &second,
                                  &decision) == FGFX_OK);
  assert(state.calls == 1);
  assert(decision == FGFX_CACHE_DECISION_BYPASS);
  assert(second.pixels == cache_pixels);
  assert(second.pixels[0] == 11);

  desc.generation = 2;
  second = rgba_surface(2, 2, second_pixels);
  assert(fgfx_image_decode_cached(&cache, &desc, &second,
                                  &decision) == FGFX_OK);
  assert(state.calls == 2);
  assert(second_pixels[0] == 12);

  fgfx_resource_cache_clear(&cache);
  policy.cache_class = FGFX_CACHE_CLASS_DECODED_IMAGE;
  policy.default_priority = FGFX_CACHE_PRIORITY_NORMAL;
  policy.byte_budget = 1;
  policy.entry_budget = 1;
  policy.allow_evict = true;
  policy.allow_store = true;
  fgfx_resource_cache_set_policy(&cache, &policy);
  desc.generation = 3;
  output = rgba_surface(2, 2, output_pixels);
  assert(fgfx_image_decode_cached(&cache, &desc, &output,
                                  &decision) == FGFX_OK);
  assert(state.calls == 3);
  assert(decision == FGFX_CACHE_DECISION_REJECT);
  assert(output_pixels[0] == 13);

  state.fail = true;
  desc.generation = 4;
  output = rgba_surface(2, 2, output_pixels);
  assert(fgfx_image_decode_cached(&cache, &desc, &output,
                                  &decision) == FGFX_ERR_UNSUPPORTED);
}

static void test_cpu_write_to_display_read(void)
{
  fgfx_surface_t surface = surface_with_state(FGFX_SURFACE_CPU_WRITE |
                                              FGFX_SURFACE_DIRTY_CPU);
  fgfx_barrier_op_t ops[4];
  fgfx_barrier_plan_t plan = plan_with_storage(ops, 4);

  assert(fgfx_surface_prepare(&surface, FGFX_SURFACE_DISPLAY_READ,
                              &plan) == FGFX_OK);

  assert(!plan.overflow);
  assert(plan.count == 3);
  assert(plan.ops[0] == FGFX_BARRIER_FLUSH_CPU);
  assert(plan.ops[1] == FGFX_BARRIER_DISPLAY_SYNC);
  assert(plan.ops[2] == FGFX_BARRIER_OWNERSHIP_TRANSFER);
  assert((surface.state & FGFX_SURFACE_DISPLAY_READ) != 0);
  assert((surface.state & FGFX_SURFACE_DIRTY_CPU) == 0);
}

static void test_overflow_marks_conservative_plan(void)
{
  fgfx_surface_t surface = surface_with_state(FGFX_SURFACE_GPU_WRITE |
                                              FGFX_SURFACE_DIRTY_GPU);
  fgfx_barrier_op_t op;
  fgfx_barrier_plan_t plan = plan_with_storage(&op, 1);

  assert(fgfx_surface_prepare(&surface, FGFX_SURFACE_CPU_READ,
                              &plan) == FGFX_OK);

  assert(plan.overflow);
  assert(plan.count == 1);
  assert(plan.ops[0] == FGFX_BARRIER_WAIT_GPU);
  assert((surface.state & FGFX_SURFACE_CPU_READ) != 0);
}

static void test_geometry_resource_registry_lifecycle(void)
{
  fgfx_resource_entry_t entries[3];
  fgfx_resource_registry_t registry;
  fgfx_vertex_t vertices[3];
  uint16_t indices[3] = {0, 1, 2};
  fgfx_vertex_buffer_t vb;
  fgfx_index_buffer_t ib;
  fgfx_mesh_t mesh;
  uint64_t generation;

  memset(vertices, 0, sizeof(vertices));
  vb = (fgfx_vertex_buffer_t){vertices, 3, 0, 0, NULL};
  ib = (fgfx_index_buffer_t){indices, 3, FGFX_INDEX_U16, 0, 0, NULL};
  mesh = (fgfx_mesh_t){FGFX_PRIMITIVE_TRIANGLES, vb, &ib, 0, 0, NULL};

  fgfx_resource_registry_init(&registry, entries, 3);
  assert(fgfx_resource_registry_register_vertex_buffer(&registry, &vb,
                                                       0) == FGFX_OK);
  assert(fgfx_vertex_buffer_has_resource_identity(&vb));
  assert(vb.resource_id == 1);
  assert(entries[0].kind == FGFX_RESOURCE_VERTEX_BUFFER);

  assert(fgfx_resource_registry_register_index_buffer(&registry, &ib,
                                                      0) == FGFX_OK);
  assert(fgfx_index_buffer_has_resource_identity(&ib));
  assert(ib.resource_id == 2);
  assert(entries[1].kind == FGFX_RESOURCE_INDEX_BUFFER);

  mesh.vertex_buffer = vb;
  mesh.index_buffer = &ib;
  assert(fgfx_resource_registry_register_mesh(&registry, &mesh,
                                              0) == FGFX_OK);
  assert(fgfx_mesh_has_resource_identity(&mesh));
  assert(mesh.resource_id == 3);
  assert(entries[2].kind == FGFX_RESOURCE_MESH);

  fgfx_vertex_buffer_bump_generation(&vb);
  assert(vb.generation == 2);
  assert(entries[0].generation == 2);

  assert(fgfx_resource_registry_bump(&registry, mesh.resource_id,
                                     &generation) == FGFX_OK);
  assert(generation == 2);
  fgfx_mesh_attach_resource(&mesh,
                            fgfx_resource_registry_find(&registry,
                                                        mesh.resource_id));
  assert(mesh.generation == 2);

  assert(fgfx_resource_registry_release(&registry, vb.resource_id) == FGFX_OK);
  assert(fgfx_resource_registry_find(&registry, vb.resource_id) == NULL);
}

static void test_texture_material_resource_registry_lifecycle(void)
{
  uint8_t pixels[2 * 2 * 4];
  fgfx_resource_entry_t entries[2];
  fgfx_resource_registry_t registry;
  fgfx_surface_t surface = rgba_surface(2, 2, pixels);
  fgfx_texture_t texture;
  fgfx_material_t material;
  uint64_t material_id;

  memset(pixels, 255, sizeof(pixels));
  texture = (fgfx_texture_t){&surface, 0, 0, NULL};
  material = (fgfx_material_t){FGFX_MATERIAL_TEXTURED,
                               {128, 255, 128, 255},
                               &texture,
                               {FGFX_FILTER_NEAREST,
                                FGFX_TEXTURE_WRAP_CLAMP,
                                FGFX_TEXTURE_WRAP_CLAMP},
                               0,
                               0,
                               NULL};

  fgfx_resource_registry_init(&registry, entries, 2);
  assert(fgfx_resource_registry_register_texture(&registry, &texture,
                                                 0) == FGFX_OK);
  assert(fgfx_texture_has_resource_identity(&texture));
  assert(texture.resource_id == 1);
  assert(entries[0].kind == FGFX_RESOURCE_TEXTURE);

  assert(fgfx_resource_registry_register_material(&registry, &material,
                                                  0) == FGFX_OK);
  assert(fgfx_material_has_resource_identity(&material));
  assert(material.resource_id == 2);
  assert(entries[1].kind == FGFX_RESOURCE_MATERIAL);

  fgfx_texture_bump_generation(&texture);
  assert(texture.generation == 2);
  assert(entries[0].generation == 2);

  material_id = material.resource_id;
  fgfx_material_set_resource(&material, 77, 9);
  assert(material.resource_id == 77);
  assert(material.generation == 9);
  fgfx_material_attach_resource(&material,
                                fgfx_resource_registry_find(&registry,
                                                            material_id));
  assert(material.resource_id == material_id);
  assert(material.generation == 1);

  assert(fgfx_resource_registry_release(&registry,
                                        texture.resource_id) == FGFX_OK);
  assert(fgfx_resource_registry_find(&registry, texture.resource_id) == NULL);
}

static void test_render_target_texture_feedback_lifecycle(void)
{
  uint8_t pixels[2 * 2 * 4];
  fgfx_resource_entry_t entries[1];
  fgfx_resource_registry_t registry;
  fgfx_surface_t target = rgba_surface(2, 2, pixels);
  fgfx_texture_t texture;

  memset(pixels, 0, sizeof(pixels));
  fgfx_resource_registry_init(&registry, entries, 1);
  assert(fgfx_resource_registry_register_render_target(&registry, &target,
                                                       0) == FGFX_OK);
  assert(fgfx_surface_has_resource_identity(&target));
  assert(entries[0].kind == FGFX_RESOURCE_RENDER_TARGET);
  assert(entries[0].generation == target.generation);

  assert(fgfx_surface_commit(&target, FGFX_SURFACE_CPU_WRITE) == FGFX_OK);
  assert(target.generation == 2);
  assert(entries[0].generation == 2);

  memset(&texture, 0, sizeof(texture));
  assert(fgfx_texture_from_render_target(&texture, &target) == FGFX_OK);
  assert(texture.surface == &target);
  assert(texture.resource_id == target.resource_id);
  assert(texture.generation == target.generation);
  assert(texture.resource_entry == target.resource_entry);

  fgfx_surface_set_resource(&target, 0, 0);
  assert(fgfx_texture_from_render_target(&texture, &target) ==
         FGFX_ERR_INVALID);
}

static void test_resource_upload_desc_from_surface_prepares_gpu_read(void)
{
  uint8_t pixels[4 * 4 * 4];
  fgfx_surface_t surface = rgba_surface(4, 4, pixels);
  fgfx_upload_backend_t backend = {1};
  fgfx_barrier_op_t ops[4];
  fgfx_barrier_plan_t barriers = plan_with_storage(ops, 4);
  fgfx_resource_upload_desc_t desc;

  memset(pixels, 0, sizeof(pixels));
  fgfx_surface_set_resource(&surface, 55, 3);
  assert(fgfx_surface_commit(&surface, FGFX_SURFACE_CPU_WRITE) == FGFX_OK);
  assert(fgfx_resource_upload_desc_from_surface(
           &backend, &surface, FGFX_SURFACE_GPU_READ, &barriers,
           &desc) == FGFX_OK);

  assert(desc.backend.id == 1);
  assert(desc.resource_id == 55);
  assert(desc.generation == 4);
  assert(desc.kind == FGFX_RESOURCE_SURFACE);
  assert(desc.format == FGFX_FORMAT_RGBA8888);
  assert(desc.width == 4 && desc.height == 4 && desc.stride == 16);
  assert(desc.prepared_access == FGFX_SURFACE_GPU_READ);
  assert(!desc.barrier_overflow);
  assert(barriers.count == 2);
  assert(barriers.ops[0] == FGFX_BARRIER_FLUSH_CPU);
  assert(barriers.ops[1] == FGFX_BARRIER_OWNERSHIP_TRANSFER);
  assert((surface.state & FGFX_SURFACE_GPU_READ) != 0);
  assert((surface.state & FGFX_SURFACE_DIRTY_CPU) == 0);
}

static void test_resource_upload_desc_from_entry_uses_registry_metadata(void)
{
  uint8_t pixels[2 * 2 * 4];
  fgfx_surface_t target = rgba_surface(2, 2, pixels);
  fgfx_resource_entry_t entries[1];
  fgfx_resource_registry_t registry;
  fgfx_upload_backend_t backend = {2};
  fgfx_resource_upload_desc_t desc;
  fgfx_resource_entry_t *entry;

  memset(pixels, 0, sizeof(pixels));
  fgfx_resource_registry_init(&registry, entries, 1);
  assert(fgfx_resource_registry_register_render_target(&registry, &target,
                                                       0) == FGFX_OK);
  entry = fgfx_resource_registry_find(&registry, target.resource_id);
  assert(entry != NULL);

  assert(fgfx_resource_upload_desc_from_entry(
           &backend, entry, FGFX_SURFACE_GPU_WRITE, &desc) == FGFX_OK);
  assert(desc.backend.id == 2);
  assert(desc.resource_id == target.resource_id);
  assert(desc.generation == target.generation);
  assert(desc.kind == FGFX_RESOURCE_RENDER_TARGET);
  assert(desc.width == 2 && desc.height == 2);
  assert(desc.prepared_access == FGFX_SURFACE_GPU_WRITE);
  assert(!desc.barrier_overflow);
}

static void test_resource_upload_cache_store_lookup_replace_invalidate(void)
{
  fgfx_resource_upload_entry_t entries[2];
  fgfx_resource_upload_cache_t cache;
  fgfx_resource_upload_entry_t hit;
  fgfx_resource_upload_desc_t desc;
  fgfx_upload_backend_t backend = {1};
  fgfx_upload_backend_t other_backend = {2};

  memset(&desc, 0, sizeof(desc));
  desc.backend = backend;
  desc.resource_id = 70;
  desc.generation = 3;
  desc.kind = FGFX_RESOURCE_TEXTURE;
  desc.format = FGFX_FORMAT_RGBA8888;
  desc.width = 8;
  desc.height = 4;
  desc.stride = 32;
  desc.prepared_access = FGFX_SURFACE_GPU_READ;

  fgfx_resource_upload_cache_init(&cache, entries, 2);
  assert(fgfx_resource_upload_cache_store(&cache, &desc, 900,
                                          &hit) == FGFX_OK);
  assert(cache.count == 1);
  assert(hit.valid && hit.handle == 900);
  assert(fgfx_resource_upload_cache_lookup(&cache, &backend, 70, 3,
                                           FGFX_SURFACE_GPU_READ, &hit));
  assert(hit.handle == 900);
  assert(!fgfx_resource_upload_cache_lookup(&cache, &backend, 70, 4,
                                            FGFX_SURFACE_GPU_READ, &hit));
  assert(!fgfx_resource_upload_cache_lookup(&cache, &other_backend, 70, 3,
                                            FGFX_SURFACE_GPU_READ, &hit));
  assert(!fgfx_resource_upload_cache_lookup(&cache, &backend, 70, 3,
                                            FGFX_SURFACE_GPU_WRITE, &hit));

  desc.generation = 4;
  assert(fgfx_resource_upload_cache_store(&cache, &desc, 901,
                                          NULL) == FGFX_OK);
  assert(cache.count == 1);
  assert(!fgfx_resource_upload_cache_lookup(&cache, &backend, 70, 3,
                                            FGFX_SURFACE_GPU_READ, &hit));
  assert(fgfx_resource_upload_cache_lookup(&cache, &backend, 70, 4,
                                           FGFX_SURFACE_GPU_READ, &hit));
  assert(hit.handle == 901);

  fgfx_resource_upload_cache_invalidate_resource(&cache, 70);
  assert(cache.count == 0);
  assert(!fgfx_resource_upload_cache_lookup(&cache, &backend, 70, 4,
                                            FGFX_SURFACE_GPU_READ, &hit));
}

static void test_resource_upload_rejects_invalid_and_capacity(void)
{
  uint8_t pixels[2 * 2 * 4];
  fgfx_surface_t surface = rgba_surface(2, 2, pixels);
  fgfx_upload_backend_t backend = {1};
  fgfx_upload_backend_t zero_backend = {0};
  fgfx_barrier_op_t ops[2];
  fgfx_barrier_plan_t barriers = plan_with_storage(ops, 2);
  fgfx_resource_upload_entry_t entries[1];
  fgfx_resource_upload_cache_t cache;
  fgfx_resource_upload_desc_t desc;
  fgfx_resource_upload_desc_t other;

  memset(pixels, 0, sizeof(pixels));
  assert(fgfx_resource_upload_desc_from_surface(
           &backend, &surface, FGFX_SURFACE_GPU_READ, &barriers,
           &desc) == FGFX_ERR_INVALID);

  fgfx_surface_set_resource(&surface, 80, 1);
  assert(fgfx_resource_upload_desc_from_surface(
           &zero_backend, &surface, FGFX_SURFACE_GPU_READ, &barriers,
           &desc) == FGFX_ERR_INVALID);
  assert(fgfx_resource_upload_desc_from_surface(
           &backend, &surface, FGFX_SURFACE_CPU_READ, &barriers,
           &desc) == FGFX_ERR_INVALID);

  fgfx_barrier_plan_clear(&barriers);
  assert(fgfx_resource_upload_desc_from_surface(
           &backend, &surface, FGFX_SURFACE_GPU_READ, &barriers,
           &desc) == FGFX_OK);
  fgfx_resource_upload_cache_init(&cache, entries, 1);
  assert(fgfx_resource_upload_cache_store(&cache, &desc, 0,
                                          NULL) == FGFX_ERR_INVALID);
  assert(fgfx_resource_upload_cache_store(&cache, &desc, 33,
                                          NULL) == FGFX_OK);

  other = desc;
  other.resource_id = 81;
  assert(fgfx_resource_upload_cache_store(&cache, &other, 34,
                                          NULL) == FGFX_ERR_NOMEM);
}

int main(void)
{
  test_cpu_write_to_gpu_read();
  test_gpu_write_to_cpu_read();
  test_cpu_write_to_display_read();
  test_overflow_marks_conservative_plan();
  test_surface_resource_identity_helpers();
  test_resource_registry_lifecycle();
  test_resource_cache_store_lookup_invalidate();
  test_resource_cache_policy_and_budget();
  test_resource_cache_pixel_arena_shortage();
  test_glyph_atlas_allocate_upload_and_mask_view();
  test_glyph_run_expands_to_mask_blends();
  test_text_layout_and_text_mask_blend();
  test_surface_conversion_and_converted_cache();
  test_image_decode_cached();
  test_geometry_resource_registry_lifecycle();
  test_texture_material_resource_registry_lifecycle();
  test_render_target_texture_feedback_lifecycle();
  test_resource_upload_desc_from_surface_prepares_gpu_read();
  test_resource_upload_desc_from_entry_uses_registry_metadata();
  test_resource_upload_cache_store_lookup_replace_invalidate();
  test_resource_upload_rejects_invalid_and_capacity();
  puts("fgfx Clang/C resource tests passed");
  return 0;
}
