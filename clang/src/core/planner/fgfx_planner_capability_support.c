/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral command capability support predicates.
 * backend-neutral 命令 capability 支持谓词。
 */

#include "fgfx_planner_capability_internal.h"

#include <string.h>

fgfx_blend_t fgfx_command_blend(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return FGFX_BLEND_REPLACE;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_FILL_RECT:
        return cmd->u.fill_rect.blend;

      case FGFX_CMD_STROKE_RECT:
        return cmd->u.stroke_rect.blend;

      case FGFX_CMD_STROKE_RECT_STYLED:
        return cmd->u.stroke_rect_styled.blend;

      case FGFX_CMD_FILL_ROUNDED_RECT:
        return cmd->u.fill_rounded_rect.blend;

      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        return cmd->u.fill_rounded_rect_radii.blend;

      case FGFX_CMD_STROKE_ROUNDED_RECT:
        return cmd->u.stroke_rounded_rect.blend;

      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        return cmd->u.stroke_rounded_rect_radii.blend;

      case FGFX_CMD_FILL_ELLIPSE:
        return cmd->u.fill_ellipse.blend;

      case FGFX_CMD_STROKE_ELLIPSE:
        return cmd->u.stroke_ellipse.blend;

      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        return cmd->u.stroke_ellipse_styled.blend;

      case FGFX_CMD_LINE:
        return cmd->u.line.blend;

      case FGFX_CMD_LINE_STYLED:
        return cmd->u.line_styled.blend;

      case FGFX_CMD_GRADIENT_RECT:
        return cmd->u.gradient_rect.blend;

      case FGFX_CMD_BLIT:
        return cmd->u.blit.blend;

      case FGFX_CMD_BLIT_AFFINE:
        return cmd->u.blit_affine.blend;

      case FGFX_CMD_MASK_BLEND:
        return cmd->u.mask_blend.blend;

      case FGFX_CMD_FILL_PATH:
        return cmd->u.fill_path.blend;

      case FGFX_CMD_STROKE_PATH:
        return cmd->u.stroke_path.blend;

      case FGFX_CMD_STROKE_PATH_STYLED:
        return cmd->u.stroke_path_styled.blend;

      case FGFX_CMD_DRAW_VERTICES:
        return cmd->u.draw_vertices.state.blend;

      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.state.blend;

      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.state.blend;

      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.state.blend;

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.state.blend;

      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.state.blend;

      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.state.blend;

      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.state.blend;

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.state.blend;

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.state.blend;

      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.state.blend;

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.state.blend;

      case FGFX_CMD_CLEAR:
      default:
        return FGFX_BLEND_REPLACE;
    }
}
bool fgfx_mvp_is_identity(const float mvp[16])
{
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };
  size_t i;

  for (i = 0; i < 16; i++)
    {
      if (mvp[i] != identity[i])
        {
          return false;
        }
    }

  return true;
}

bool fgfx_sampler_is_default(const fgfx_sampler_state_t *sampler)
{
  return sampler->filter == FGFX_FILTER_BILINEAR &&
         sampler->wrap_u == FGFX_TEXTURE_WRAP_CLAMP &&
         sampler->wrap_v == FGFX_TEXTURE_WRAP_CLAMP;
}

bool fgfx_viewport_state_is_default(const fgfx_3d_state_t *state)
{
  return state->viewport.w <= 0 && state->viewport.h <= 0 &&
         state->depth_min == 0.0f && state->depth_max == 1.0f &&
         !state->depth_clip;
}

static bool fgfx_light_state_supported_by_caps(const fgfx_3d_state_t *state,
                                               const fgfx_caps_t *caps)
{
  size_t i;

  if (state->light_count > FGFX_LIGHT_MAX ||
      state->light_count > caps->max_lights)
    {
      return false;
    }

  for (i = 0; i < state->light_count; i++)
    {
      const fgfx_light_t *light = &state->lights[i];
      if (light->type == FGFX_LIGHT_DIRECTIONAL &&
          !caps->directional_light)
        {
          return false;
        }

      if (light->type == FGFX_LIGHT_POINT &&
          (!caps->point_light || light->range <= 0.0f))
        {
          return false;
        }
    }

  return true;
}

bool fgfx_material_lighting_supported_by_caps(
                                      const fgfx_material_t *material,
                                      const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps)
{
  if (material->shading == FGFX_MATERIAL_SHADING_UNLIT)
    {
      return true;
    }

  return material->shading == FGFX_MATERIAL_SHADING_LAMBERT &&
         caps->material_lighting && caps->vertex_normals &&
         fgfx_light_state_supported_by_caps(state, caps);
}

bool fgfx_planner_pass_transform2d_is_identity(fgfx_transform2d_t transform)
{
  fgfx_transform2d_t id = fgfx_transform2d_identity();

  return memcmp(&transform, &id, sizeof(transform)) == 0;
}

bool fgfx_command_transform_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  return caps->transform_2d ||
         (cmd->kind == FGFX_CMD_FILL_RECT && caps->fill_rect_transform) ||
         (cmd->kind == FGFX_CMD_STROKE_RECT &&
          caps->stroke_rect_transform) ||
         (cmd->kind == FGFX_CMD_LINE && caps->line_transform) ||
         (cmd->kind == FGFX_CMD_LINE_STYLED &&
          (caps->line_stroke_style || caps->line_dash_stroke) &&
          caps->line_transform) ||
         (cmd->kind == FGFX_CMD_STROKE_RECT_STYLED &&
          (caps->rect_stroke_style || caps->rect_dash_stroke) &&
          caps->line_transform &&
          fgfx_rect_stroke_style_supported_by_caps(
              &cmd->u.stroke_rect_styled.style, caps)) ||
         (cmd->kind == FGFX_CMD_BLIT && caps->blit_transform) ||
         (cmd->kind == FGFX_CMD_MASK_BLEND && caps->mask_transform) ||
         (cmd->kind == FGFX_CMD_GRADIENT_RECT && caps->gradient_transform);
}

bool fgfx_stroke_style_has_dash(
                                      const fgfx_stroke_style_t *style)
{
  return style != NULL && style->dash_count > 0;
}

bool fgfx_line_stroke_style_supported_by_caps(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps)
{
  if (style == NULL || caps == NULL)
    {
      return false;
    }

  if (caps->stroke_style &&
      (!fgfx_stroke_style_has_dash(style) || caps->dash_stroke))
    {
      return true;
    }

  if (!fgfx_stroke_style_has_dash(style))
    {
      return caps->line_stroke_style &&
             (style->cap == FGFX_STROKE_CAP_BUTT ||
              style->cap == FGFX_STROKE_CAP_SQUARE ||
              style->cap == FGFX_STROKE_CAP_ROUND);
    }

  return caps->line_dash_stroke &&
         style->thickness > 0 &&
         style->cap == FGFX_STROKE_CAP_BUTT;
}

bool fgfx_rect_stroke_style_supported_by_caps(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps)
{
  if (style == NULL || caps == NULL)
    {
      return false;
    }

  if (caps->stroke_style &&
      (!fgfx_stroke_style_has_dash(style) || caps->dash_stroke))
    {
      return true;
    }

  if (!fgfx_stroke_style_has_dash(style))
    {
      return caps->rect_stroke_style &&
             style->thickness > 0 &&
             style->join == FGFX_STROKE_JOIN_BEVEL &&
             (style->cap == FGFX_STROKE_CAP_BUTT ||
              style->cap == FGFX_STROKE_CAP_SQUARE);
    }

  return caps->rect_dash_stroke &&
         style->thickness > 0 &&
         style->join == FGFX_STROKE_JOIN_BEVEL &&
         style->cap == FGFX_STROKE_CAP_BUTT;
}

bool fgfx_rounded_rect_radii_stroke_supported_by_caps(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps)
{
  if (style == NULL || caps == NULL)
    {
      return false;
    }

  if (caps->stroke_style &&
      (!fgfx_stroke_style_has_dash(style) || caps->dash_stroke))
    {
      return true;
    }

  if (style->thickness <= 0 ||
      style->cap != FGFX_STROKE_CAP_BUTT ||
      style->join != FGFX_STROKE_JOIN_BEVEL)
    {
      return false;
    }

  if (fgfx_stroke_style_has_dash(style))
    {
      return caps->rounded_rect_radii_dash_stroke;
    }

  return caps->rounded_rect_radii_stroke;
}

bool fgfx_ellipse_stroke_style_supported_by_caps(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps)
{
  if (style == NULL || caps == NULL)
    {
      return false;
    }

  if (caps->stroke_style &&
      (!fgfx_stroke_style_has_dash(style) || caps->dash_stroke))
    {
      return true;
    }

  if (style->thickness <= 0 ||
      style->cap != FGFX_STROKE_CAP_BUTT ||
      style->join != FGFX_STROKE_JOIN_BEVEL)
    {
      return false;
    }

  if (fgfx_stroke_style_has_dash(style))
    {
      return caps->ellipse_dash_stroke;
    }

  return caps->ellipse_stroke_style;
}

bool fgfx_caps_support_format(uint32_t formats,
                                     fgfx_format_t format)
{
  return format >= 0 && (uint32_t)format < 32u &&
         (formats & (1u << (uint32_t)format)) != 0;
}

bool fgfx_caps_support_blend(const fgfx_caps_t *caps,
                                    fgfx_blend_t blend)
{
  return caps != NULL && blend >= 0 && (uint32_t)blend < 32u &&
         (caps->blend_modes & (1u << (uint32_t)blend)) != 0;
}

static bool fgfx_texture_surface_supported_by_caps(
                                      const fgfx_surface_t *surface,
                                      const fgfx_caps_t *caps)
{
  return surface == NULL ||
         fgfx_caps_support_format(caps->texture_formats, surface->format);
}

static bool fgfx_material_texture_supported_by_caps(
                                      const fgfx_material_t *material,
                                      const fgfx_caps_t *caps)
{
  if (material == NULL ||
      (material->mode != FGFX_MATERIAL_TEXTURED &&
       material->mode != FGFX_MATERIAL_TEXTURED_VERTEX_COLOR))
    {
      return true;
    }

  return material->texture != NULL &&
         fgfx_texture_surface_supported_by_caps(material->texture->surface,
                                                caps);
}

bool fgfx_command_source_formats_supported_by_caps(
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_BLIT:
        return fgfx_texture_surface_supported_by_caps(cmd->u.blit.src, caps);

      case FGFX_CMD_BLIT_AFFINE:
        return fgfx_texture_surface_supported_by_caps(
            cmd->u.blit_affine.src, caps);

      case FGFX_CMD_MASK_BLEND:
        return fgfx_texture_surface_supported_by_caps(
            cmd->u.mask_blend.mask, caps);

      case FGFX_CMD_DRAW_VERTICES:
        return fgfx_texture_surface_supported_by_caps(
            cmd->u.draw_vertices.texture, caps);

      case FGFX_CMD_DRAW_MESH:
        return fgfx_texture_surface_supported_by_caps(
            cmd->u.draw_mesh.texture, caps);

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return fgfx_texture_surface_supported_by_caps(
            cmd->u.draw_vertices_transform.texture, caps);

      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return fgfx_texture_surface_supported_by_caps(
            cmd->u.draw_mesh_transform.texture, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return fgfx_texture_surface_supported_by_caps(
            cmd->u.draw_vertex_array.texture, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return fgfx_texture_surface_supported_by_caps(
            cmd->u.draw_vertex_array_transform.texture, caps);

      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return fgfx_material_texture_supported_by_caps(
            cmd->u.draw_vertices_material.material, caps);

      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return fgfx_material_texture_supported_by_caps(
            cmd->u.draw_mesh_material.material, caps);

      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return fgfx_material_texture_supported_by_caps(
            cmd->u.draw_vertices_material_transform.material, caps);

      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return fgfx_material_texture_supported_by_caps(
            cmd->u.draw_mesh_material_transform.material, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return fgfx_material_texture_supported_by_caps(
            cmd->u.draw_vertex_array_material.material, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return fgfx_material_texture_supported_by_caps(
            cmd->u.draw_vertex_array_material_transform.material, caps);

      default:
        return true;
    }
}

bool fgfx_command_opacity_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_BLIT:
      case FGFX_CMD_BLIT_AFFINE:
        return caps->texture_opacity;

      default:
        return caps->opacity;
    }
}

bool fgfx_index_buffer_supported_by_caps(
                                      const fgfx_index_buffer_t *indices,
                                      const fgfx_caps_t *caps)
{
  if (indices == NULL)
    {
      return true;
    }

  if (indices->index_type == FGFX_INDEX_U16)
    {
      return caps->index_u16;
    }

  if (indices->index_type == FGFX_INDEX_U32)
    {
      return caps->index_u32;
    }

  return false;
}

static bool fgfx_command_supported_by_caps(const fgfx_command_t *cmd,
                                           const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  if (!fgfx_command_source_formats_supported_by_caps(cmd, caps))
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_PUSH_STATE:
      case FGFX_CMD_POP_STATE:
      case FGFX_CMD_CLIP_RECT:
      case FGFX_CMD_SET_TRANSFORM:
      case FGFX_CMD_CONCAT_TRANSFORM:
      case FGFX_CMD_RESET_TRANSFORM:
      case FGFX_CMD_SET_OPACITY:
      case FGFX_CMD_BEGIN_LAYER:
      case FGFX_CMD_END_LAYER:
        return true;

      case FGFX_CMD_CLEAR:
      case FGFX_CMD_FILL_RECT:
      case FGFX_CMD_STROKE_RECT:
      case FGFX_CMD_STROKE_RECT_STYLED:
      case FGFX_CMD_FILL_ROUNDED_RECT:
      case FGFX_CMD_STROKE_ROUNDED_RECT:
      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
      case FGFX_CMD_FILL_ELLIPSE:
      case FGFX_CMD_STROKE_ELLIPSE:
      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
      case FGFX_CMD_LINE:
      case FGFX_CMD_LINE_STYLED:
      case FGFX_CMD_BLIT:
      case FGFX_CMD_BLIT_AFFINE:
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_MASK_BLEND:
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
      case FGFX_CMD_STROKE_PATH_STYLED:
        return fgfx_command_2d_supported_by_caps(cmd, caps);

      default:
        return fgfx_command_3d_supported_by_caps(cmd, caps);
    }
}

bool fgfx_command_supported_by_caps_state(
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps,
                                      const fgfx_planner_state_t *state,
                                      const fgfx_surface_t *target)
{
  bool needs_clip;

  if (fgfx_cmd_is_state(cmd))
    {
      return true;
    }

  if (!fgfx_command_supported_by_caps(cmd, caps))
    {
      return false;
    }

  if (target != NULL &&
      !fgfx_caps_support_format(caps->surface_formats, target->format))
    {
      return false;
    }

  if (!fgfx_caps_support_blend(caps, fgfx_command_blend(cmd)))
    {
      return false;
    }

  if (state != NULL && state->layer_depth > 0 && !caps->layer)
    {
      return false;
    }

  if (cmd == NULL || state == NULL || cmd->kind == FGFX_CMD_CLEAR)
    {
      return true;
    }

  needs_clip = !fgfx_rect_equal(state->state.clip, fgfx_target_bounds(target));
  if (needs_clip && !caps->clip)
    {
      return false;
    }

  if (fgfx_command_is_2d_draw(cmd))
    {
      if (!fgfx_planner_pass_transform2d_is_identity(state->state.transform) &&
          !fgfx_command_transform_supported_by_caps(cmd, caps))
        {
          return false;
        }

      if (state->state.opacity != 255 &&
          !fgfx_command_opacity_supported_by_caps(cmd, caps))
        {
          return false;
        }
    }

  return true;
}
