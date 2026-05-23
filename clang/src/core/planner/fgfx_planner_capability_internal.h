/*
 * FGFX source note / FGFX 源码说明:
 * Internal capability planner predicates shared by support and blocker stages.
 * support 与 blocker 阶段共享的内部 capability planner 谓词。
 */

#ifndef FGFX_PLANNER_CAPABILITY_INTERNAL_H
#define FGFX_PLANNER_CAPABILITY_INTERNAL_H

#include "../fgfx_planner_internal.h"

bool fgfx_planner_pass_transform2d_is_identity(fgfx_transform2d_t transform);
bool fgfx_command_transform_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
bool fgfx_caps_support_format(uint32_t formats, fgfx_format_t format);
bool fgfx_caps_support_blend(const fgfx_caps_t *caps, fgfx_blend_t blend);
void fgfx_capability_rule_evaluate_command(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps,
                                      const fgfx_caps_t *soft_caps,
                                      const fgfx_planner_state_t *state,
                                      const fgfx_surface_t *target);
bool fgfx_mvp_is_identity(const float mvp[16]);
bool fgfx_sampler_is_default(const fgfx_sampler_state_t *sampler);
bool fgfx_viewport_state_is_default(const fgfx_3d_state_t *state);
bool fgfx_material_lighting_supported_by_caps(
                                      const fgfx_material_t *material,
                                      const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps);
bool fgfx_material_supported_by_caps(const fgfx_material_t *material,
                                      const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps);
bool fgfx_stroke_style_has_dash(const fgfx_stroke_style_t *style);
bool fgfx_line_stroke_style_supported_by_caps(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps);
bool fgfx_rect_stroke_style_supported_by_caps(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps);
bool fgfx_rounded_rect_radii_stroke_supported_by_caps(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps);
bool fgfx_ellipse_stroke_style_supported_by_caps(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps);
bool fgfx_command_source_formats_supported_by_caps(
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
bool fgfx_command_opacity_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
bool fgfx_index_buffer_supported_by_caps(
                                      const fgfx_index_buffer_t *indices,
                                      const fgfx_caps_t *caps);
bool fgfx_3d_state_supported_by_caps(const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps);
bool fgfx_command_2d_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
bool fgfx_command_3d_basic_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
bool fgfx_command_3d_material_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
bool fgfx_command_3d_vertex_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
bool fgfx_command_3d_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
void fgfx_capability_rule_add_blocker(fgfx_capability_rule_t *rule,
                                      fgfx_capability_blocker_t blocker);
void fgfx_capability_rule_add_2d_blockers(fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
void fgfx_capability_rule_add_3d_state_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps);
void fgfx_capability_rule_add_material_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_material_t *material,
                                      const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps);
void fgfx_capability_rule_add_vertex_array_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_vertex_array_t *array,
                                      const fgfx_caps_t *caps);
void fgfx_capability_rule_add_3d_basic_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
void fgfx_capability_rule_add_3d_material_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
void fgfx_capability_rule_add_3d_vertex_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);
void fgfx_capability_rule_add_3d_blockers(fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps);

#endif
