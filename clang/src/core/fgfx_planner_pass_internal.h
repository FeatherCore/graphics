/*
 * FGFX source note / FGFX 源码说明:
 * Private render-pass planner contracts.
 * render-pass planner 私有契约。
 */

#ifndef FGFX_PLANNER_PASS_INTERNAL_H
#define FGFX_PLANNER_PASS_INTERNAL_H

#include "fgfx_planner_internal.h"

fgfx_cost_t fgfx_estimate_pass_cost(fgfx_plan_outcome_t outcome,
                                    uint32_t op_count,
                                    fgfx_rect_t bounds,
                                    const fgfx_surface_t *target,
                                    uint32_t barrier_count,
                                    fgfx_fallback_kind_t fallback);
fgfx_status_t fgfx_default_estimate(const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_frame_plan_t *plan,
                                    fgfx_cost_t *cost);

fgfx_render_pass_kind_t fgfx_pass_kind_from_outcome(
                                            fgfx_plan_outcome_t outcome);
fgfx_fallback_kind_t fgfx_fallback_kind_from_outcome(
                                            fgfx_plan_outcome_t outcome);
fgfx_fallback_kind_t fgfx_classify_fallback(
                                            const fgfx_command_t *cmd,
                                            const fgfx_caps_t *caps,
                                            fgfx_plan_outcome_t outcome,
                                            fgfx_rect_t bounds,
                                            const fgfx_planner_state_t *state,
                                            const fgfx_surface_t *target);
uint32_t fgfx_pass_access(fgfx_render_pass_kind_t kind);
fgfx_plan_outcome_t fgfx_classify_command(
                                            const fgfx_command_t *cmd,
                                            const fgfx_caps_t *caps,
                                            const fgfx_caps_t *soft_caps,
                                            fgfx_plan_backend_t backend_kind,
                                            const fgfx_planner_state_t *state,
                                            const fgfx_surface_t *target);

fgfx_status_t fgfx_build_render_passes(fgfx_frame_plan_t *plan,
                                       const fgfx_display_list_t *list,
                                       const fgfx_surface_t *target,
                                       fgfx_plan_backend_t backend_kind);
void fgfx_render_pass_plan_conservative(fgfx_render_pass_plan_t *plan,
                                        const fgfx_display_list_t *list,
                                        const fgfx_surface_t *target,
                                        const fgfx_region_t *dirty,
                                        uint32_t barrier_count,
                                        fgfx_plan_outcome_t outcome);
fgfx_status_t fgfx_render_pass_plan_append(fgfx_render_pass_plan_t *plan,
                                           const fgfx_render_pass_t *pass,
                                           const fgfx_surface_t *target);

void fgfx_build_virtual_fallbacks(fgfx_frame_plan_t *plan,
                                  const fgfx_display_list_t *list,
                                  const fgfx_surface_t *target);
void fgfx_frame_plan_count_fallbacks(fgfx_frame_plan_t *plan);
void fgfx_frame_plan_count_fallback_cache(fgfx_frame_plan_t *plan);

#endif
