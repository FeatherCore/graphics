/*
 * FGFX source note / FGFX 源码说明:
 * Software oracle renderer; this path owns pixel-correct fallback behavior.
 * 软件 oracle 渲染器；这里负责像素正确的兜底行为。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#ifndef FGFX_SOFT_INTERNAL_H
#define FGFX_SOFT_INTERNAL_H

#include "../../../core/fgfx_internal.h"

#include <math.h>
#include <string.h>

#define FGFX_NEAR_CLIP_EPSILON 0.000001f
#define FGFX_CLIP_DISTANCE_EPSILON 0.000001f
#define FGFX_CLIP_POLY_MAX 16

typedef enum
{
  FGFX_CLIP_PLANE_W_MIN = 0,
  FGFX_CLIP_PLANE_LEFT,
  FGFX_CLIP_PLANE_RIGHT,
  FGFX_CLIP_PLANE_BOTTOM,
  FGFX_CLIP_PLANE_TOP,
  FGFX_CLIP_PLANE_NEAR_Z,
  FGFX_CLIP_PLANE_FAR_Z,
  FGFX_CLIP_PLANE_COUNT
} clip_plane_t;

typedef struct
{
  float x;
  float y;
  float z;
  float w;
  float u;
  float v;
  fgfx_color_t color;
  fgfx_color_t light;
} clip_vertex_t;

typedef struct
{
  float x;
  float y;
  float z;
  float z01;
  float inv_w;
  float u;
  float v;
  fgfx_color_t color;
  fgfx_color_t light;
} soft_vertex_t;

typedef struct
{
  fgfx_2d_state_t state;
  fgfx_transform2d_t inverse;
  bool invertible;
} soft_state_t;

typedef struct
{
  fgfx_surface_t surface;
  fgfx_surface_t *parent;
  soft_state_t parent_state;
  size_t parent_state_depth;
  fgfx_rect_t bounds;
  uint8_t opacity;
  fgfx_blend_t blend;
  size_t arena_mark;
  size_t arena_bytes;
  bool active;
} soft_layer_t;


uint8_t clamp_u8(int value);
int bytes_per_pixel(fgfx_format_t format);
bool valid_surface(const fgfx_surface_t *surface);
fgfx_color_t read_pixel(const fgfx_surface_t *surface, int32_t x,
                               int32_t y);
void write_pixel_raw(fgfx_surface_t *surface, int32_t x, int32_t y,
                            fgfx_color_t color);
fgfx_color_t blend_pixel(fgfx_color_t src, fgfx_color_t dst,
                                fgfx_blend_t blend,
                                fgfx_alpha_mode_t alpha_mode);
fgfx_color_t apply_opacity(fgfx_color_t color, uint8_t opacity,
                                  fgfx_blend_t blend,
                                  fgfx_alpha_mode_t alpha_mode);
void write_pixel(fgfx_surface_t *surface, int32_t x, int32_t y,
                        fgfx_color_t color, fgfx_blend_t blend,
                        fgfx_alpha_mode_t alpha_mode);
bool point_in_rect_i32(int32_t x, int32_t y, fgfx_rect_t rect);
void write_pixel_state(fgfx_surface_t *surface, const soft_state_t *st,
                              int32_t x, int32_t y, fgfx_color_t color,
                              fgfx_blend_t blend,
                              fgfx_alpha_mode_t alpha_mode);
void write_pixel_masked(fgfx_surface_t *surface, int32_t x, int32_t y,
                               fgfx_color_t color, fgfx_blend_t blend,
                               uint8_t mask);
fgfx_rect_t clip_rect(fgfx_rect_t rect, const fgfx_surface_t *target);
fgfx_rect_t clip_rect_state(fgfx_rect_t rect,
                                   const fgfx_surface_t *target,
                                   const soft_state_t *st);
void soft_state_init(soft_state_t *st, const fgfx_surface_t *target);
void soft_state_update_inverse(soft_state_t *st);
fgfx_status_t soft_apply_state_command(const fgfx_command_t *cmd,
                                              const fgfx_surface_t *target,
                                              soft_state_t *st,
                                              soft_state_t *stack,
                                              size_t *depth);
bool soft_is_state_command(const fgfx_command_t *cmd);
fgfx_transform2d_t soft_translation_transform(int32_t x, int32_t y);
void soft_state_shift_to_layer(soft_state_t *state,
                                      fgfx_rect_t bounds);
fgfx_status_t soft_layer_alloc(fgfx_layer_workspace_t *workspace,
                                      size_t bytes,
                                      uint8_t **pixels,
                                      size_t *mark);
fgfx_status_t soft_begin_layer(const fgfx_command_t *cmd,
                                      fgfx_surface_t **current_target,
                                      soft_state_t *state,
                                      soft_layer_t *layers,
                                      size_t *layer_depth,
                                      size_t state_depth,
                                      fgfx_layer_workspace_t *workspace);
void soft_composite_layer(fgfx_surface_t *parent,
                                 const soft_layer_t *layer,
                                 fgfx_diagnostics_t *diag);
fgfx_status_t soft_end_layer(fgfx_surface_t **current_target,
                                    soft_state_t *state,
                                    soft_layer_t *layers,
                                    size_t *layer_depth,
                                    size_t *state_depth,
                                    fgfx_layer_workspace_t *workspace,
                                    fgfx_diagnostics_t *diag);
int64_t fixed_center_x(const fgfx_transform2d_t *transform,
                              int32_t x, int32_t y);
int64_t fixed_center_y(const fgfx_transform2d_t *transform,
                              int32_t x, int32_t y);
int32_t fixed_center_to_pixel(int64_t value);
void op_clear(fgfx_surface_t *target, fgfx_color_t color,
                     fgfx_diagnostics_t *diag);
void op_fill_rect(fgfx_surface_t *target, const soft_state_t *st,
                         fgfx_rect_t rect, fgfx_color_t color,
                         fgfx_blend_t blend, fgfx_diagnostics_t *diag);
void op_line(fgfx_surface_t *target, const soft_state_t *st,
                    int32_t x0, int32_t y0,
                    int32_t x1, int32_t y1, fgfx_color_t color,
                    fgfx_blend_t blend, fgfx_diagnostics_t *diag);
void op_line_3d(fgfx_surface_t *target, const soft_state_t *st,
                       int32_t x0, int32_t y0,
                       int32_t x1, int32_t y1, fgfx_color_t color,
                       fgfx_blend_t blend, uint8_t mask,
                       fgfx_diagnostics_t *diag);
fgfx_color_t lerp_color(fgfx_color_t a, fgfx_color_t b, int32_t num,
                               int32_t den);
fgfx_color_t sample_nearest(const fgfx_surface_t *surface, float u,
                                   float v);
fgfx_color_t sample_bilinear(const fgfx_surface_t *surface, float u,
                                    float v);
fgfx_color_t sample_surface(const fgfx_surface_t *surface, float u,
                                   float v, fgfx_filter_t filter);
int32_t wrap_coord_i32(int32_t coord, int32_t size,
                              fgfx_texture_wrap_t wrap);
fgfx_color_t sample_nearest_sampler(const fgfx_surface_t *surface,
                                           float u, float v,
                                           fgfx_texture_wrap_t wrap_u,
                                           fgfx_texture_wrap_t wrap_v);
fgfx_color_t sample_bilinear_sampler(const fgfx_surface_t *surface,
                                            float u, float v,
                                            fgfx_texture_wrap_t wrap_u,
                                            fgfx_texture_wrap_t wrap_v);
fgfx_color_t sample_surface_sampler(
                          const fgfx_surface_t *surface, float u, float v,
                          const fgfx_sampler_state_t *sampler);
bool center_inside_rect(int64_t sx_center, int64_t sy_center,
                               fgfx_rect_t rect);
int32_t clamp_shape_radius(fgfx_rect_t rect, int32_t radius);
fgfx_corner_radii_t clamp_corner_radii(fgfx_rect_t rect,
                                              fgfx_corner_radii_t radii);
bool center_inside_rounded_rect(int64_t sx_center, int64_t sy_center,
                                       fgfx_rect_t rect, int32_t radius);
bool center_inside_rounded_rect_radii(int64_t sx_center,
                                             int64_t sy_center,
                                             fgfx_rect_t rect,
                                             fgfx_corner_radii_t radii);
bool center_inside_ellipse(int64_t sx_center, int64_t sy_center,
                                  fgfx_rect_t rect);
fgfx_rect_t inset_rect(fgfx_rect_t rect, int32_t inset);
void op_rounded_rect(fgfx_surface_t *target, const soft_state_t *st,
                            fgfx_rect_t rect, int32_t radius,
                            int32_t thickness, bool stroke,
                            fgfx_color_t color, fgfx_blend_t blend,
                            fgfx_diagnostics_t *diag);
fgfx_corner_radii_t inset_radii(fgfx_corner_radii_t radii,
                                       int32_t inset);
void op_rounded_rect_radii(fgfx_surface_t *target,
                                  const soft_state_t *st,
                                  fgfx_rect_t rect,
                                  fgfx_corner_radii_t radii,
                                  int32_t thickness, bool stroke,
                                  fgfx_color_t color, fgfx_blend_t blend,
                                  fgfx_diagnostics_t *diag);
void op_ellipse(fgfx_surface_t *target, const soft_state_t *st,
                       fgfx_rect_t rect, int32_t thickness, bool stroke,
                       fgfx_color_t color, fgfx_blend_t blend,
                       fgfx_diagnostics_t *diag);
void op_blit(fgfx_surface_t *target, const soft_state_t *st,
                    const fgfx_command_t *cmd, fgfx_diagnostics_t *diag);
void op_blit_affine(fgfx_surface_t *target, const soft_state_t *st,
                           const fgfx_command_t *cmd,
                           fgfx_diagnostics_t *diag);
void op_mask_blend(fgfx_surface_t *target, const soft_state_t *st,
                          const fgfx_command_t *cmd, fgfx_diagnostics_t *diag);
bool point_in_path(const fgfx_point_t *points, size_t count,
                          int32_t x, int32_t y);
fgfx_point_t transform_point(const soft_state_t *st, fgfx_point_t p);
float stroke_style_pattern_length(const fgfx_stroke_style_t *style);
bool stroke_style_dash_on(const fgfx_stroke_style_t *style,
                                 float distance);
bool stroke_segment_covers(float px, float py, fgfx_point_t p0,
                                  fgfx_point_t p1,
                                  const fgfx_stroke_style_t *style,
                                  float cumulative);
float stroke_segment_length(fgfx_point_t a, fgfx_point_t b);
void op_stroke_polyline(fgfx_surface_t *target,
                               const soft_state_t *st,
                               const fgfx_point_t *points, size_t count,
                               bool closed,
                               const fgfx_stroke_style_t *style,
                               fgfx_color_t color, fgfx_blend_t blend,
                               fgfx_diagnostics_t *diag);
void transform_points_if_needed(const soft_state_t *st,
                                       const fgfx_point_t *src,
                                       fgfx_point_t *dst,
                                       size_t count);
void op_line_styled(fgfx_surface_t *target, const soft_state_t *st,
                           int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                           const fgfx_stroke_style_t *style,
                           fgfx_color_t color, fgfx_blend_t blend,
                           fgfx_diagnostics_t *diag);
void op_stroke_path_styled(fgfx_surface_t *target,
                                  const soft_state_t *st,
                                  const fgfx_point_t *src, size_t count,
                                  bool closed,
                                  const fgfx_stroke_style_t *style,
                                  fgfx_color_t color, fgfx_blend_t blend,
                                  fgfx_diagnostics_t *diag);
void op_stroke_rect_styled(fgfx_surface_t *target,
                                  const soft_state_t *st,
                                  fgfx_rect_t rect,
                                  const fgfx_stroke_style_t *style,
                                  fgfx_color_t color, fgfx_blend_t blend,
                                  fgfx_diagnostics_t *diag);
size_t append_point_unique(fgfx_point_t *points, size_t count,
                                  size_t capacity, fgfx_point_t point);
size_t append_arc(fgfx_point_t *points, size_t count, size_t capacity,
                         float cx, float cy, float radius,
                         float start, float end, int steps);
size_t rounded_rect_radii_points(fgfx_rect_t rect,
                                        fgfx_corner_radii_t radii,
                                        fgfx_point_t *points,
                                        size_t capacity);
void op_stroke_rounded_rect_radii_styled(
                                  fgfx_surface_t *target,
                                  const soft_state_t *st,
                                  fgfx_rect_t rect,
                                  fgfx_corner_radii_t radii,
                                  const fgfx_stroke_style_t *style,
                                  fgfx_color_t color, fgfx_blend_t blend,
                                  fgfx_diagnostics_t *diag);
void op_stroke_ellipse_styled(fgfx_surface_t *target,
                                     const soft_state_t *st,
                                     fgfx_rect_t rect,
                                     const fgfx_stroke_style_t *style,
                                     fgfx_color_t color,
                                     fgfx_blend_t blend,
                                     fgfx_diagnostics_t *diag);
void op_fill_path_points(fgfx_surface_t *target, const soft_state_t *st,
                                const fgfx_point_t *points, size_t count,
                                fgfx_color_t color, fgfx_blend_t blend,
                                fgfx_diagnostics_t *diag);
void op_fill_path(fgfx_surface_t *target, const soft_state_t *st,
                         const fgfx_command_t *cmd, fgfx_diagnostics_t *diag);
void op_stroke_path(fgfx_surface_t *target, const soft_state_t *st,
                           const fgfx_command_t *cmd, fgfx_diagnostics_t *diag);
fgfx_rect_t effective_viewport(const fgfx_surface_t *target,
                                      const fgfx_3d_state_t *state);
fgfx_rect_t effective_3d_clip(const fgfx_surface_t *target,
                                     const soft_state_t *st,
                                     const fgfx_3d_state_t *state);
const fgfx_3d_state_t *draw_cmd_state(const fgfx_command_t *cmd);
const float *draw_cmd_mvp(const fgfx_command_t *cmd);
const fgfx_transform3d_t *draw_cmd_transform(const fgfx_command_t *cmd);
fgfx_primitive_t draw_cmd_primitive(const fgfx_command_t *cmd);
const fgfx_vertex_t *draw_cmd_vertices(const fgfx_command_t *cmd);
size_t draw_cmd_vertex_count(const fgfx_command_t *cmd);
const fgfx_vertex_array_t *draw_cmd_vertex_array(
                                      const fgfx_command_t *cmd);
float read_float_unaligned(const uint8_t *src);
uint8_t float_unorm_to_u8(float value);
bool decode_vertex_array_vertex(const fgfx_vertex_array_t *array,
                                       uint32_t index,
                                       fgfx_vertex_t *out);
bool draw_cmd_vertex_at(const fgfx_command_t *cmd, uint32_t index,
                               fgfx_vertex_t *out);
const fgfx_surface_t *draw_cmd_texture(const fgfx_command_t *cmd);
const fgfx_material_t *draw_cmd_material(const fgfx_command_t *cmd);
const fgfx_sampler_state_t *draw_cmd_sampler(const fgfx_command_t *cmd);
void normalize3(float *x, float *y, float *z);
fgfx_color_t vertex_light_color(const fgfx_command_t *cmd,
                                       const fgfx_vertex_t *src);
size_t draw_cmd_index_count(const fgfx_command_t *cmd);
clip_vertex_t make_clip_vertex(const fgfx_command_t *cmd,
                                      const fgfx_vertex_t *src);
clip_vertex_t lerp_clip_vertex(clip_vertex_t a, clip_vertex_t b,
                                      float t);
float clip_plane_distance(clip_vertex_t v, clip_plane_t plane);
bool clip_vertex_projectable(clip_vertex_t v);
bool clip_vertex_inside_plane(clip_vertex_t v, clip_plane_t plane);
bool clip_plane_enabled(clip_plane_t plane, fgfx_depth_clip_mode_t mode);
bool clip_vertex_inside_frustum(clip_vertex_t v,
                                       fgfx_depth_clip_mode_t mode);
bool project_clip_vertex(const clip_vertex_t *src,
                                const fgfx_surface_t *target,
                                const fgfx_3d_state_t *state,
                                soft_vertex_t *dst);
bool transform_vertex(const fgfx_command_t *cmd,
                             const fgfx_vertex_t *src,
                             const fgfx_surface_t *target,
                             soft_vertex_t *dst);
bool clip_segment_plane(clip_vertex_t *a, clip_vertex_t *b,
                               clip_plane_t plane);
bool clip_line_frustum(clip_vertex_t a, clip_vertex_t b,
                              fgfx_depth_clip_mode_t mode,
                              clip_vertex_t *out_a, clip_vertex_t *out_b);
size_t clip_polygon_plane(const clip_vertex_t *in, size_t in_count,
                                 clip_vertex_t *out, clip_plane_t plane);
size_t clip_triangle_frustum(const clip_vertex_t in[3],
                                    fgfx_depth_clip_mode_t mode,
                                    clip_vertex_t out[FGFX_CLIP_POLY_MAX]);
float edge(float ax, float ay, float bx, float by, float px, float py);
bool depth_pass(fgfx_surface_t *target, int32_t x, int32_t y,
                       float z, fgfx_depth_func_t func);
void depth_write(fgfx_surface_t *target, int32_t x, int32_t y, float z);
bool compare_u8(uint8_t left, uint8_t right,
                       fgfx_compare_func_t func);
uint8_t stencil_read(const fgfx_surface_t *target, int32_t x,
                            int32_t y);
bool stencil_pass(const fgfx_surface_t *target, int32_t x, int32_t y,
                         const fgfx_stencil_state_t *state);
uint8_t stencil_apply_op(uint8_t current, uint8_t reference,
                                uint8_t write_mask, fgfx_stencil_op_t op);
void stencil_update(fgfx_surface_t *target, int32_t x, int32_t y,
                           const fgfx_stencil_state_t *state,
                           fgfx_stencil_op_t op);
fgfx_color_t shade_triangle(const fgfx_command_t *cmd,
                                   const soft_vertex_t v[3],
                                   float w0, float w1, float w2);
fgfx_color_t shade_soft_vertex(const fgfx_command_t *cmd,
                                      const soft_vertex_t *v);
void raster_triangle(fgfx_surface_t *target, const soft_state_t *st,
                            const fgfx_command_t *cmd,
                            const soft_vertex_t v[3],
                            fgfx_diagnostics_t *diag);
void draw_triangle(fgfx_surface_t *target, const soft_state_t *st,
                          const fgfx_command_t *cmd,
                          uint32_t i0, uint32_t i1, uint32_t i2,
                          fgfx_diagnostics_t *diag);
uint32_t fetch_index(const fgfx_command_t *cmd, size_t i);
void op_draw_vertices(fgfx_surface_t *target, const soft_state_t *st,
                             const fgfx_command_t *cmd,
                             fgfx_diagnostics_t *diag);

#endif /* FGFX_SOFT_INTERNAL_H */
