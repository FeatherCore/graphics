/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_context_internal.h"

#include <string.h>

static const fgfx_fallback_surface_t *
fgfx_find_fallback_surface(const fgfx_frame_plan_t *plan,
                           uint32_t pass_index)
{
  size_t i;

  if (plan->fallback_surfaces == NULL)
    {
      return NULL;
    }

  for (i = 0; i < plan->fallback_surfaces->count; i++)
    {
      const fgfx_fallback_surface_t *surface =
        &plan->fallback_surfaces->surfaces[i];
      if (surface->producer_pass_index == pass_index)
        {
          return surface;
        }
    }

  return NULL;
}

static const fgfx_composite_t *
fgfx_find_composite(const fgfx_frame_plan_t *plan, uint32_t surface_id)
{
  size_t i;

  if (plan->composites == NULL)
    {
      return NULL;
    }

  for (i = 0; i < plan->composites->count; i++)
    {
      const fgfx_composite_t *composite = &plan->composites->composites[i];
      if (composite->source_surface_id == surface_id)
        {
          return composite;
        }
    }

  return NULL;
}

static bool fgfx_pass_can_prerender(const fgfx_display_list_t *list,
                                    const fgfx_render_pass_t *pass)
{
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  const fgfx_command_t *cmd;

  if (pass->op_count != 1 || pass->first_op >= list->count)
    {
      return false;
    }

  cmd = &commands[pass->first_op];
  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_MASK_BLEND:
        return true;

      case FGFX_CMD_FILL_PATH:
        return cmd->u.fill_path.blend == FGFX_BLEND_SRC_OVER ||
               cmd->u.fill_path.blend == FGFX_BLEND_ADD;

      case FGFX_CMD_STROKE_PATH:
        return cmd->u.stroke_path.blend == FGFX_BLEND_SRC_OVER ||
               cmd->u.stroke_path.blend == FGFX_BLEND_ADD;

      case FGFX_CMD_BLIT_AFFINE:
        return cmd->u.blit_affine.blend == FGFX_BLEND_SRC_OVER ||
               cmd->u.blit_affine.blend == FGFX_BLEND_ADD;

      default:
        return false;
    }
}

static bool fgfx_pass_is_unsafe_prerender(const fgfx_display_list_t *list,
                                          const fgfx_render_pass_t *pass)
{
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  const fgfx_command_t *cmd;

  if (pass->op_count != 1 || pass->first_op >= list->count)
    {
      return false;
    }

  cmd = &commands[pass->first_op];
  return (cmd->kind == FGFX_CMD_FILL_PATH &&
          cmd->u.fill_path.blend == FGFX_BLEND_REPLACE) ||
         (cmd->kind == FGFX_CMD_STROKE_PATH &&
          cmd->u.stroke_path.blend == FGFX_BLEND_REPLACE) ||
         (cmd->kind == FGFX_CMD_BLIT_AFFINE &&
          cmd->u.blit_affine.blend == FGFX_BLEND_REPLACE);
}

static size_t fgfx_pass_path_point_count(const fgfx_display_list_t *list,
                                         const fgfx_render_pass_t *pass)
{
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  const fgfx_command_t *cmd;

  if (pass->op_count != 1 || pass->first_op >= list->count)
    {
      return 0;
    }

  cmd = &commands[pass->first_op];
  if (cmd->kind == FGFX_CMD_FILL_PATH)
    {
      return cmd->u.fill_path.point_count;
    }

  if (cmd->kind == FGFX_CMD_STROKE_PATH)
    {
      return cmd->u.stroke_path.point_count;
    }

  return 0;
}

static bool fgfx_pass_is_path_fallback(const fgfx_display_list_t *list,
                                       const fgfx_render_pass_t *pass)
{
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  const fgfx_command_t *cmd;

  if (pass->op_count != 1 || pass->first_op >= list->count)
    {
      return false;
    }

  cmd = &commands[pass->first_op];
  return cmd->kind == FGFX_CMD_FILL_PATH ||
         cmd->kind == FGFX_CMD_STROKE_PATH;
}

static size_t fgfx_align_up(size_t value, size_t align)
{
  size_t rem;

  if (align <= 1)
    {
      return value;
    }

  rem = value % align;
  return rem == 0 ? value : value + align - rem;
}

static fgfx_status_t fgfx_translate_fallback_command(
                                      const fgfx_display_list_t *list,
                                      const fgfx_render_pass_t *pass,
                                      fgfx_rect_t bounds,
                                      fgfx_point_t *point_storage,
                                      size_t point_capacity,
                                      fgfx_command_t *translated)
{
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  size_t i;

  if (!fgfx_pass_can_prerender(list, pass) || translated == NULL)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  *translated = commands[pass->first_op];

  switch (translated->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
        translated->u.gradient_rect.rect.x -= bounds.x;
        translated->u.gradient_rect.rect.y -= bounds.y;
        translated->u.gradient_rect.blend = FGFX_BLEND_REPLACE;
        break;

      case FGFX_CMD_MASK_BLEND:
        translated->u.mask_blend.dst_rect.x -= bounds.x;
        translated->u.mask_blend.dst_rect.y -= bounds.y;
        translated->u.mask_blend.blend = FGFX_BLEND_REPLACE;
        break;

      case FGFX_CMD_BLIT_AFFINE:
        translated->u.blit_affine.dst_bounds.x -= bounds.x;
        translated->u.blit_affine.dst_bounds.y -= bounds.y;
        translated->u.blit_affine.dst_to_src.m02 =
          (int32_t)((int64_t)translated->u.blit_affine.dst_to_src.m02 +
                    (int64_t)translated->u.blit_affine.dst_to_src.m00 *
                    bounds.x +
                    (int64_t)translated->u.blit_affine.dst_to_src.m01 *
                    bounds.y);
        translated->u.blit_affine.dst_to_src.m12 =
          (int32_t)((int64_t)translated->u.blit_affine.dst_to_src.m12 +
                    (int64_t)translated->u.blit_affine.dst_to_src.m10 *
                    bounds.x +
                    (int64_t)translated->u.blit_affine.dst_to_src.m11 *
                    bounds.y);
        translated->u.blit_affine.blend = FGFX_BLEND_REPLACE;
        break;

      case FGFX_CMD_FILL_PATH:
        if (translated->u.fill_path.point_count > point_capacity ||
            (translated->u.fill_path.point_count > 0 &&
             point_storage == NULL))
          {
            return FGFX_ERR_NOMEM;
          }

        for (i = 0; i < translated->u.fill_path.point_count; i++)
          {
            point_storage[i].x = translated->u.fill_path.points[i].x -
                                 bounds.x;
            point_storage[i].y = translated->u.fill_path.points[i].y -
                                 bounds.y;
          }

        translated->u.fill_path.points = point_storage;
        break;

      case FGFX_CMD_STROKE_PATH:
        if (translated->u.stroke_path.point_count > point_capacity ||
            (translated->u.stroke_path.point_count > 0 &&
             point_storage == NULL))
          {
            return FGFX_ERR_NOMEM;
          }

        for (i = 0; i < translated->u.stroke_path.point_count; i++)
          {
            point_storage[i].x = translated->u.stroke_path.points[i].x -
                                 bounds.x;
            point_storage[i].y = translated->u.stroke_path.points[i].y -
                                 bounds.y;
          }

        translated->u.stroke_path.points = point_storage;
        break;

      default:
        return FGFX_ERR_UNSUPPORTED;
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_composite_temp_surface(fgfx_surface_t *target,
                                                 const fgfx_surface_t *temp,
                                                 fgfx_rect_t target_bounds,
                                                 fgfx_blend_t blend,
                                                 fgfx_diagnostics_t *diag)
{
  fgfx_command_t blit;
  fgfx_display_list_t blit_list;

  memset(&blit, 0, sizeof(blit));
  blit.kind = FGFX_CMD_BLIT;
  blit.u.blit.src = temp;
  blit.u.blit.src_rect = (fgfx_rect_t){0, 0, (int32_t)temp->width,
                                       (int32_t)temp->height};
  blit.u.blit.dst_rect = target_bounds;
  blit.u.blit.filter = FGFX_FILTER_NEAREST;
  blit.u.blit.blend = blend;
  blit.u.blit.alpha_mode = FGFX_ALPHA_STRAIGHT;

  memset(&blit_list, 0, sizeof(blit_list));
  blit_list.commands = &blit;
  blit_list.count = 1;
  blit_list.capacity = 1;
  return fgfx_soft_render_range(&blit_list, 0, 1, target, diag);
}

static uint8_t fgfx_unpremul_channel(uint8_t value, uint8_t alpha)
{
  uint32_t out;

  if (alpha == 0)
    {
      return 0;
    }

  out = ((uint32_t)value * 255u + alpha / 2u) / alpha;
  return out > 255u ? 255u : (uint8_t)out;
}

static void fgfx_unpremultiply_temp_surface(fgfx_surface_t *surface)
{
  uint32_t x;
  uint32_t y;

  if (surface == NULL ||
      (surface->format != FGFX_FORMAT_RGBA8888 &&
       surface->format != FGFX_FORMAT_ARGB8888))
    {
      return;
    }

  for (y = 0; y < surface->height; y++)
    {
      for (x = 0; x < surface->width; x++)
        {
          uint8_t *px = surface->pixels + y * surface->stride + x * 4u;
          uint8_t alpha = surface->format == FGFX_FORMAT_RGBA8888 ?
                          px[3] : px[0];
          uint8_t *r = surface->format == FGFX_FORMAT_RGBA8888 ?
                       &px[0] : &px[1];
          uint8_t *g = surface->format == FGFX_FORMAT_RGBA8888 ?
                       &px[1] : &px[2];
          uint8_t *b = surface->format == FGFX_FORMAT_RGBA8888 ?
                       &px[2] : &px[3];

          *r = fgfx_unpremul_channel(*r, alpha);
          *g = fgfx_unpremul_channel(*g, alpha);
          *b = fgfx_unpremul_channel(*b, alpha);
        }
    }
}

static fgfx_status_t fgfx_execute_independent_fallback(
                                      const fgfx_display_list_t *list,
                                      fgfx_surface_t *target,
                                      const fgfx_frame_plan_t *plan,
                                      uint32_t pass_index,
                                      const fgfx_render_pass_t *pass,
                                      fgfx_executor_workspace_t *workspace,
                                      fgfx_diagnostics_t *diag)
{
  const fgfx_fallback_surface_t *surface;
  const fgfx_composite_t *composite;
  fgfx_fallback_cache_t *cache;
  fgfx_fallback_cache_entry_t *cache_entry;
  fgfx_command_t translated;
  fgfx_display_list_t temp_list;
  fgfx_surface_t temp;
  fgfx_rect_t bounds;
  fgfx_point_t *point_storage = NULL;
  size_t aligned_surface_bytes;
  size_t point_count;
  size_t point_bytes;
  size_t scratch_needed;
  int bpp;
  fgfx_status_t ret;

  surface = fgfx_find_fallback_surface(plan, pass_index);
  if (surface == NULL || workspace == NULL)
    {
      if (workspace != NULL)
        {
          workspace->fallback_downgrades++;
          workspace->ordered_direct_passes++;
        }
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  cache = workspace->fallback_cache;
  if (!fgfx_pass_can_prerender(list, pass))
    {
      workspace->fallback_downgrades++;
      if (fgfx_pass_is_unsafe_prerender(list, pass))
        {
          workspace->downgraded_unsafe_fallbacks++;
        }
      workspace->ordered_direct_passes++;
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  composite = fgfx_find_composite(plan, surface->id);
  if (composite == NULL)
    {
      workspace->fallback_downgrades++;
      workspace->ordered_direct_passes++;
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  if (fgfx_cacheable_surface(surface) && cache != NULL)
    {
      cache_entry = fgfx_fallback_cache_lookup(cache, surface);
      if (cache_entry != NULL)
        {
          bounds = fgfx_rect_normalize(surface->bounds);
          memset(&temp, 0, sizeof(temp));
          temp.width = (uint32_t)bounds.w;
          temp.height = (uint32_t)bounds.h;
          temp.stride = surface->stride;
          temp.format = surface->format;
          temp.pixels = cache->pixels + cache_entry->pixel_offset;

          workspace->cache_hits++;
          workspace->cache_bytes_used = cache->pixels_used;
          workspace->independent_fallback_passes++;
          return fgfx_composite_temp_surface(target, &temp,
                                             composite->target_bounds,
                                             composite->blend, diag);
        }

      workspace->cache_misses++;
    }

  if (workspace->scratch == NULL)
    {
      workspace->fallback_downgrades++;
      workspace->scratch_downgrades++;
      workspace->ordered_direct_passes++;
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  aligned_surface_bytes = fgfx_align_up(surface->estimated_bytes,
                                        sizeof(fgfx_point_t));
  point_count = fgfx_pass_path_point_count(list, pass);
  point_bytes = point_count * sizeof(fgfx_point_t);
  scratch_needed = aligned_surface_bytes + point_bytes;
  if (scratch_needed > workspace->scratch_size)
    {
      workspace->fallback_downgrades++;
      workspace->scratch_downgrades++;
      workspace->ordered_direct_passes++;
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  if (point_count > 0)
    {
      point_storage = (fgfx_point_t *)(workspace->scratch +
                                      aligned_surface_bytes);
    }

  bounds = fgfx_rect_normalize(surface->bounds);
  bpp = fgfx_context_bytes_per_pixel(surface->format);
  if (bpp <= 0 || bounds.w <= 0 || bounds.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (fgfx_translate_fallback_command(list, pass, bounds,
                                      point_storage, point_count,
                                      &translated) != FGFX_OK)
    {
      workspace->fallback_downgrades++;
      workspace->scratch_downgrades++;
      workspace->ordered_direct_passes++;
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  memset(workspace->scratch, 0, surface->estimated_bytes);
  workspace->scratch_used = scratch_needed;
  if (workspace->high_watermark < workspace->scratch_used)
    {
      workspace->high_watermark = workspace->scratch_used;
    }

  memset(&temp, 0, sizeof(temp));
  temp.width = (uint32_t)bounds.w;
  temp.height = (uint32_t)bounds.h;
  temp.stride = surface->stride;
  temp.format = surface->format;
  temp.pixels = workspace->scratch;

  memset(&temp_list, 0, sizeof(temp_list));
  temp_list.commands = &translated;
  temp_list.count = 1;
  temp_list.capacity = 1;

  ret = fgfx_soft_render_range(&temp_list, 0, 1, &temp, diag);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  if (fgfx_pass_is_path_fallback(list, pass) &&
      composite->blend == FGFX_BLEND_SRC_OVER)
    {
      fgfx_unpremultiply_temp_surface(&temp);
    }

  if (fgfx_cacheable_surface(surface) && cache != NULL)
    {
      switch (fgfx_fallback_cache_store(cache, surface, &temp))
        {
          case FGFX_CACHE_STORE_STORED:
            workspace->cache_stores++;
            break;

          case FGFX_CACHE_STORE_EVICTED:
            workspace->cache_stores++;
            workspace->cache_evictions++;
            break;

          case FGFX_CACHE_STORE_POLICY_BYPASS:
            workspace->cache_policy_bypasses++;
            break;

          case FGFX_CACHE_STORE_POLICY_REJECT:
            workspace->cache_policy_rejects++;
            workspace->cache_store_failures++;
            break;

          case FGFX_CACHE_STORE_POLICY_PINNED_SKIP:
            workspace->cache_policy_pinned_skips++;
            workspace->cache_store_failures++;
            break;

          case FGFX_CACHE_STORE_POLICY_BUDGET_FAILURE:
            workspace->cache_policy_budget_failures++;
            workspace->cache_store_failures++;
            break;

          case FGFX_CACHE_STORE_FAILED:
          default:
            workspace->cache_store_failures++;
            break;
        }

      workspace->cache_bytes_used = cache->pixels_used;
    }

  workspace->temporary_bytes_used += surface->estimated_bytes;
  workspace->independent_fallback_passes++;
  if (fgfx_pass_is_path_fallback(list, pass))
    {
      workspace->executed_path_fallbacks++;
    }
  return fgfx_composite_temp_surface(target, &temp,
                                     composite->target_bounds,
                                     composite->blend, diag);
}

fgfx_status_t fgfx_context_render_planned(fgfx_context_t *ctx,
                                          const fgfx_display_list_t *list,
                                          fgfx_surface_t *target,
                                          const fgfx_frame_plan_t *plan,
                                          fgfx_executor_workspace_t *workspace)
{
  fgfx_barrier_op_t barrier_ops[4];
  fgfx_barrier_plan_t barrier_plan;
  const fgfx_render_pass_plan_t *passes;
  fgfx_status_t ret = FGFX_OK;
  bool has_layer;
  size_t i;

  if (ctx == NULL || list == NULL || target == NULL || plan == NULL ||
      plan->passes == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  has_layer = fgfx_display_list_has_layer(list);
  if (has_layer && (workspace == NULL || workspace->layer_workspace == NULL))
    {
      return FGFX_ERR_NOMEM;
    }

  if (workspace != NULL)
    {
      uint8_t *scratch = workspace->scratch;
      size_t scratch_size = workspace->scratch_size;
      fgfx_fallback_cache_t *cache = workspace->fallback_cache;
      fgfx_layer_workspace_t *layer_workspace = workspace->layer_workspace;
      memset(workspace, 0, sizeof(*workspace));
      workspace->scratch = scratch;
      workspace->scratch_size = scratch_size;
      workspace->fallback_cache = cache;
      workspace->layer_workspace = layer_workspace;
      if (cache != NULL)
        {
          cache->frame_counter++;
          workspace->cache_bytes_used = cache->pixels_used;
        }
    }

  memset(&ctx->diag, 0, sizeof(ctx->diag));
  fgfx_barrier_plan_init(&barrier_plan, barrier_ops,
                         sizeof(barrier_ops) / sizeof(barrier_ops[0]));
  if (fgfx_surface_prepare(target, FGFX_SURFACE_CPU_WRITE,
                           &barrier_plan) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  if (has_layer)
    {
      memset(&ctx->diag, 0, sizeof(ctx->diag));
      workspace->layer_passes = plan->stats.layer_pass_count;
      workspace->layer_fallback_passes = plan->stats.layer_fallback_count;
      workspace->ordered_direct_passes += plan->stats.layer_fallback_count;

      ret = fgfx_soft_render_range_with_workspace(list, 0, list->count,
                                                  target, &ctx->diag,
                                                  workspace->layer_workspace);
      fgfx_surface_commit(target, FGFX_SURFACE_CPU_WRITE);

      return ret;
    }

  passes = plan->passes;
  for (i = 0; i < passes->count; i++)
    {
      const fgfx_render_pass_t *pass = &passes->passes[i];

      switch (pass->kind)
        {
          case FGFX_RENDER_PASS_NATIVE:
            if (workspace != NULL)
              {
                workspace->native_soft_emulated_passes++;
              }
            ret = fgfx_soft_render_range(list, pass->first_op,
                                         pass->op_count, target,
                                         &ctx->diag);
            break;

          case FGFX_RENDER_PASS_SOFTWARE:
            if (pass->fallback == FGFX_FALLBACK_INDEPENDENT_PRERENDER)
              {
                ret = fgfx_execute_independent_fallback(list, target, plan,
                                                        (uint32_t)i, pass,
                                                        workspace,
                                                        &ctx->diag);
              }
            else
              {
                if (workspace != NULL)
                  {
                    workspace->ordered_direct_passes++;
                  }
                ret = fgfx_soft_render_range(list, pass->first_op,
                                             pass->op_count, target,
                                             &ctx->diag);
              }
            break;

          case FGFX_RENDER_PASS_UNSUPPORTED:
          default:
            if (workspace != NULL)
              {
                workspace->unsupported_passes++;
              }
            ret = FGFX_ERR_UNSUPPORTED;
            break;
        }

      if (ret != FGFX_OK)
        {
          break;
        }
    }

  fgfx_surface_commit(target, FGFX_SURFACE_CPU_WRITE);
  return ret;
}
