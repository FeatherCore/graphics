/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#ifndef FGFX_PLANNER_INTERNAL_H
#define FGFX_PLANNER_INTERNAL_H

#include "fgfx_internal.h"

typedef struct
{
  fgfx_2d_state_t state;
  fgfx_transform2d_t inverse;
  bool invertible;
  size_t layer_depth;
} fgfx_planner_state_t;

fgfx_rect_t fgfx_target_bounds(const fgfx_surface_t *target);
bool fgfx_rect_equal(fgfx_rect_t a, fgfx_rect_t b);
uint64_t fgfx_region_area(const fgfx_region_t *region);
uint64_t fgfx_rect_area(fgfx_rect_t rect);
uint32_t fgfx_surface_bytes_per_pixel(const fgfx_surface_t *target);

bool fgfx_cmd_is_state(const fgfx_command_t *cmd);
void fgfx_planner_state_init(fgfx_planner_state_t *state,
                             const fgfx_surface_t *target);
fgfx_status_t fgfx_planner_state_apply(const fgfx_command_t *cmd,
                                       const fgfx_surface_t *target,
                                       fgfx_planner_state_t *state,
                                       fgfx_planner_state_t *stack,
                                       size_t *depth);
bool fgfx_command_is_2d_draw(const fgfx_command_t *cmd);
fgfx_rect_t fgfx_command_dirty_bounds_state(
                                      const fgfx_command_t *cmd,
                                      const fgfx_surface_t *target,
                                      const fgfx_planner_state_t *state);

bool fgfx_command_supported_by_caps_state(
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps,
                                      const fgfx_planner_state_t *state,
                                      const fgfx_surface_t *target);
void fgfx_capability_rule_evaluate_command(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps,
                                      const fgfx_caps_t *soft_caps,
                                      const fgfx_planner_state_t *state,
                                      const fgfx_surface_t *target);
fgfx_status_t fgfx_default_estimate(const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_frame_plan_t *plan,
                                    fgfx_cost_t *cost);
fgfx_status_t fgfx_build_render_passes(fgfx_frame_plan_t *plan,
                                       const fgfx_display_list_t *list,
                                       const fgfx_surface_t *target,
                                       fgfx_plan_backend_t backend_kind);
void fgfx_build_virtual_fallbacks(fgfx_frame_plan_t *plan,
                                  const fgfx_display_list_t *list,
                                  const fgfx_surface_t *target);
void fgfx_frame_plan_count_fallbacks(fgfx_frame_plan_t *plan);
void fgfx_frame_plan_count_fallback_cache(fgfx_frame_plan_t *plan);

#endif
