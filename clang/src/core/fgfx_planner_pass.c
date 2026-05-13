/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_planner_internal.h"

#include <limits.h>
#include <string.h>

static fgfx_blend_t fgfx_command_blend(const fgfx_command_t *cmd);

static bool fgfx_mvp_is_identity(const float mvp[16])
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

static bool fgfx_sampler_is_default(const fgfx_sampler_state_t *sampler)
{
  return sampler->filter == FGFX_FILTER_BILINEAR &&
         sampler->wrap_u == FGFX_TEXTURE_WRAP_CLAMP &&
         sampler->wrap_v == FGFX_TEXTURE_WRAP_CLAMP;
}

static bool fgfx_viewport_state_is_default(const fgfx_3d_state_t *state)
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

static bool fgfx_material_lighting_supported_by_caps(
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

static bool fgfx_transform2d_is_identity(fgfx_transform2d_t transform)
{
  fgfx_transform2d_t id = fgfx_transform2d_identity();

  return memcmp(&transform, &id, sizeof(transform)) == 0;
}

static bool fgfx_stroke_style_has_dash(
                                      const fgfx_stroke_style_t *style)
{
  return style != NULL && style->dash_count > 0;
}

static bool fgfx_caps_support_format(uint32_t formats,
                                     fgfx_format_t format)
{
  return format >= 0 && (uint32_t)format < 32u &&
         (formats & (1u << (uint32_t)format)) != 0;
}

static bool fgfx_caps_support_blend(const fgfx_caps_t *caps,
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

static bool fgfx_command_source_formats_supported_by_caps(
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

static bool fgfx_index_buffer_supported_by_caps(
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

static bool fgfx_material_supported_by_caps(const fgfx_material_t *material,
                                            const fgfx_3d_state_t *state,
                                            const fgfx_caps_t *caps)
{
  if (!caps->material_resource || material == NULL)
    {
      return false;
    }

  if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
      !caps->material_solid_color)
    {
      return false;
    }

  if ((material->mode == FGFX_MATERIAL_TEXTURED ||
       material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
      (!caps->texture_resource || !caps->material_textured))
    {
      return false;
    }

  if (!fgfx_sampler_is_default(&material->sampler) &&
      !caps->sampler_state_3d)
    {
      return false;
    }

  return fgfx_material_lighting_supported_by_caps(material, state, caps);
}

static bool fgfx_3d_state_supported_by_caps(const fgfx_3d_state_t *state,
                                            const fgfx_caps_t *caps)
{
  if (!fgfx_viewport_state_is_default(state) && !caps->viewport_3d)
    {
      return false;
    }

  if (state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_CANONICAL &&
      !caps->depth_clip_mode_3d)
    {
      return false;
    }

  if (!fgfx_sampler_is_default(&state->sampler) && !caps->sampler_state_3d)
    {
      return false;
    }

  if (state->stencil.enabled || state->depth_write ||
      state->depth_func != FGFX_DEPTH_ALWAYS)
    {
      return caps->depth_stencil;
    }

  return true;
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
        return caps->profile_2d && caps->clear;

      case FGFX_CMD_FILL_RECT:
        return caps->profile_2d && caps->fill_rect;

      case FGFX_CMD_STROKE_RECT:
        return caps->profile_2d && caps->stroke_rect;

      case FGFX_CMD_STROKE_RECT_STYLED:
        return caps->profile_2d && caps->stroke_rect &&
               caps->stroke_style &&
               (!fgfx_stroke_style_has_dash(&cmd->u.stroke_rect_styled.style) ||
                caps->dash_stroke);

      case FGFX_CMD_FILL_ROUNDED_RECT:
      case FGFX_CMD_STROKE_ROUNDED_RECT:
        return caps->profile_2d && caps->rounded_rect;

      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        return caps->profile_2d && caps->rounded_rect &&
               caps->corner_radii;

      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        return caps->profile_2d && caps->rounded_rect &&
               caps->corner_radii && caps->stroke_style &&
               (!fgfx_stroke_style_has_dash(
                   &cmd->u.stroke_rounded_rect_radii.style) ||
                caps->dash_stroke);

      case FGFX_CMD_FILL_ELLIPSE:
      case FGFX_CMD_STROKE_ELLIPSE:
        return caps->profile_2d && caps->ellipse;

      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        return caps->profile_2d && caps->ellipse && caps->stroke_style &&
               (!fgfx_stroke_style_has_dash(
                   &cmd->u.stroke_ellipse_styled.style) ||
                caps->dash_stroke);

      case FGFX_CMD_LINE:
        return caps->profile_2d && caps->line;

      case FGFX_CMD_LINE_STYLED:
        return caps->profile_2d && caps->line && caps->stroke_style &&
               (!fgfx_stroke_style_has_dash(&cmd->u.line_styled.style) ||
                caps->dash_stroke);

      case FGFX_CMD_BLIT:
        if (!caps->profile_2d || !caps->blit)
          {
            return false;
          }

        if ((cmd->u.blit.src_rect.w != cmd->u.blit.dst_rect.w ||
             cmd->u.blit.src_rect.h != cmd->u.blit.dst_rect.h) &&
            !caps->blit_scale)
          {
            return false;
          }

        if (cmd->u.blit.filter == FGFX_FILTER_NEAREST)
          {
            return caps->filter_nearest;
          }

        return caps->filter_bilinear;

      case FGFX_CMD_BLIT_AFFINE:
        if (!caps->profile_2d || !caps->blit || !caps->blit_affine)
          {
            return false;
          }

        if (cmd->u.blit_affine.filter == FGFX_FILTER_NEAREST)
          {
            return caps->filter_nearest;
          }

        return caps->filter_bilinear;

      case FGFX_CMD_GRADIENT_RECT:
        return caps->profile_2d && caps->gradient;

      case FGFX_CMD_MASK_BLEND:
        return caps->profile_2d && caps->mask;

      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        return caps->profile_2d && caps->path;

      case FGFX_CMD_STROKE_PATH_STYLED:
        return caps->profile_2d && caps->path && caps->stroke_style &&
               (!fgfx_stroke_style_has_dash(
                   &cmd->u.stroke_path_styled.style) ||
                caps->dash_stroke);

      case FGFX_CMD_DRAW_VERTICES:
        if (!caps->profile_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices.texture != NULL &&
            !caps->texture_resource)
          {
            return false;
          }

        if (!fgfx_mvp_is_identity(cmd->u.draw_vertices.mvp) &&
            !caps->mvp_matrix)
          {
            return false;
          }

        if (!fgfx_viewport_state_is_default(&cmd->u.draw_vertices.state) &&
            !caps->viewport_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices.state.depth_clip_mode !=
                FGFX_DEPTH_CLIP_MODE_CANONICAL &&
            !caps->depth_clip_mode_3d)
          {
            return false;
          }

        if (!fgfx_sampler_is_default(&cmd->u.draw_vertices.state.sampler) &&
            !caps->sampler_state_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices.state.stencil.enabled ||
            cmd->u.draw_vertices.state.depth_write ||
            cmd->u.draw_vertices.state.depth_func != FGFX_DEPTH_ALWAYS)
          {
            return caps->depth_stencil;
          }

        return true;

      case FGFX_CMD_DRAW_MESH:
        {
          const fgfx_mesh_t *mesh = cmd->u.draw_mesh.mesh;
          if (!caps->profile_3d || !caps->mesh_resource || mesh == NULL)
            {
              return false;
            }

          if (cmd->u.draw_mesh.texture != NULL && !caps->texture_resource)
            {
              return false;
            }

          if (mesh->index_buffer != NULL)
            {
              if (mesh->index_buffer->index_type == FGFX_INDEX_U16 &&
                  !caps->index_u16)
                {
                  return false;
                }

              if (mesh->index_buffer->index_type == FGFX_INDEX_U32 &&
                  !caps->index_u32)
                {
                  return false;
                }
            }

          if (!fgfx_mvp_is_identity(cmd->u.draw_mesh.mvp) &&
              !caps->mvp_matrix)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(&cmd->u.draw_mesh.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&cmd->u.draw_mesh.state.sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh.state.stencil.enabled ||
              cmd->u.draw_mesh.state.depth_write ||
              cmd->u.draw_mesh.state.depth_func != FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        {
          const fgfx_material_t *material =
            cmd->u.draw_vertices_material.material;
          if (!caps->profile_3d || !caps->material_resource ||
              material == NULL)
            {
              return false;
            }

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if (!fgfx_mvp_is_identity(cmd->u.draw_vertices_material.mvp) &&
              !caps->mvp_matrix)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_vertices_material.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_vertices_material.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material, &cmd->u.draw_vertices_material.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_vertices_material.state.stencil.enabled ||
              cmd->u.draw_vertices_material.state.depth_write ||
              cmd->u.draw_vertices_material.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_MESH_MATERIAL:
        {
          const fgfx_mesh_t *mesh = cmd->u.draw_mesh_material.mesh;
          const fgfx_material_t *material =
            cmd->u.draw_mesh_material.material;
          if (!caps->profile_3d || !caps->mesh_resource ||
              !caps->material_resource || mesh == NULL ||
              material == NULL)
            {
              return false;
            }

          if (mesh->index_buffer != NULL)
            {
              if (mesh->index_buffer->index_type == FGFX_INDEX_U16 &&
                  !caps->index_u16)
                {
                  return false;
                }

              if (mesh->index_buffer->index_type == FGFX_INDEX_U32 &&
                  !caps->index_u32)
                {
                  return false;
                }
            }

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if (!fgfx_mvp_is_identity(cmd->u.draw_mesh_material.mvp) &&
              !caps->mvp_matrix)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_mesh_material.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_material.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material, &cmd->u.draw_mesh_material.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_mesh_material.state.stencil.enabled ||
              cmd->u.draw_mesh_material.state.depth_write ||
              cmd->u.draw_mesh_material.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        if (!caps->profile_3d || !caps->transform_3d || !caps->camera_3d ||
            !caps->mvp_matrix)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.texture != NULL &&
            !caps->texture_resource)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.transform.has_normal_matrix &&
            !caps->normal_matrix_3d)
          {
            return false;
          }

        if (!fgfx_viewport_state_is_default(
                &cmd->u.draw_vertices_transform.state) &&
            !caps->viewport_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.state.depth_clip_mode !=
                FGFX_DEPTH_CLIP_MODE_CANONICAL &&
            !caps->depth_clip_mode_3d)
          {
            return false;
          }

        if (!fgfx_sampler_is_default(
                &cmd->u.draw_vertices_transform.state.sampler) &&
            !caps->sampler_state_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.state.stencil.enabled ||
            cmd->u.draw_vertices_transform.state.depth_write ||
            cmd->u.draw_vertices_transform.state.depth_func !=
              FGFX_DEPTH_ALWAYS)
          {
            return caps->depth_stencil;
          }

        return true;

      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        {
          const fgfx_mesh_t *mesh = cmd->u.draw_mesh_transform.mesh;
          if (!caps->profile_3d || !caps->mesh_resource ||
              !caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix ||
              mesh == NULL)
            {
              return false;
            }

          if (cmd->u.draw_mesh_transform.texture != NULL &&
              !caps->texture_resource)
            {
              return false;
            }

          if (mesh->index_buffer != NULL)
            {
              if (mesh->index_buffer->index_type == FGFX_INDEX_U16 &&
                  !caps->index_u16)
                {
                  return false;
                }

              if (mesh->index_buffer->index_type == FGFX_INDEX_U32 &&
                  !caps->index_u32)
                {
                  return false;
                }
            }

          if (cmd->u.draw_mesh_transform.transform.has_normal_matrix &&
              !caps->normal_matrix_3d)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_mesh_transform.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_transform.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(
                  &cmd->u.draw_mesh_transform.state.sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_transform.state.stencil.enabled ||
              cmd->u.draw_mesh_transform.state.depth_write ||
              cmd->u.draw_mesh_transform.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        {
          const fgfx_material_t *material =
            cmd->u.draw_vertices_material_transform.material;
          if (!caps->profile_3d || !caps->material_resource ||
              !caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix ||
              material == NULL)
            {
              return false;
            }

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if ((material->shading == FGFX_MATERIAL_SHADING_LAMBERT ||
               cmd->u.draw_vertices_material_transform.transform
                 .has_normal_matrix) &&
              !caps->normal_matrix_3d)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_vertices_material_transform.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_vertices_material_transform.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material,
                  &cmd->u.draw_vertices_material_transform.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_vertices_material_transform.state.stencil.enabled ||
              cmd->u.draw_vertices_material_transform.state.depth_write ||
              cmd->u.draw_vertices_material_transform.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        {
          const fgfx_mesh_t *mesh =
            cmd->u.draw_mesh_material_transform.mesh;
          const fgfx_material_t *material =
            cmd->u.draw_mesh_material_transform.material;
          if (!caps->profile_3d || !caps->mesh_resource ||
              !caps->material_resource || !caps->transform_3d ||
              !caps->camera_3d || !caps->mvp_matrix || mesh == NULL ||
              material == NULL)
            {
              return false;
            }

          if (mesh->index_buffer != NULL)
            {
              if (mesh->index_buffer->index_type == FGFX_INDEX_U16 &&
                  !caps->index_u16)
                {
                  return false;
                }

              if (mesh->index_buffer->index_type == FGFX_INDEX_U32 &&
                  !caps->index_u32)
                {
                  return false;
                }
            }

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if ((material->shading == FGFX_MATERIAL_SHADING_LAMBERT ||
               cmd->u.draw_mesh_material_transform.transform
                 .has_normal_matrix) &&
              !caps->normal_matrix_3d)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_mesh_material_transform.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_material_transform.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material,
                  &cmd->u.draw_mesh_material_transform.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_mesh_material_transform.state.stencil.enabled ||
              cmd->u.draw_mesh_material_transform.state.depth_write ||
              cmd->u.draw_mesh_material_transform.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams ||
            cmd->u.draw_vertex_array.array == NULL)
          {
            return false;
          }

        if (cmd->u.draw_vertex_array.texture != NULL &&
            !caps->texture_resource)
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array.array->index_buffer, caps))
          {
            return false;
          }

        if (!fgfx_mvp_is_identity(cmd->u.draw_vertex_array.mvp) &&
            !caps->mvp_matrix)
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array.state, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams ||
            cmd->u.draw_vertex_array_material.array == NULL ||
            !fgfx_material_supported_by_caps(
                cmd->u.draw_vertex_array_material.material,
                &cmd->u.draw_vertex_array_material.state, caps))
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array_material.array->index_buffer,
                caps))
          {
            return false;
          }

        if (!fgfx_mvp_is_identity(cmd->u.draw_vertex_array_material.mvp) &&
            !caps->mvp_matrix)
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array_material.state, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams || !caps->transform_3d ||
            !caps->camera_3d || !caps->mvp_matrix ||
            cmd->u.draw_vertex_array_transform.array == NULL)
          {
            return false;
          }

        if (cmd->u.draw_vertex_array_transform.texture != NULL &&
            !caps->texture_resource)
          {
            return false;
          }

        if (cmd->u.draw_vertex_array_transform.transform.has_normal_matrix &&
            !caps->normal_matrix_3d)
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array_transform.array->index_buffer,
                caps))
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array_transform.state, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams || !caps->transform_3d ||
            !caps->camera_3d || !caps->mvp_matrix ||
            cmd->u.draw_vertex_array_material_transform.array == NULL ||
            !fgfx_material_supported_by_caps(
                cmd->u.draw_vertex_array_material_transform.material,
                &cmd->u.draw_vertex_array_material_transform.state, caps))
          {
            return false;
          }

        if ((cmd->u.draw_vertex_array_material_transform.material->shading ==
               FGFX_MATERIAL_SHADING_LAMBERT ||
             cmd->u.draw_vertex_array_material_transform.transform
               .has_normal_matrix) &&
            !caps->normal_matrix_3d)
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array_material_transform.array
                  ->index_buffer,
                caps))
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array_material_transform.state, caps);
    }

  return false;
}

static void fgfx_capability_rule_add_blocker(fgfx_capability_rule_t *rule,
                                             fgfx_capability_blocker_t blocker)
{
  if (rule == NULL || blocker == FGFX_CAPABILITY_BLOCKER_NONE)
    {
      return;
    }

  if (rule->primary_blocker == FGFX_CAPABILITY_BLOCKER_NONE)
    {
      rule->primary_blocker = blocker;
    }
  rule->blocker_mask |= 1u << (uint32_t)blocker;
}

static bool fgfx_capability_state_command_encodable(
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_PUSH_STATE:
      case FGFX_CMD_POP_STATE:
      case FGFX_CMD_RESET_TRANSFORM:
        return true;
      case FGFX_CMD_CLIP_RECT:
        return caps->clip;
      case FGFX_CMD_SET_TRANSFORM:
      case FGFX_CMD_CONCAT_TRANSFORM:
        return fgfx_transform2d_is_identity(cmd->u.transform.transform) ||
               caps->transform_2d;
      case FGFX_CMD_SET_OPACITY:
        return cmd->u.set_opacity.opacity == 255u || caps->opacity;
      case FGFX_CMD_BEGIN_LAYER:
      case FGFX_CMD_END_LAYER:
        return caps->layer;
      default:
        return false;
    }
}

static bool fgfx_command_is_3d_draw(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES:
      case FGFX_CMD_DRAW_MESH:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
      case FGFX_CMD_DRAW_MESH_MATERIAL:
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return true;
      default:
        return false;
    }
}

static void fgfx_capability_rule_add_2d_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  bool missing_op = false;

  if (!caps->profile_2d)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_PROFILE_DISABLED);
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_CLEAR:
        missing_op = !caps->clear;
        break;
      case FGFX_CMD_FILL_RECT:
        missing_op = !caps->fill_rect;
        break;
      case FGFX_CMD_STROKE_RECT:
        missing_op = !caps->stroke_rect;
        break;
      case FGFX_CMD_STROKE_RECT_STYLED:
        missing_op = !caps->stroke_rect || !caps->stroke_style ||
                     (fgfx_stroke_style_has_dash(
                        &cmd->u.stroke_rect_styled.style) &&
                      !caps->dash_stroke);
        break;
      case FGFX_CMD_FILL_ROUNDED_RECT:
      case FGFX_CMD_STROKE_ROUNDED_RECT:
        missing_op = !caps->rounded_rect;
        break;
      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        missing_op = !caps->rounded_rect || !caps->corner_radii;
        break;
      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        missing_op = !caps->rounded_rect || !caps->corner_radii ||
                     !caps->stroke_style ||
                     (fgfx_stroke_style_has_dash(
                        &cmd->u.stroke_rounded_rect_radii.style) &&
                      !caps->dash_stroke);
        break;
      case FGFX_CMD_FILL_ELLIPSE:
      case FGFX_CMD_STROKE_ELLIPSE:
        missing_op = !caps->ellipse;
        break;
      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        missing_op = !caps->ellipse || !caps->stroke_style ||
                     (fgfx_stroke_style_has_dash(
                        &cmd->u.stroke_ellipse_styled.style) &&
                      !caps->dash_stroke);
        break;
      case FGFX_CMD_LINE:
        missing_op = !caps->line;
        break;
      case FGFX_CMD_LINE_STYLED:
        missing_op = !caps->line || !caps->stroke_style ||
                     (fgfx_stroke_style_has_dash(&cmd->u.line_styled.style) &&
                      !caps->dash_stroke);
        break;
      case FGFX_CMD_BLIT:
        missing_op = !caps->blit ||
                     ((cmd->u.blit.src_rect.w != cmd->u.blit.dst_rect.w ||
                       cmd->u.blit.src_rect.h != cmd->u.blit.dst_rect.h) &&
                      !caps->blit_scale) ||
                     (cmd->u.blit.filter == FGFX_FILTER_NEAREST ?
                        !caps->filter_nearest : !caps->filter_bilinear);
        break;
      case FGFX_CMD_BLIT_AFFINE:
        missing_op = !caps->blit || !caps->blit_affine ||
                     (cmd->u.blit_affine.filter == FGFX_FILTER_NEAREST ?
                        !caps->filter_nearest : !caps->filter_bilinear);
        break;
      case FGFX_CMD_GRADIENT_RECT:
        missing_op = !caps->gradient;
        break;
      case FGFX_CMD_MASK_BLEND:
        missing_op = !caps->mask;
        break;
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        missing_op = !caps->path;
        break;
      case FGFX_CMD_STROKE_PATH_STYLED:
        missing_op = !caps->path || !caps->stroke_style ||
                     (fgfx_stroke_style_has_dash(
                        &cmd->u.stroke_path_styled.style) &&
                      !caps->dash_stroke);
        break;
      default:
        break;
    }

  if (missing_op)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_OP_UNSUPPORTED);
    }
}

static void fgfx_capability_rule_add_3d_state_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps)
{
  if (state == NULL)
    {
      return;
    }

  if ((!fgfx_viewport_state_is_default(state) && !caps->viewport_3d) ||
      (state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_CANONICAL &&
       !caps->depth_clip_mode_3d) ||
      (!fgfx_sampler_is_default(&state->sampler) &&
       !caps->sampler_state_3d) ||
      ((state->stencil.enabled || state->depth_write ||
        state->depth_func != FGFX_DEPTH_ALWAYS) && !caps->depth_stencil))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
    }
}

static void fgfx_capability_rule_add_material_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_material_t *material,
                                      const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps)
{
  if (material == NULL)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
      return;
    }

  if (!caps->material_resource ||
      (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
       !caps->material_solid_color) ||
      ((material->mode == FGFX_MATERIAL_TEXTURED ||
        material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
       (!caps->texture_resource || !caps->material_textured)) ||
      (!fgfx_sampler_is_default(&material->sampler) &&
       !caps->sampler_state_3d) ||
      !fgfx_material_lighting_supported_by_caps(material, state, caps))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_MATERIAL_UNSUPPORTED);
    }
}

static void fgfx_capability_rule_add_vertex_array_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_vertex_array_t *array,
                                      const fgfx_caps_t *caps)
{
  if (array == NULL)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
      return;
    }

  if (!caps->vertex_layout || !caps->vertex_streams ||
      array->stream_count > caps->max_vertex_streams ||
      array->attribute_count > caps->max_vertex_attributes ||
      !fgfx_index_buffer_supported_by_caps(array->index_buffer, caps))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_VERTEX_LAYOUT_UNSUPPORTED);
    }
}

static void fgfx_capability_rule_add_3d_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (!caps->profile_3d)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_PROFILE_DISABLED);
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES:
        if (cmd->u.draw_vertices.texture != NULL && !caps->texture_resource)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        if (!fgfx_mvp_is_identity(cmd->u.draw_vertices.mvp) &&
            !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertices.state, caps);
        break;
      case FGFX_CMD_DRAW_MESH:
        if (cmd->u.draw_mesh.mesh == NULL)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
          }
        if (!caps->mesh_resource ||
            (cmd->u.draw_mesh.mesh != NULL &&
             !fgfx_index_buffer_supported_by_caps(
               cmd->u.draw_mesh.mesh->index_buffer, caps)) ||
            (cmd->u.draw_mesh.texture != NULL && !caps->texture_resource))
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        if (!fgfx_mvp_is_identity(cmd->u.draw_mesh.mvp) && !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_mesh.state, caps);
        break;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        fgfx_capability_rule_add_material_blockers(
            rule, cmd->u.draw_vertices_material.material,
            &cmd->u.draw_vertices_material.state, caps);
        if (!fgfx_mvp_is_identity(cmd->u.draw_vertices_material.mvp) &&
            !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertices_material.state, caps);
        break;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        if (cmd->u.draw_mesh_material.mesh == NULL)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
          }
        if (!caps->mesh_resource ||
            (cmd->u.draw_mesh_material.mesh != NULL &&
             !fgfx_index_buffer_supported_by_caps(
               cmd->u.draw_mesh_material.mesh->index_buffer, caps)))
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        fgfx_capability_rule_add_material_blockers(
            rule, cmd->u.draw_mesh_material.material,
            &cmd->u.draw_mesh_material.state, caps);
        if (!fgfx_mvp_is_identity(cmd->u.draw_mesh_material.mvp) &&
            !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_mesh_material.state, caps);
        break;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        if (!caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        if ((cmd->kind == FGFX_CMD_DRAW_VERTICES_TRANSFORM &&
             cmd->u.draw_vertices_transform.transform.has_normal_matrix) ||
            (cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM &&
             cmd->u.draw_mesh_transform.transform.has_normal_matrix) ||
            (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM &&
             (cmd->u.draw_vertices_material_transform.transform
                .has_normal_matrix ||
              (cmd->u.draw_vertices_material_transform.material != NULL &&
               cmd->u.draw_vertices_material_transform.material->shading ==
                 FGFX_MATERIAL_SHADING_LAMBERT))) ||
            (cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM &&
             (cmd->u.draw_mesh_material_transform.transform
                .has_normal_matrix ||
              (cmd->u.draw_mesh_material_transform.material != NULL &&
               cmd->u.draw_mesh_material_transform.material->shading ==
                 FGFX_MATERIAL_SHADING_LAMBERT))))
          {
            if (!caps->normal_matrix_3d)
              {
                fgfx_capability_rule_add_blocker(
                    rule,
                    FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
              }
          }
        if ((cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM &&
             cmd->u.draw_mesh_transform.mesh == NULL) ||
            (cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM &&
             cmd->u.draw_mesh_material_transform.mesh == NULL))
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
          }
        if ((cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM ||
             cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM) &&
            !caps->mesh_resource)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        if (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM)
          {
            fgfx_capability_rule_add_material_blockers(
                rule, cmd->u.draw_vertices_material_transform.material,
                &cmd->u.draw_vertices_material_transform.state, caps);
            fgfx_capability_rule_add_3d_state_blockers(
                rule, &cmd->u.draw_vertices_material_transform.state, caps);
          }
        else if (cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM)
          {
            fgfx_capability_rule_add_material_blockers(
                rule, cmd->u.draw_mesh_material_transform.material,
                &cmd->u.draw_mesh_material_transform.state, caps);
            fgfx_capability_rule_add_3d_state_blockers(
                rule, &cmd->u.draw_mesh_material_transform.state, caps);
          }
        else if (cmd->kind == FGFX_CMD_DRAW_VERTICES_TRANSFORM)
          {
            if (cmd->u.draw_vertices_transform.texture != NULL &&
                !caps->texture_resource)
              {
                fgfx_capability_rule_add_blocker(
                    rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
              }
            fgfx_capability_rule_add_3d_state_blockers(
                rule, &cmd->u.draw_vertices_transform.state, caps);
          }
        else
          {
            if (cmd->u.draw_mesh_transform.texture != NULL &&
                !caps->texture_resource)
              {
                fgfx_capability_rule_add_blocker(
                    rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
              }
            fgfx_capability_rule_add_3d_state_blockers(
                rule, &cmd->u.draw_mesh_transform.state, caps);
          }
        break;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        fgfx_capability_rule_add_vertex_array_blockers(
            rule, cmd->u.draw_vertex_array.array, caps);
        if (cmd->u.draw_vertex_array.texture != NULL &&
            !caps->texture_resource)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        if (!fgfx_mvp_is_identity(cmd->u.draw_vertex_array.mvp) &&
            !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertex_array.state, caps);
        break;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        fgfx_capability_rule_add_vertex_array_blockers(
            rule, cmd->u.draw_vertex_array_material.array, caps);
        fgfx_capability_rule_add_material_blockers(
            rule, cmd->u.draw_vertex_array_material.material,
            &cmd->u.draw_vertex_array_material.state, caps);
        if (!fgfx_mvp_is_identity(cmd->u.draw_vertex_array_material.mvp) &&
            !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertex_array_material.state, caps);
        break;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        fgfx_capability_rule_add_vertex_array_blockers(
            rule, cmd->u.draw_vertex_array_transform.array, caps);
        if (!caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix ||
            (cmd->u.draw_vertex_array_transform.transform.has_normal_matrix &&
             !caps->normal_matrix_3d))
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        if (cmd->u.draw_vertex_array_transform.texture != NULL &&
            !caps->texture_resource)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertex_array_transform.state, caps);
        break;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        fgfx_capability_rule_add_vertex_array_blockers(
            rule, cmd->u.draw_vertex_array_material_transform.array, caps);
        fgfx_capability_rule_add_material_blockers(
            rule, cmd->u.draw_vertex_array_material_transform.material,
            &cmd->u.draw_vertex_array_material_transform.state, caps);
        if (!caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix ||
            (((cmd->u.draw_vertex_array_material_transform.material != NULL &&
               cmd->u.draw_vertex_array_material_transform.material->shading ==
                 FGFX_MATERIAL_SHADING_LAMBERT) ||
              cmd->u.draw_vertex_array_material_transform.transform
                .has_normal_matrix) && !caps->normal_matrix_3d))
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertex_array_material_transform.state, caps);
        break;
      default:
        break;
    }
}

void fgfx_capability_rule_evaluate_command(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps,
                                      const fgfx_caps_t *soft_caps,
                                      const fgfx_planner_state_t *state,
                                      const fgfx_surface_t *target)
{
  bool supported;

  if (rule == NULL)
    {
      return;
    }

  rule->native_supported = false;
  rule->soft_supported = false;
  rule->state_command = fgfx_cmd_is_state(cmd);
  rule->primary_blocker = FGFX_CAPABILITY_BLOCKER_NONE;
  rule->blocker_mask = 0u;

  if (cmd == NULL || caps == NULL)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
      return;
    }

  if (rule->state_command)
    {
      rule->native_supported =
        fgfx_capability_state_command_encodable(cmd, caps);
      rule->soft_supported =
        soft_caps == NULL ||
        fgfx_capability_state_command_encodable(cmd, soft_caps);
      if (!rule->native_supported)
        {
          fgfx_capability_rule_add_blocker(
              rule, FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
        }
      return;
    }

  supported = fgfx_command_supported_by_caps_state(cmd, caps, state, target);
  rule->native_supported = supported;
  rule->soft_supported = soft_caps == NULL ? false :
      fgfx_command_supported_by_caps_state(cmd, soft_caps, state, target);
  if (supported)
    {
      return;
    }

  if (!fgfx_command_source_formats_supported_by_caps(cmd, caps))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_SOURCE_FORMAT_UNSUPPORTED);
    }
  if (target != NULL &&
      !fgfx_caps_support_format(caps->surface_formats, target->format))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_TARGET_FORMAT_UNSUPPORTED);
    }
  if (!fgfx_caps_support_blend(caps, fgfx_command_blend(cmd)))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_BLEND_MODE_UNSUPPORTED);
    }
  if (state != NULL && state->layer_depth > 0 && !caps->layer)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
    }
  if (state != NULL && cmd->kind != FGFX_CMD_CLEAR)
    {
      bool needs_clip =
        !fgfx_rect_equal(state->state.clip, fgfx_target_bounds(target));
      if (needs_clip && !caps->clip)
        {
          fgfx_capability_rule_add_blocker(
              rule, FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
        }
      if (fgfx_command_is_2d_draw(cmd))
        {
          if (!fgfx_transform2d_is_identity(state->state.transform) &&
              !caps->transform_2d)
            {
              fgfx_capability_rule_add_blocker(
                  rule, FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
            }
          if (state->state.opacity != 255u && !caps->opacity)
            {
              fgfx_capability_rule_add_blocker(
                  rule, FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
            }
        }
    }

  if (fgfx_command_is_2d_draw(cmd) || cmd->kind == FGFX_CMD_CLEAR)
    {
      fgfx_capability_rule_add_2d_blockers(rule, cmd, caps);
    }
  else if (fgfx_command_is_3d_draw(cmd))
    {
      fgfx_capability_rule_add_3d_blockers(rule, cmd, caps);
    }

  if (rule->blocker_mask == 0u)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_OP_UNSUPPORTED);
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
      if (!fgfx_transform2d_is_identity(state->state.transform) &&
          !caps->transform_2d)
        {
          return false;
        }

      if (state->state.opacity != 255 && !caps->opacity)
        {
          return false;
        }
    }

  return true;
}

static bool fgfx_barrier_has_op(const fgfx_barrier_plan_t *plan,
                                fgfx_barrier_op_t op)
{
  size_t i;

  if (plan == NULL)
    {
      return false;
    }

  for (i = 0; i < plan->count; i++)
    {
      if (plan->ops[i] == op)
        {
          return true;
        }
    }

  return false;
}

fgfx_status_t fgfx_default_estimate(const fgfx_display_list_t *list,
                                           const fgfx_surface_t *target,
                                           const fgfx_frame_plan_t *plan,
                                           fgfx_cost_t *cost)
{
  uint64_t dirty_area;
  uint64_t bytes_per_pixel;

  if (list == NULL || target == NULL || plan == NULL || cost == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(cost, 0, sizeof(*cost));
  dirty_area = fgfx_region_area(plan->dirty);
  bytes_per_pixel = target->format == FGFX_FORMAT_RGB565 ? 2u :
                    target->format == FGFX_FORMAT_A8 ? 1u : 4u;

  cost->cpu_cycles = (uint64_t)list->count * 120u + dirty_area * 12u +
                     (uint64_t)plan->barriers->count * 80u;
  cost->bus_bytes_read = dirty_area * bytes_per_pixel;
  cost->bus_bytes_written = dirty_area * bytes_per_pixel;
  cost->submit_count = plan->stats.submit_count;
  cost->barrier_count = (uint32_t)plan->barriers->count;
  cost->command_bytes = (uint32_t)list->count * 32u;

  if (fgfx_barrier_has_op(plan->barriers, FGFX_BARRIER_FLUSH_CPU))
    {
      cost->cache_flush_bytes = (uint32_t)(dirty_area * bytes_per_pixel);
    }

  if (fgfx_barrier_has_op(plan->barriers, FGFX_BARRIER_INVALIDATE_CPU))
    {
      cost->cache_invalidate_bytes = (uint32_t)(dirty_area * bytes_per_pixel);
    }

  return FGFX_OK;
}

static fgfx_render_pass_kind_t
fgfx_pass_kind_from_outcome(fgfx_plan_outcome_t outcome)
{
  if (outcome == FGFX_PLAN_OUTCOME_NATIVE_HARDWARE)
    {
      return FGFX_RENDER_PASS_NATIVE;
    }

  if (outcome == FGFX_PLAN_OUTCOME_UNSUPPORTED)
    {
      return FGFX_RENDER_PASS_UNSUPPORTED;
    }

  return FGFX_RENDER_PASS_SOFTWARE;
}

static fgfx_fallback_kind_t
fgfx_fallback_kind_from_outcome(fgfx_plan_outcome_t outcome)
{
  return outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK ?
         FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE : FGFX_FALLBACK_NONE;
}

static bool fgfx_command_has_bounded_fallback(const fgfx_command_t *cmd,
                                              fgfx_rect_t bounds)
{
  if (cmd == NULL || fgfx_rect_is_empty(bounds))
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_MASK_BLEND:
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
        return true;

      case FGFX_CMD_BLIT_AFFINE:
        return cmd->u.blit_affine.blend == FGFX_BLEND_SRC_OVER ||
               cmd->u.blit_affine.blend == FGFX_BLEND_ADD;

      case FGFX_CMD_DRAW_VERTICES:
      case FGFX_CMD_DRAW_MESH:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return false;

      default:
        return false;
    }
}

static bool fgfx_bounded_fallback_uses_non_default_state(
                                             const fgfx_command_t *cmd,
                                             fgfx_rect_t bounds,
                                             const fgfx_planner_state_t *state,
                                             const fgfx_surface_t *target)
{
  if (cmd == NULL || state == NULL || target == NULL ||
      !fgfx_command_has_bounded_fallback(cmd, bounds))
    {
      return false;
    }

  return !fgfx_rect_equal(state->state.clip, fgfx_target_bounds(target)) ||
         !fgfx_transform2d_is_identity(state->state.transform) ||
         state->state.opacity != 255;
}

static fgfx_fallback_kind_t
fgfx_classify_fallback(const fgfx_command_t *cmd,
                       const fgfx_caps_t *caps,
                       fgfx_plan_outcome_t outcome,
                       fgfx_rect_t bounds,
                       const fgfx_planner_state_t *state,
                       const fgfx_surface_t *target)
{
  if (outcome != FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK)
    {
      return FGFX_FALLBACK_NONE;
    }

  if (cmd == NULL || caps == NULL || target == NULL)
    {
      return FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
    }

  if (fgfx_bounded_fallback_uses_non_default_state(cmd, bounds, state,
                                                   target))
    {
      return FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
    }

  if (!fgfx_caps_support_format(caps->surface_formats, target->format) ||
      !fgfx_caps_support_format(caps->texture_formats, target->format) ||
      !fgfx_caps_support_blend(caps, fgfx_command_blend(cmd)))
    {
      return FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
    }

  if (caps != NULL && caps->profile_2d && caps->blit &&
      caps->filter_nearest &&
      fgfx_command_has_bounded_fallback(cmd, bounds))
    {
      return FGFX_FALLBACK_INDEPENDENT_PRERENDER;
    }

  return FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE;
}

static uint32_t fgfx_pass_access(fgfx_render_pass_kind_t kind)
{
  if (kind == FGFX_RENDER_PASS_NATIVE)
    {
      return FGFX_SURFACE_GPU_WRITE;
    }

  if (kind == FGFX_RENDER_PASS_SOFTWARE)
    {
      return FGFX_SURFACE_CPU_WRITE;
    }

  return 0;
}

static fgfx_plan_outcome_t
fgfx_classify_command(const fgfx_command_t *cmd,
                      const fgfx_caps_t *caps,
                      const fgfx_caps_t *soft_caps,
                      fgfx_plan_backend_t backend_kind,
                      const fgfx_planner_state_t *state,
                      const fgfx_surface_t *target)
{
  bool backend_supported =
    fgfx_command_supported_by_caps_state(cmd, caps, state, target);
  bool soft_supported =
    fgfx_command_supported_by_caps_state(cmd, soft_caps, state, target);

  if (backend_supported && backend_kind == FGFX_PLAN_BACKEND_NATIVE)
    {
      return FGFX_PLAN_OUTCOME_NATIVE_HARDWARE;
    }

  if (backend_supported && backend_kind == FGFX_PLAN_BACKEND_SOFT)
    {
      return FGFX_PLAN_OUTCOME_SOFTWARE_OP;
    }

  if (!backend_supported && soft_supported)
    {
      return FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK;
    }

  return FGFX_PLAN_OUTCOME_UNSUPPORTED;
}

static fgfx_cost_t fgfx_estimate_pass_cost(fgfx_plan_outcome_t outcome,
                                           uint32_t op_count,
                                           fgfx_rect_t bounds,
                                           const fgfx_surface_t *target,
                                           uint32_t barrier_count,
                                           fgfx_fallback_kind_t fallback)
{
  fgfx_cost_t cost;
  uint64_t area;
  uint64_t bytes;

  memset(&cost, 0, sizeof(cost));
  area = fgfx_rect_area(bounds);
  bytes = area * (uint64_t)fgfx_surface_bytes_per_pixel(target);

  cost.bus_bytes_read = bytes;
  cost.bus_bytes_written = bytes;
  cost.barrier_count = barrier_count;
  cost.command_bytes = op_count * 32u;
  if (fallback == FGFX_FALLBACK_INDEPENDENT_PRERENDER)
    {
      cost.temporary_bytes = (uint32_t)bytes;
    }

  if (outcome == FGFX_PLAN_OUTCOME_NATIVE_HARDWARE)
    {
      cost.cpu_cycles = (uint64_t)op_count * 24u;
      cost.gpu_cycles = (uint64_t)op_count * 96u + area * 4u;
      cost.submit_count = op_count == 0 ? 0u : 1u;
    }
  else if (outcome == FGFX_PLAN_OUTCOME_UNSUPPORTED)
    {
      cost.quality_loss = 1;
    }
  else
    {
      cost.cpu_cycles = (uint64_t)op_count * 96u + area * 10u +
                         (uint64_t)barrier_count * 64u;
    }

  return cost;
}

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

static void fgfx_render_pass_plan_conservative(fgfx_render_pass_plan_t *plan,
                                               const fgfx_display_list_t *list,
                                               const fgfx_surface_t *target,
                                               const fgfx_region_t *dirty,
                                               uint32_t barrier_count,
                                               fgfx_plan_outcome_t outcome)
{
  fgfx_rect_t bounds;

  if (plan == NULL)
    {
      return;
    }

  plan->overflow = true;
  if (plan->passes == NULL || plan->capacity == 0)
    {
      plan->count = 0;
      return;
    }

  bounds = fgfx_region_bounds(dirty);
  if (fgfx_rect_is_empty(bounds))
    {
      bounds = fgfx_target_bounds(target);
    }

  memset(&plan->passes[0], 0, sizeof(plan->passes[0]));
  plan->passes[0].kind = fgfx_pass_kind_from_outcome(outcome);
  plan->passes[0].outcome = outcome;
  plan->passes[0].first_op = 0;
  plan->passes[0].op_count = list == NULL ? 0u : (uint32_t)list->count;
  plan->passes[0].bounds = bounds;
  plan->passes[0].barrier_first = 0;
  plan->passes[0].barrier_count = barrier_count;
  plan->passes[0].fallback = outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK ?
                              FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE :
                              fgfx_fallback_kind_from_outcome(outcome);
  plan->passes[0].cost = fgfx_estimate_pass_cost(outcome,
                                                 plan->passes[0].op_count,
                                                 bounds,
                                                 target,
                                                 barrier_count,
                                                 plan->passes[0].fallback);
  plan->count = 1;
}

static fgfx_status_t fgfx_render_pass_plan_append(
                                  fgfx_render_pass_plan_t *plan,
                                  const fgfx_render_pass_t *pass,
                                  const fgfx_surface_t *target)
{
  fgfx_render_pass_t *last;

  if (plan == NULL || pass == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (plan->overflow)
    {
      return FGFX_OK;
    }

  if (plan->count > 0)
    {
      last = &plan->passes[plan->count - 1];
      if (last->outcome == pass->outcome &&
          last->fallback == pass->fallback &&
          last->first_op + last->op_count == pass->first_op)
        {
          last->op_count += pass->op_count;
          last->bounds = fgfx_rect_union(last->bounds, pass->bounds);
          last->barrier_count += pass->barrier_count;
          last->cost = fgfx_estimate_pass_cost(last->outcome,
                                               last->op_count,
                                               last->bounds,
                                               target,
                                               last->barrier_count,
                                               last->fallback);
          return FGFX_OK;
        }
    }

  if (plan->passes == NULL || plan->count >= plan->capacity)
    {
      plan->overflow = true;
      return FGFX_OK;
    }

  plan->passes[plan->count++] = *pass;
  return FGFX_OK;
}

fgfx_status_t fgfx_build_render_passes(fgfx_frame_plan_t *plan,
                                              const fgfx_display_list_t *list,
                                              const fgfx_surface_t *target,
                                              fgfx_plan_backend_t backend_kind)
{
  const fgfx_command_t *commands;
  fgfx_caps_t soft_caps;
  fgfx_surface_t planned_surface;
  fgfx_planner_state_t state;
  fgfx_planner_state_t state_stack[FGFX_STATE_STACK_MAX];
  size_t state_depth = 0;
  uint32_t current_access = 0;
  fgfx_status_t status;
  size_t i;

  if (plan == NULL || list == NULL || target == NULL ||
      plan->passes == NULL || plan->barriers == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_render_pass_plan_clear(plan->passes);
  fgfx_barrier_plan_clear(plan->barriers);

  planned_surface = *target;
  commands = (const fgfx_command_t *)list->commands;
  soft_caps = fgfx_soft_backend()->get_caps(fgfx_soft_backend());
  fgfx_planner_state_init(&state, target);

  for (i = 0; i < list->count; i++)
    {
      fgfx_plan_outcome_t outcome;
      fgfx_render_pass_kind_t kind;
      fgfx_render_pass_t pass;
      fgfx_rect_t bounds;
      uint32_t desired_access;
      uint32_t barrier_first;

      if (fgfx_cmd_is_state(&commands[i]))
        {
          if (current_access != 0)
            {
              status = fgfx_surface_commit(&planned_surface, current_access);
              if (status != FGFX_OK)
                {
                  return status;
                }

              current_access = 0;
            }

          status = fgfx_planner_state_apply(&commands[i], target, &state,
                                            state_stack, &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      outcome = fgfx_classify_command(&commands[i], &plan->caps, &soft_caps,
                                      backend_kind, &state, target);
      kind = fgfx_pass_kind_from_outcome(outcome);
      desired_access = fgfx_pass_access(kind);
      if (current_access != desired_access)
        {
          if (current_access != 0)
            {
              status = fgfx_surface_commit(&planned_surface, current_access);
              if (status != FGFX_OK)
                {
                  return status;
                }
            }

          barrier_first = (uint32_t)plan->barriers->count;
          status = fgfx_surface_prepare(&planned_surface, desired_access,
                                        plan->barriers);
          if (status != FGFX_OK)
            {
              return status;
            }

          current_access = desired_access;
        }
      else
        {
          barrier_first = (uint32_t)plan->barriers->count;
        }

      bounds = fgfx_command_dirty_bounds_state(&commands[i], target,
                                               &state);

      memset(&pass, 0, sizeof(pass));
      pass.kind = kind;
      pass.outcome = outcome;
      pass.first_op = (uint32_t)i;
      pass.op_count = 1;
      pass.bounds = bounds;
      pass.barrier_first = barrier_first;
      pass.barrier_count = (uint32_t)plan->barriers->count - barrier_first;
      pass.fallback = fgfx_classify_fallback(&commands[i], &plan->caps,
                                             outcome, bounds, &state,
                                             target);
      pass.cost = fgfx_estimate_pass_cost(outcome, pass.op_count, bounds,
                                          target, pass.barrier_count,
                                          pass.fallback);

      status = fgfx_render_pass_plan_append(plan->passes, &pass, target);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  if (current_access != 0)
    {
      status = fgfx_surface_commit(&planned_surface, current_access);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  plan->planned_surface_state = planned_surface.state;
  if (plan->passes->overflow)
    {
      fgfx_plan_outcome_t outcome = backend_kind == FGFX_PLAN_BACKEND_NATIVE ?
                                    FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK :
                                    FGFX_PLAN_OUTCOME_SOFTWARE_OP;
      fgfx_render_pass_plan_conservative(plan->passes, list, target,
                                         plan->dirty,
                                         (uint32_t)plan->barriers->count,
                                         outcome);
    }

  return FGFX_OK;
}

static fgfx_blend_t fgfx_command_blend(const fgfx_command_t *cmd)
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
