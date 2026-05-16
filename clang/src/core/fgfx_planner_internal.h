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
fgfx_blend_t fgfx_command_blend(const fgfx_command_t *cmd);
void fgfx_cost_add(fgfx_cost_t *dst, const fgfx_cost_t *src);
uint32_t fgfx_command_island_contract_blocker_bit(
                            fgfx_command_island_contract_blocker_t blocker);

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

#endif
