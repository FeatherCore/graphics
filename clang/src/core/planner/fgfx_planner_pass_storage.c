/*
 * FGFX source note / FGFX 源码说明:
 * Render-pass and fallback plan storage helpers.
 * render-pass 与 fallback plan 存储 helpers。
 */

#include "../fgfx_planner_pass_internal.h"

void fgfx_render_pass_plan_init(fgfx_render_pass_plan_t *plan,
                                fgfx_render_pass_t *storage,
                                size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  plan->passes = storage;
  plan->count = 0;
  plan->capacity = capacity;
  plan->overflow = false;
}

void fgfx_render_pass_plan_clear(fgfx_render_pass_plan_t *plan)
{
  if (plan != NULL)
    {
      plan->count = 0;
      plan->overflow = false;
    }
}

void fgfx_fallback_surface_plan_init(fgfx_fallback_surface_plan_t *plan,
                                     fgfx_fallback_surface_t *storage,
                                     size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  plan->surfaces = storage;
  plan->count = 0;
  plan->capacity = capacity;
  plan->overflow = false;
}

void fgfx_fallback_surface_plan_clear(fgfx_fallback_surface_plan_t *plan)
{
  if (plan != NULL)
    {
      plan->count = 0;
      plan->overflow = false;
    }
}

void fgfx_composite_plan_init(fgfx_composite_plan_t *plan,
                              fgfx_composite_t *storage,
                              size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  plan->composites = storage;
  plan->count = 0;
  plan->capacity = capacity;
  plan->overflow = false;
}

void fgfx_composite_plan_clear(fgfx_composite_plan_t *plan)
{
  if (plan != NULL)
    {
      plan->count = 0;
      plan->overflow = false;
    }
}

void fgfx_frame_plan_set_pass_plan(fgfx_frame_plan_t *plan,
                                   fgfx_render_pass_plan_t *passes)
{
  if (plan != NULL)
    {
      plan->passes = passes;
    }
}

void fgfx_frame_plan_set_fallback_plans(
                              fgfx_frame_plan_t *plan,
                              fgfx_fallback_surface_plan_t *fallback_surfaces,
                              fgfx_composite_plan_t *composites)
{
  if (plan != NULL)
    {
      plan->fallback_surfaces = fallback_surfaces;
      plan->composites = composites;
    }
}
