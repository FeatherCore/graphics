/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_display_list_internal.h"

#include <string.h>

static fgfx_status_t fgfx_validate_3d_state(const fgfx_3d_state_t *state)
{
  if (state == NULL)
    {
      return FGFX_OK;
    }

  if (state->viewport.w < 0 || state->viewport.h < 0 ||
      state->depth_min > state->depth_max)
    {
      return FGFX_ERR_INVALID;
    }

  if (state->sampler.filter != FGFX_FILTER_NEAREST &&
      state->sampler.filter != FGFX_FILTER_BILINEAR)
    {
      return FGFX_ERR_INVALID;
    }

  if ((state->sampler.wrap_u != FGFX_TEXTURE_WRAP_CLAMP &&
       state->sampler.wrap_u != FGFX_TEXTURE_WRAP_REPEAT) ||
      (state->sampler.wrap_v != FGFX_TEXTURE_WRAP_CLAMP &&
       state->sampler.wrap_v != FGFX_TEXTURE_WRAP_REPEAT))
    {
      return FGFX_ERR_INVALID;
    }

  if (state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_CANONICAL &&
      state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_CLAMP &&
      state->depth_clip_mode != FGFX_DEPTH_CLIP_MODE_DISABLED)
    {
      return FGFX_ERR_INVALID;
    }

  if (state->light_count > FGFX_LIGHT_MAX)
    {
      return FGFX_ERR_INVALID;
    }

  for (size_t i = 0; i < state->light_count; i++)
    {
      const fgfx_light_t *light = &state->lights[i];
      if (light->type != FGFX_LIGHT_DIRECTIONAL &&
          light->type != FGFX_LIGHT_POINT)
        {
          return FGFX_ERR_INVALID;
        }

      if (light->type == FGFX_LIGHT_POINT && light->range <= 0.0f)
        {
          return FGFX_ERR_INVALID;
        }
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_validate_primitive(fgfx_primitive_t primitive)
{
  switch (primitive)
    {
      case FGFX_PRIMITIVE_POINTS:
      case FGFX_PRIMITIVE_LINES:
      case FGFX_PRIMITIVE_TRIANGLES:
      case FGFX_PRIMITIVE_TRIANGLE_STRIP:
        return FGFX_OK;
    }

  return FGFX_ERR_INVALID;
}

static bool fgfx_surface_is_valid_texture(const fgfx_surface_t *surface)
{
  uint32_t bpp;

  if (surface == NULL || surface->pixels == NULL ||
      surface->width == 0 || surface->height == 0)
    {
      return false;
    }

  switch (surface->format)
    {
      case FGFX_FORMAT_RGBA8888:
      case FGFX_FORMAT_ARGB8888:
        bpp = 4;
        break;
      case FGFX_FORMAT_RGB565:
        bpp = 2;
        break;
      case FGFX_FORMAT_A8:
        bpp = 1;
        break;
      default:
        return false;
    }

  return surface->stride >= surface->width * bpp;
}

static fgfx_status_t fgfx_validate_texture(const fgfx_texture_t *texture)
{
  return texture != NULL && fgfx_surface_is_valid_texture(texture->surface) ?
         FGFX_OK : FGFX_ERR_INVALID;
}

static fgfx_status_t fgfx_validate_sampler(
                                      const fgfx_sampler_state_t *sampler)
{
  if (sampler == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (sampler->filter != FGFX_FILTER_NEAREST &&
      sampler->filter != FGFX_FILTER_BILINEAR)
    {
      return FGFX_ERR_INVALID;
    }

  if ((sampler->wrap_u != FGFX_TEXTURE_WRAP_CLAMP &&
       sampler->wrap_u != FGFX_TEXTURE_WRAP_REPEAT) ||
      (sampler->wrap_v != FGFX_TEXTURE_WRAP_CLAMP &&
       sampler->wrap_v != FGFX_TEXTURE_WRAP_REPEAT))
    {
      return FGFX_ERR_INVALID;
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_validate_material(
                                      const fgfx_material_t *material)
{
  if (material == NULL ||
      fgfx_validate_sampler(&material->sampler) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  switch (material->mode)
    {
      case FGFX_MATERIAL_VERTEX_COLOR:
      case FGFX_MATERIAL_SOLID_COLOR:
        break;
      case FGFX_MATERIAL_TEXTURED:
      case FGFX_MATERIAL_TEXTURED_VERTEX_COLOR:
        if (fgfx_validate_texture(material->texture) != FGFX_OK)
          {
            return FGFX_ERR_INVALID;
          }
        break;
      default:
        return FGFX_ERR_INVALID;
    }

  if (material->shading != FGFX_MATERIAL_SHADING_UNLIT &&
      material->shading != FGFX_MATERIAL_SHADING_LAMBERT)
    {
      return FGFX_ERR_INVALID;
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_validate_mesh(const fgfx_mesh_t *mesh)
{
  const fgfx_index_buffer_t *indices;
  size_t i;

  if (mesh == NULL ||
      fgfx_validate_primitive(mesh->primitive) != FGFX_OK ||
      mesh->vertex_buffer.vertices == NULL ||
      mesh->vertex_buffer.vertex_count == 0)
    {
      return FGFX_ERR_INVALID;
    }

  indices = mesh->index_buffer;
  if (indices != NULL)
    {
      if (indices->indices == NULL || indices->index_count == 0 ||
          (indices->index_type != FGFX_INDEX_U16 &&
           indices->index_type != FGFX_INDEX_U32))
        {
          return FGFX_ERR_INVALID;
        }

      if (indices->index_type == FGFX_INDEX_U16)
        {
          const uint16_t *values = (const uint16_t *)indices->indices;
          for (i = 0; i < indices->index_count; i++)
            {
              if (values[i] >= mesh->vertex_buffer.vertex_count)
                {
                  return FGFX_ERR_INVALID;
                }
            }
        }
      else
        {
          const uint32_t *values = (const uint32_t *)indices->indices;
          for (i = 0; i < indices->index_count; i++)
            {
              if (values[i] >= mesh->vertex_buffer.vertex_count)
                {
                  return FGFX_ERR_INVALID;
                }
            }
        }
    }

  return FGFX_OK;
}

static size_t fgfx_vertex_format_size(fgfx_vertex_format_t format)
{
  switch (format)
    {
      case FGFX_VERTEX_FORMAT_FLOAT2:
        return sizeof(float) * 2u;
      case FGFX_VERTEX_FORMAT_FLOAT3:
        return sizeof(float) * 3u;
      case FGFX_VERTEX_FORMAT_FLOAT4:
        return sizeof(float) * 4u;
      case FGFX_VERTEX_FORMAT_U8X4_UNORM:
        return 4u;
    }

  return 0;
}

static fgfx_status_t fgfx_validate_vertex_array(
                                      const fgfx_vertex_array_t *array)
{
  bool has_position = false;
  size_t i;

  if (array == NULL ||
      fgfx_validate_primitive(array->primitive) != FGFX_OK ||
      array->streams == NULL || array->stream_count == 0 ||
      array->stream_count > FGFX_VERTEX_STREAM_MAX ||
      array->attributes == NULL || array->attribute_count == 0 ||
      array->attribute_count > FGFX_VERTEX_ATTRIBUTE_MAX ||
      array->vertex_count == 0)
    {
      return FGFX_ERR_INVALID;
    }

  for (i = 0; i < array->stream_count; i++)
    {
      if (array->streams[i].data == NULL || array->streams[i].stride == 0)
        {
          return FGFX_ERR_INVALID;
        }
    }

  for (i = 0; i < array->attribute_count; i++)
    {
      const fgfx_vertex_attribute_desc_t *attr = &array->attributes[i];
      size_t size = fgfx_vertex_format_size(attr->format);
      const fgfx_vertex_stream_t *stream;

      if (attr->stream_index >= array->stream_count || size == 0)
        {
          return FGFX_ERR_INVALID;
        }

      switch (attr->attribute)
        {
          case FGFX_VERTEX_ATTR_POSITION:
            if (attr->format != FGFX_VERTEX_FORMAT_FLOAT2 &&
                attr->format != FGFX_VERTEX_FORMAT_FLOAT3 &&
                attr->format != FGFX_VERTEX_FORMAT_FLOAT4)
              {
                return FGFX_ERR_INVALID;
              }
            has_position = true;
            break;

          case FGFX_VERTEX_ATTR_TEXCOORD0:
            if (attr->format != FGFX_VERTEX_FORMAT_FLOAT2)
              {
                return FGFX_ERR_INVALID;
              }
            break;

          case FGFX_VERTEX_ATTR_COLOR0:
            if (attr->format != FGFX_VERTEX_FORMAT_FLOAT4 &&
                attr->format != FGFX_VERTEX_FORMAT_U8X4_UNORM)
              {
                return FGFX_ERR_INVALID;
              }
            break;

          case FGFX_VERTEX_ATTR_NORMAL:
            if (attr->format != FGFX_VERTEX_FORMAT_FLOAT3)
              {
                return FGFX_ERR_INVALID;
              }
            break;

          default:
            return FGFX_ERR_INVALID;
        }

      stream = &array->streams[attr->stream_index];
      if ((size_t)attr->offset + size > stream->stride)
        {
          return FGFX_ERR_INVALID;
        }
    }

  if (!has_position)
    {
      return FGFX_ERR_INVALID;
    }

  if (array->index_buffer != NULL)
    {
      const fgfx_index_buffer_t *indices = array->index_buffer;
      if (indices->indices == NULL || indices->index_count == 0 ||
          (indices->index_type != FGFX_INDEX_U16 &&
           indices->index_type != FGFX_INDEX_U32))
        {
          return FGFX_ERR_INVALID;
        }

      if (indices->index_type == FGFX_INDEX_U16)
        {
          const uint16_t *values = (const uint16_t *)indices->indices;
          for (i = 0; i < indices->index_count; i++)
            {
              if (values[i] >= array->vertex_count)
                {
                  return FGFX_ERR_INVALID;
                }
            }
        }
      else
        {
          const uint32_t *values = (const uint32_t *)indices->indices;
          for (i = 0; i < indices->index_count; i++)
            {
              if (values[i] >= array->vertex_count)
                {
                  return FGFX_ERR_INVALID;
                }
            }
        }
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertices(fgfx_display_list_t *list,
                                    fgfx_primitive_t primitive,
                                    const fgfx_vertex_t *vertices,
                                    size_t vertex_count,
                                    const uint32_t *indices,
                                    size_t index_count,
                                    const fgfx_surface_t *texture,
                                    const float mvp[16],
                                    fgfx_cull_t cull,
                                    fgfx_depth_func_t depth_func,
                                    bool depth_write,
                                    fgfx_blend_t blend)
{
  fgfx_3d_state_t state = fgfx_3d_state_default();

  state.cull = cull;
  state.depth_func = depth_func;
  state.depth_write = depth_write;
  state.blend = blend;

  return fgfx_dl_draw_vertices_ex(list, primitive, vertices, vertex_count,
                                  indices, index_count, texture, mvp, &state);
}

fgfx_status_t fgfx_dl_draw_vertices_ex(fgfx_display_list_t *list,
                                       fgfx_primitive_t primitive,
                                       const fgfx_vertex_t *vertices,
                                       size_t vertex_count,
                                       const uint32_t *indices,
                                       size_t index_count,
                                       const fgfx_surface_t *texture,
                                       const float mvp[16],
                                       const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (vertices == NULL || vertex_count == 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (fgfx_validate_primitive(primitive) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  if (fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTICES);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertices.primitive = primitive;
  cmd->u.draw_vertices.vertices = vertices;
  cmd->u.draw_vertices.vertex_count = vertex_count;
  cmd->u.draw_vertices.indices = indices;
  cmd->u.draw_vertices.index_count = index_count;
  cmd->u.draw_vertices.texture = texture;
  memcpy(cmd->u.draw_vertices.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_vertices.state = state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertices_transform_ex(
                                       fgfx_display_list_t *list,
                                       fgfx_primitive_t primitive,
                                       const fgfx_vertex_t *vertices,
                                       size_t vertex_count,
                                       const uint32_t *indices,
                                       size_t index_count,
                                       const fgfx_surface_t *texture,
                                       const fgfx_transform3d_t *transform,
                                       const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (vertices == NULL || vertex_count == 0 ||
      fgfx_validate_primitive(primitive) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, NULL) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTICES_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertices_transform.primitive = primitive;
  cmd->u.draw_vertices_transform.vertices = vertices;
  cmd->u.draw_vertices_transform.vertex_count = vertex_count;
  cmd->u.draw_vertices_transform.indices = indices;
  cmd->u.draw_vertices_transform.index_count = index_count;
  cmd->u.draw_vertices_transform.texture = texture;
  cmd->u.draw_vertices_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(&prepared,
                               cmd->u.draw_vertices_transform.mvp);
  cmd->u.draw_vertices_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_mesh(fgfx_display_list_t *list,
                                const fgfx_mesh_t *mesh,
                                const fgfx_surface_t *texture,
                                const float mvp[16],
                                fgfx_cull_t cull,
                                fgfx_depth_func_t depth_func,
                                bool depth_write,
                                fgfx_blend_t blend)
{
  fgfx_3d_state_t state = fgfx_3d_state_default();

  state.cull = cull;
  state.depth_func = depth_func;
  state.depth_write = depth_write;
  state.blend = blend;

  return fgfx_dl_draw_mesh_ex(list, mesh, texture, mvp, &state);
}

fgfx_status_t fgfx_dl_draw_mesh_ex(fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_surface_t *texture,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (fgfx_validate_mesh(mesh) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_MESH);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_mesh.mesh = mesh;
  cmd->u.draw_mesh.texture = texture;
  memcpy(cmd->u.draw_mesh.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_mesh.state = state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_mesh_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_surface_t *texture,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (fgfx_validate_mesh(mesh) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, NULL) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_MESH_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_mesh_transform.mesh = mesh;
  cmd->u.draw_mesh_transform.texture = texture;
  cmd->u.draw_mesh_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(&prepared, cmd->u.draw_mesh_transform.mvp);
  cmd->u.draw_mesh_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertices_material(
                                   fgfx_display_list_t *list,
                                   fgfx_primitive_t primitive,
                                   const fgfx_vertex_t *vertices,
                                   size_t vertex_count,
                                   const uint32_t *indices,
                                   size_t index_count,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   fgfx_cull_t cull,
                                   fgfx_depth_func_t depth_func,
                                   bool depth_write,
                                   fgfx_blend_t blend)
{
  fgfx_3d_state_t state = fgfx_3d_state_default();

  state.cull = cull;
  state.depth_func = depth_func;
  state.depth_write = depth_write;
  state.blend = blend;

  return fgfx_dl_draw_vertices_material_ex(list, primitive, vertices,
                                           vertex_count, indices,
                                           index_count, material, mvp,
                                           &state);
}

fgfx_status_t fgfx_dl_draw_vertices_material_ex(
                                   fgfx_display_list_t *list,
                                   fgfx_primitive_t primitive,
                                   const fgfx_vertex_t *vertices,
                                   size_t vertex_count,
                                   const uint32_t *indices,
                                   size_t index_count,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (vertices == NULL || vertex_count == 0 ||
      fgfx_validate_primitive(primitive) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTICES_MATERIAL);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertices_material.primitive = primitive;
  cmd->u.draw_vertices_material.vertices = vertices;
  cmd->u.draw_vertices_material.vertex_count = vertex_count;
  cmd->u.draw_vertices_material.indices = indices;
  cmd->u.draw_vertices_material.index_count = index_count;
  cmd->u.draw_vertices_material.material = material;
  memcpy(cmd->u.draw_vertices_material.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_vertices_material.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertices_material_transform_ex(
                                   fgfx_display_list_t *list,
                                   fgfx_primitive_t primitive,
                                   const fgfx_vertex_t *vertices,
                                   size_t vertex_count,
                                   const uint32_t *indices,
                                   size_t index_count,
                                   const fgfx_material_t *material,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (vertices == NULL || vertex_count == 0 ||
      fgfx_validate_primitive(primitive) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, material) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertices_material_transform.primitive = primitive;
  cmd->u.draw_vertices_material_transform.vertices = vertices;
  cmd->u.draw_vertices_material_transform.vertex_count = vertex_count;
  cmd->u.draw_vertices_material_transform.indices = indices;
  cmd->u.draw_vertices_material_transform.index_count = index_count;
  cmd->u.draw_vertices_material_transform.material = material;
  cmd->u.draw_vertices_material_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(
      &prepared, cmd->u.draw_vertices_material_transform.mvp);
  cmd->u.draw_vertices_material_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_mesh_material(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   fgfx_cull_t cull,
                                   fgfx_depth_func_t depth_func,
                                   bool depth_write,
                                   fgfx_blend_t blend)
{
  fgfx_3d_state_t state = fgfx_3d_state_default();

  state.cull = cull;
  state.depth_func = depth_func;
  state.depth_write = depth_write;
  state.blend = blend;

  return fgfx_dl_draw_mesh_material_ex(list, mesh, material, mvp, &state);
}

fgfx_status_t fgfx_dl_draw_mesh_material_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (fgfx_validate_mesh(mesh) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_MESH_MATERIAL);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_mesh_material.mesh = mesh;
  cmd->u.draw_mesh_material.material = material;
  memcpy(cmd->u.draw_mesh_material.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_mesh_material.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_mesh_material_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_mesh_t *mesh,
                                   const fgfx_material_t *material,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (fgfx_validate_mesh(mesh) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, material) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_mesh_material_transform.mesh = mesh;
  cmd->u.draw_mesh_material_transform.material = material;
  cmd->u.draw_mesh_material_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(
      &prepared, cmd->u.draw_mesh_material_transform.mvp);
  cmd->u.draw_mesh_material_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertex_array_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_surface_t *texture,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (fgfx_validate_vertex_array(array) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTEX_ARRAY);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertex_array.array = array;
  cmd->u.draw_vertex_array.texture = texture;
  memcpy(cmd->u.draw_vertex_array.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_vertex_array.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertex_array_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_surface_t *texture,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (fgfx_validate_vertex_array(array) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, NULL) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertex_array_transform.array = array;
  cmd->u.draw_vertex_array_transform.texture = texture;
  cmd->u.draw_vertex_array_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(&prepared,
                               cmd->u.draw_vertex_array_transform.mvp);
  cmd->u.draw_vertex_array_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertex_array_material_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_material_t *material,
                                   const float mvp[16],
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  static const float identity[16] =
  {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
  };

  if (fgfx_validate_vertex_array(array) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertex_array_material.array = array;
  cmd->u.draw_vertex_array_material.material = material;
  memcpy(cmd->u.draw_vertex_array_material.mvp, mvp == NULL ? identity : mvp,
         sizeof(identity));
  cmd->u.draw_vertex_array_material.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_draw_vertex_array_material_transform_ex(
                                   fgfx_display_list_t *list,
                                   const fgfx_vertex_array_t *array,
                                   const fgfx_material_t *material,
                                   const fgfx_transform3d_t *transform,
                                   const fgfx_3d_state_t *state)
{
  fgfx_command_t *cmd;
  fgfx_transform3d_t prepared;

  if (fgfx_validate_vertex_array(array) != FGFX_OK ||
      fgfx_validate_material(material) != FGFX_OK ||
      fgfx_validate_3d_state(state) != FGFX_OK ||
      fgfx_prepare_transform_for_material(&prepared, transform, material) !=
        FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.draw_vertex_array_material_transform.array = array;
  cmd->u.draw_vertex_array_material_transform.material = material;
  cmd->u.draw_vertex_array_material_transform.transform = prepared;
  fgfx_transform3d_compose_mvp(
      &prepared, cmd->u.draw_vertex_array_material_transform.mvp);
  cmd->u.draw_vertex_array_material_transform.state =
    state == NULL ? fgfx_3d_state_default() : *state;
  return FGFX_OK;
}
