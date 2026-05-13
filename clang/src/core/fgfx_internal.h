/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#ifndef FGFX_INTERNAL_H
#define FGFX_INTERNAL_H

#include <fgfx/fgfx.h>

typedef enum
{
  FGFX_CMD_CLEAR,
  FGFX_CMD_FILL_RECT,
  FGFX_CMD_STROKE_RECT,
  FGFX_CMD_STROKE_RECT_STYLED,
  FGFX_CMD_FILL_ROUNDED_RECT,
  FGFX_CMD_FILL_ROUNDED_RECT_RADII,
  FGFX_CMD_STROKE_ROUNDED_RECT,
  FGFX_CMD_STROKE_ROUNDED_RECT_RADII,
  FGFX_CMD_FILL_ELLIPSE,
  FGFX_CMD_STROKE_ELLIPSE,
  FGFX_CMD_STROKE_ELLIPSE_STYLED,
  FGFX_CMD_LINE,
  FGFX_CMD_LINE_STYLED,
  FGFX_CMD_GRADIENT_RECT,
  FGFX_CMD_BLIT,
  FGFX_CMD_BLIT_AFFINE,
  FGFX_CMD_MASK_BLEND,
  FGFX_CMD_FILL_PATH,
  FGFX_CMD_STROKE_PATH,
  FGFX_CMD_STROKE_PATH_STYLED,
  FGFX_CMD_DRAW_VERTICES,
  FGFX_CMD_DRAW_MESH,
  FGFX_CMD_DRAW_VERTICES_MATERIAL,
  FGFX_CMD_DRAW_MESH_MATERIAL,
  FGFX_CMD_DRAW_VERTICES_TRANSFORM,
  FGFX_CMD_DRAW_MESH_TRANSFORM,
  FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM,
  FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM,
  FGFX_CMD_DRAW_VERTEX_ARRAY,
  FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL,
  FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM,
  FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM,
  FGFX_CMD_PUSH_STATE,
  FGFX_CMD_POP_STATE,
  FGFX_CMD_CLIP_RECT,
  FGFX_CMD_SET_TRANSFORM,
  FGFX_CMD_CONCAT_TRANSFORM,
  FGFX_CMD_RESET_TRANSFORM,
  FGFX_CMD_SET_OPACITY,
  FGFX_CMD_BEGIN_LAYER,
  FGFX_CMD_END_LAYER
} fgfx_cmd_kind_t;

typedef struct
{
  fgfx_cmd_kind_t kind;
  union
  {
    struct
    {
      fgfx_color_t color;
    } clear;

    struct
    {
      fgfx_rect_t rect;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } fill_rect;

    struct
    {
      fgfx_rect_t rect;
      int32_t thickness;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } stroke_rect;

    struct
    {
      fgfx_rect_t rect;
      fgfx_stroke_style_t style;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } stroke_rect_styled;

    struct
    {
      fgfx_rect_t rect;
      int32_t radius;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } fill_rounded_rect;

    struct
    {
      fgfx_rect_t rect;
      fgfx_corner_radii_t radii;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } fill_rounded_rect_radii;

    struct
    {
      fgfx_rect_t rect;
      int32_t radius;
      int32_t thickness;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } stroke_rounded_rect;

    struct
    {
      fgfx_rect_t rect;
      fgfx_corner_radii_t radii;
      fgfx_stroke_style_t style;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } stroke_rounded_rect_radii;

    struct
    {
      fgfx_rect_t rect;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } fill_ellipse;

    struct
    {
      fgfx_rect_t rect;
      int32_t thickness;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } stroke_ellipse;

    struct
    {
      fgfx_rect_t rect;
      fgfx_stroke_style_t style;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } stroke_ellipse_styled;

    struct
    {
      int32_t x0;
      int32_t y0;
      int32_t x1;
      int32_t y1;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } line;

    struct
    {
      int32_t x0;
      int32_t y0;
      int32_t x1;
      int32_t y1;
      fgfx_stroke_style_t style;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } line_styled;

    struct
    {
      fgfx_rect_t rect;
      fgfx_color_t c0;
      fgfx_color_t c1;
      bool vertical;
      fgfx_blend_t blend;
    } gradient_rect;

    struct
    {
      const fgfx_surface_t *src;
      fgfx_rect_t src_rect;
      fgfx_rect_t dst_rect;
      fgfx_filter_t filter;
      fgfx_blend_t blend;
      fgfx_alpha_mode_t alpha_mode;
    } blit;

    struct
    {
      const fgfx_surface_t *src;
      fgfx_rect_t src_rect;
      fgfx_rect_t dst_bounds;
      fgfx_transform2d_t dst_to_src;
      fgfx_filter_t filter;
      fgfx_blend_t blend;
      fgfx_alpha_mode_t alpha_mode;
    } blit_affine;

    struct
    {
      const fgfx_surface_t *mask;
      fgfx_rect_t mask_rect;
      fgfx_rect_t dst_rect;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } mask_blend;

    struct
    {
      const fgfx_point_t *points;
      size_t point_count;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } fill_path;

    struct
    {
      const fgfx_point_t *points;
      size_t point_count;
      bool closed;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } stroke_path;

    struct
    {
      const fgfx_point_t *points;
      size_t point_count;
      bool closed;
      fgfx_stroke_style_t style;
      fgfx_color_t color;
      fgfx_blend_t blend;
    } stroke_path_styled;

    struct
    {
      fgfx_primitive_t primitive;
      const fgfx_vertex_t *vertices;
      size_t vertex_count;
      const uint32_t *indices;
      size_t index_count;
      const fgfx_surface_t *texture;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_vertices;

    struct
    {
      const fgfx_mesh_t *mesh;
      const fgfx_surface_t *texture;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_mesh;

    struct
    {
      fgfx_primitive_t primitive;
      const fgfx_vertex_t *vertices;
      size_t vertex_count;
      const uint32_t *indices;
      size_t index_count;
      const fgfx_material_t *material;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_vertices_material;

    struct
    {
      const fgfx_mesh_t *mesh;
      const fgfx_material_t *material;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_mesh_material;

    struct
    {
      fgfx_primitive_t primitive;
      const fgfx_vertex_t *vertices;
      size_t vertex_count;
      const uint32_t *indices;
      size_t index_count;
      const fgfx_surface_t *texture;
      fgfx_transform3d_t transform;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_vertices_transform;

    struct
    {
      const fgfx_mesh_t *mesh;
      const fgfx_surface_t *texture;
      fgfx_transform3d_t transform;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_mesh_transform;

    struct
    {
      fgfx_primitive_t primitive;
      const fgfx_vertex_t *vertices;
      size_t vertex_count;
      const uint32_t *indices;
      size_t index_count;
      const fgfx_material_t *material;
      fgfx_transform3d_t transform;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_vertices_material_transform;

    struct
    {
      const fgfx_mesh_t *mesh;
      const fgfx_material_t *material;
      fgfx_transform3d_t transform;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_mesh_material_transform;

    struct
    {
      const fgfx_vertex_array_t *array;
      const fgfx_surface_t *texture;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_vertex_array;

    struct
    {
      const fgfx_vertex_array_t *array;
      const fgfx_material_t *material;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_vertex_array_material;

    struct
    {
      const fgfx_vertex_array_t *array;
      const fgfx_surface_t *texture;
      fgfx_transform3d_t transform;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_vertex_array_transform;

    struct
    {
      const fgfx_vertex_array_t *array;
      const fgfx_material_t *material;
      fgfx_transform3d_t transform;
      float mvp[16];
      fgfx_3d_state_t state;
    } draw_vertex_array_material_transform;

    struct
    {
      fgfx_rect_t rect;
    } clip_rect;

    struct
    {
      fgfx_transform2d_t transform;
    } transform;

    struct
    {
      uint8_t opacity;
    } set_opacity;

    struct
    {
      fgfx_rect_t bounds;
      uint8_t opacity;
      fgfx_blend_t blend;
    } begin_layer;
  } u;
} fgfx_command_t;

fgfx_command_t *fgfx_dl_push(fgfx_display_list_t *list, fgfx_cmd_kind_t kind);
fgfx_status_t fgfx_soft_render_range(const fgfx_display_list_t *list,
                                     size_t first, size_t count,
                                     fgfx_surface_t *target,
                                     fgfx_diagnostics_t *diag);
fgfx_status_t fgfx_soft_render_range_with_workspace(
                                     const fgfx_display_list_t *list,
                                     size_t first, size_t count,
                                     fgfx_surface_t *target,
                                     fgfx_diagnostics_t *diag,
                                     fgfx_layer_workspace_t *workspace);

#endif
