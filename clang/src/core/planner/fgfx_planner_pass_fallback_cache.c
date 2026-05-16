/*
 * FGFX source note / FGFX 源码说明:
 * Virtual fallback surface and cache planning.
 * virtual fallback surface 与 cache 规划。
 */

#include "../fgfx_planner_pass_internal.h"

#include <stdint.h>
#include <string.h>

#define FGFX_HASH_OFFSET UINT64_C(14695981039346656037)
#define FGFX_HASH_PRIME  UINT64_C(1099511628211)

static uint64_t fgfx_hash_byte(uint64_t hash, uint8_t value)
{
  return (hash ^ value) * FGFX_HASH_PRIME;
}

static uint64_t fgfx_hash_u32(uint64_t hash, uint32_t value)
{
  hash = fgfx_hash_byte(hash, (uint8_t)(value & 0xffu));
  hash = fgfx_hash_byte(hash, (uint8_t)((value >> 8) & 0xffu));
  hash = fgfx_hash_byte(hash, (uint8_t)((value >> 16) & 0xffu));
  return fgfx_hash_byte(hash, (uint8_t)((value >> 24) & 0xffu));
}

static uint64_t fgfx_hash_u64(uint64_t hash, uint64_t value)
{
  hash = fgfx_hash_u32(hash, (uint32_t)value);
  return fgfx_hash_u32(hash, (uint32_t)(value >> 32));
}

static uint64_t fgfx_hash_i32(uint64_t hash, int32_t value)
{
  return fgfx_hash_u32(hash, (uint32_t)value);
}

static uint64_t fgfx_hash_bool(uint64_t hash, bool value)
{
  return fgfx_hash_byte(hash, value ? 1u : 0u);
}

static uint64_t fgfx_hash_ptr(uint64_t hash, const void *ptr)
{
  uintptr_t value = (uintptr_t)ptr;
  uint64_t wide = (uint64_t)value;

  hash = fgfx_hash_u32(hash, (uint32_t)value);
  if (sizeof(uintptr_t) > sizeof(uint32_t))
    {
      /*
       * Keep the shift typed as 64-bit even on 32-bit NuttX targets.
       * 即使在 32 位 NuttX 目标上，也保持 64 位移位，避免编译器在不可达分支
       * 里仍诊断 `uintptr_t >> 32`。
       */
      hash = fgfx_hash_u32(hash, (uint32_t)(wide >> 32));
    }

  return hash;
}

static uint64_t fgfx_hash_color(uint64_t hash, fgfx_color_t color)
{
  hash = fgfx_hash_byte(hash, color.r);
  hash = fgfx_hash_byte(hash, color.g);
  hash = fgfx_hash_byte(hash, color.b);
  return fgfx_hash_byte(hash, color.a);
}

static uint64_t fgfx_hash_rect(uint64_t hash, fgfx_rect_t rect)
{
  hash = fgfx_hash_i32(hash, rect.x);
  hash = fgfx_hash_i32(hash, rect.y);
  hash = fgfx_hash_i32(hash, rect.w);
  return fgfx_hash_i32(hash, rect.h);
}

static uint64_t fgfx_hash_points(uint64_t hash,
                                 const fgfx_point_t *points,
                                 size_t point_count)
{
  size_t i;

  hash = fgfx_hash_u32(hash, (uint32_t)point_count);
  hash = fgfx_hash_ptr(hash, points);
  if (points == NULL)
    {
      return hash;
    }

  for (i = 0; i < point_count; i++)
    {
      hash = fgfx_hash_i32(hash, points[i].x);
      hash = fgfx_hash_i32(hash, points[i].y);
    }

  return hash;
}

static fgfx_fallback_cache_hint_t
fgfx_command_cache_hint(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return FGFX_FALLBACK_CACHE_NONE;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        return FGFX_FALLBACK_CACHE_STATIC_COMMAND;

      case FGFX_CMD_MASK_BLEND:
      case FGFX_CMD_BLIT_AFFINE:
        return FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT;

      default:
        return FGFX_FALLBACK_CACHE_NONE;
    }
}

static uint64_t fgfx_command_cache_key(const fgfx_command_t *cmd,
                                       fgfx_rect_t bounds)
{
  uint64_t hash = FGFX_HASH_OFFSET;

  if (cmd == NULL)
    {
      return 0;
    }

  hash = fgfx_hash_u32(hash, (uint32_t)cmd->kind);
  hash = fgfx_hash_rect(hash, bounds);
  hash = fgfx_hash_u32(hash, (uint32_t)fgfx_command_blend(cmd));

  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
        hash = fgfx_hash_rect(hash, cmd->u.gradient_rect.rect);
        hash = fgfx_hash_color(hash, cmd->u.gradient_rect.c0);
        hash = fgfx_hash_color(hash, cmd->u.gradient_rect.c1);
        hash = fgfx_hash_bool(hash, cmd->u.gradient_rect.vertical);
        break;

      case FGFX_CMD_MASK_BLEND:
        if (cmd->u.mask_blend.mask != NULL)
          {
            const fgfx_surface_t *mask = cmd->u.mask_blend.mask;

            if (fgfx_surface_has_resource_identity(mask))
              {
                hash = fgfx_hash_u64(hash, mask->resource_id);
                hash = fgfx_hash_u64(hash, mask->generation);
              }
            else
              {
                hash = fgfx_hash_ptr(hash, mask);
              }

            hash = fgfx_hash_u32(hash, mask->width);
            hash = fgfx_hash_u32(hash, mask->height);
            hash = fgfx_hash_u32(hash, mask->stride);
            hash = fgfx_hash_u32(hash, (uint32_t)mask->format);
          }
        hash = fgfx_hash_rect(hash, cmd->u.mask_blend.mask_rect);
        hash = fgfx_hash_rect(hash, cmd->u.mask_blend.dst_rect);
        hash = fgfx_hash_color(hash, cmd->u.mask_blend.color);
        break;

      case FGFX_CMD_BLIT_AFFINE:
        if (cmd->u.blit_affine.src != NULL)
          {
            const fgfx_surface_t *src = cmd->u.blit_affine.src;

            if (fgfx_surface_has_resource_identity(src))
              {
                hash = fgfx_hash_u64(hash, src->resource_id);
                hash = fgfx_hash_u64(hash, src->generation);
              }
            else
              {
                hash = fgfx_hash_ptr(hash, src);
              }

            hash = fgfx_hash_u32(hash, src->width);
            hash = fgfx_hash_u32(hash, src->height);
            hash = fgfx_hash_u32(hash, src->stride);
            hash = fgfx_hash_u32(hash, (uint32_t)src->format);
          }

        hash = fgfx_hash_rect(hash, cmd->u.blit_affine.src_rect);
        hash = fgfx_hash_rect(hash, cmd->u.blit_affine.dst_bounds);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m00);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m01);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m02);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m10);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m11);
        hash = fgfx_hash_i32(hash, cmd->u.blit_affine.dst_to_src.m12);
        hash = fgfx_hash_u32(hash, (uint32_t)cmd->u.blit_affine.filter);
        hash = fgfx_hash_u32(hash, (uint32_t)cmd->u.blit_affine.alpha_mode);
        break;

      case FGFX_CMD_FILL_PATH:
        hash = fgfx_hash_points(hash, cmd->u.fill_path.points,
                                cmd->u.fill_path.point_count);
        hash = fgfx_hash_color(hash, cmd->u.fill_path.color);
        break;

      case FGFX_CMD_STROKE_PATH:
        hash = fgfx_hash_points(hash, cmd->u.stroke_path.points,
                                cmd->u.stroke_path.point_count);
        hash = fgfx_hash_bool(hash, cmd->u.stroke_path.closed);
        hash = fgfx_hash_color(hash, cmd->u.stroke_path.color);
        break;

      default:
        break;
    }

  return hash == 0 ? 1 : hash;
}

static bool fgfx_command_cache_key_stable(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        return true;

      case FGFX_CMD_MASK_BLEND:
        return fgfx_surface_has_resource_identity(cmd->u.mask_blend.mask);

      case FGFX_CMD_BLIT_AFFINE:
        return fgfx_surface_has_resource_identity(cmd->u.blit_affine.src);

      default:
        return false;
    }
}

static uint64_t fgfx_command_dependent_resource_id(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return 0;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_MASK_BLEND:
        if (fgfx_surface_has_resource_identity(cmd->u.mask_blend.mask))
          {
            return cmd->u.mask_blend.mask->resource_id;
          }
        break;

      case FGFX_CMD_BLIT_AFFINE:
        if (fgfx_surface_has_resource_identity(cmd->u.blit_affine.src))
          {
            return cmd->u.blit_affine.src->resource_id;
          }
        break;

      default:
        break;
    }

  return 0;
}

static uint32_t fgfx_pass_next_native(const fgfx_render_pass_plan_t *passes,
                                      uint32_t pass_index)
{
  size_t i;

  if (passes == NULL)
    {
      return pass_index;
    }

  for (i = (size_t)pass_index + 1; i < passes->count; i++)
    {
      if (passes->passes[i].kind == FGFX_RENDER_PASS_NATIVE)
        {
          return (uint32_t)i;
        }
    }

  return pass_index;
}

static void fgfx_downgrade_fallback_pass(fgfx_render_pass_t *pass,
                                         const fgfx_surface_t *target)
{
  if (pass == NULL)
    {
      return;
    }

  pass->fallback = FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
  pass->cost = fgfx_estimate_pass_cost(pass->outcome, pass->op_count,
                                       pass->bounds, target,
                                       pass->barrier_count,
                                       pass->fallback);
}

void fgfx_build_virtual_fallbacks(fgfx_frame_plan_t *plan,
                                         const fgfx_display_list_t *list,
                                         const fgfx_surface_t *target)
{
  const fgfx_command_t *commands;
  size_t i;

  if (plan == NULL || list == NULL || target == NULL ||
      plan->passes == NULL ||
      plan->fallback_surfaces == NULL || plan->composites == NULL)
    {
      return;
    }

  fgfx_fallback_surface_plan_clear(plan->fallback_surfaces);
  fgfx_composite_plan_clear(plan->composites);
  commands = (const fgfx_command_t *)list->commands;

  for (i = 0; i < plan->passes->count; i++)
    {
      fgfx_render_pass_t *pass = &plan->passes->passes[i];
      const fgfx_command_t *cmd = pass->first_op < list->count ?
                                  &commands[pass->first_op] : NULL;
      fgfx_fallback_surface_t surface;
      fgfx_composite_t composite;
      fgfx_rect_t bounds;
      uint32_t stride;
      uint32_t surface_id;

      if (pass->fallback != FGFX_FALLBACK_INDEPENDENT_PRERENDER)
        {
          continue;
        }

      if (plan->fallback_surfaces->surfaces == NULL ||
          plan->composites->composites == NULL ||
          plan->fallback_surfaces->count >=
          plan->fallback_surfaces->capacity ||
          plan->composites->count >= plan->composites->capacity)
        {
          plan->fallback_surfaces->overflow = true;
          plan->composites->overflow = true;
          fgfx_downgrade_fallback_pass(pass, target);
          continue;
        }

      bounds = fgfx_rect_normalize(pass->bounds);
      stride = (uint32_t)bounds.w * fgfx_surface_bytes_per_pixel(target);
      surface_id = (uint32_t)plan->fallback_surfaces->count;

      memset(&surface, 0, sizeof(surface));
      surface.id = surface_id;
      surface.bounds = bounds;
      surface.format = target->format;
      surface.stride = stride;
      surface.estimated_bytes = stride * (uint32_t)bounds.h;
      surface.producer_pass_index = (uint32_t)i;
      surface.composite_pass_index = fgfx_pass_next_native(plan->passes,
                                                           (uint32_t)i);
      surface.cache_hint = fgfx_command_cache_hint(cmd);
      surface.cache_key = fgfx_command_cache_key(cmd, bounds);
      surface.cache_key_stable = fgfx_command_cache_key_stable(cmd);
      surface.dependent_resource_id =
        fgfx_command_dependent_resource_id(cmd);

      memset(&composite, 0, sizeof(composite));
      composite.source_surface_id = surface_id;
      composite.target_bounds = bounds;
      composite.blend = fgfx_command_blend(cmd);
      composite.insert_after_op = pass->first_op + pass->op_count - 1u;
      composite.eligible_backend = FGFX_PLAN_BACKEND_NATIVE;

      plan->fallback_surfaces->surfaces[
        plan->fallback_surfaces->count++] = surface;
      plan->composites->composites[plan->composites->count++] = composite;
    }
}

void fgfx_frame_plan_count_fallbacks(fgfx_frame_plan_t *plan)
{
  size_t i;

  if (plan == NULL || plan->passes == NULL)
    {
      return;
    }

  for (i = 0; i < plan->passes->count; i++)
    {
      switch (plan->passes->passes[i].fallback)
        {
          case FGFX_FALLBACK_INDEPENDENT_PRERENDER:
            plan->stats.fallback_independent++;
            break;

          case FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE:
            plan->stats.fallback_ordered_direct++;
            break;

          case FGFX_FALLBACK_READBACK_REQUIRED:
            plan->stats.fallback_readback++;
            break;

          case FGFX_FALLBACK_NONE:
          default:
            break;
        }
    }
}

void fgfx_frame_plan_count_fallback_cache(fgfx_frame_plan_t *plan)
{
  size_t i;

  if (plan == NULL || plan->fallback_surfaces == NULL)
    {
      return;
    }

  for (i = 0; i < plan->fallback_surfaces->count; i++)
    {
      switch (plan->fallback_surfaces->surfaces[i].cache_hint)
        {
          case FGFX_FALLBACK_CACHE_STATIC_COMMAND:
            if (plan->fallback_surfaces->surfaces[i].cache_key_stable)
              {
                plan->stats.cacheable_fallback_count++;
              }
            break;

          case FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT:
            plan->stats.resource_dependent_fallback_count++;
            if (plan->fallback_surfaces->surfaces[i].cache_key_stable)
              {
                plan->stats.cacheable_fallback_count++;
              }
            break;

          case FGFX_FALLBACK_CACHE_NONE:
          default:
            break;
        }
    }
}
