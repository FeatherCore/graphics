/*
 * FGFX source note / FGFX 源码说明:
 * Software oracle renderer; this path owns pixel-correct fallback behavior.
 * 软件 oracle 渲染器；这里负责像素正确的兜底行为。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_soft_internal.h"

fgfx_rect_t effective_viewport(const fgfx_surface_t *target,
                                      const fgfx_3d_state_t *state)
{
  fgfx_rect_t rect;

  if (state->viewport.w <= 0 || state->viewport.h <= 0)
    {
      rect = (fgfx_rect_t){0, 0, (int32_t)target->width,
                           (int32_t)target->height};
    }
  else
    {
      rect = (fgfx_rect_t){state->viewport.x, state->viewport.y,
                           state->viewport.w, state->viewport.h};
    }

  return clip_rect(rect, target);
}

fgfx_rect_t effective_3d_clip(const fgfx_surface_t *target,
                                     const soft_state_t *st,
                                     const fgfx_3d_state_t *state)
{
  fgfx_rect_t clip = effective_viewport(target, state);

  if (st != NULL)
    {
      clip = fgfx_rect_intersection(clip, st->state.clip);
    }

  return clip_rect(clip, target);
}

const fgfx_3d_state_t *draw_cmd_state(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return &cmd->u.draw_mesh.state;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return &cmd->u.draw_vertices_material.state;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return &cmd->u.draw_mesh_material.state;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return &cmd->u.draw_vertices_transform.state;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return &cmd->u.draw_mesh_transform.state;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return &cmd->u.draw_vertices_material_transform.state;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return &cmd->u.draw_mesh_material_transform.state;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return &cmd->u.draw_vertex_array.state;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return &cmd->u.draw_vertex_array_material.state;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return &cmd->u.draw_vertex_array_transform.state;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return &cmd->u.draw_vertex_array_material_transform.state;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return &cmd->u.draw_vertices.state;
    }
}

const float *draw_cmd_mvp(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.mvp;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.mvp;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.mvp;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.mvp;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.mvp;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.mvp;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.mvp;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.mvp;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.mvp;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.mvp;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.mvp;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return cmd->u.draw_vertices.mvp;
    }
}

const fgfx_transform3d_t *draw_cmd_transform(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return &cmd->u.draw_vertices_transform.transform;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return &cmd->u.draw_mesh_transform.transform;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return &cmd->u.draw_vertices_material_transform.transform;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return &cmd->u.draw_mesh_material_transform.transform;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return &cmd->u.draw_vertex_array_transform.transform;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return &cmd->u.draw_vertex_array_material_transform.transform;
      default:
        return NULL;
    }
}

fgfx_primitive_t draw_cmd_primitive(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.mesh->primitive;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.primitive;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.mesh->primitive;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.primitive;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.mesh->primitive;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.primitive;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.mesh->primitive;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.array->primitive;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.array->primitive;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.array->primitive;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.array->primitive;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return cmd->u.draw_vertices.primitive;
    }
}

const fgfx_vertex_t *draw_cmd_vertices(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.mesh->vertex_buffer.vertices;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.vertices;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.mesh->vertex_buffer.vertices;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.vertices;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.mesh->vertex_buffer.vertices;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.vertices;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.mesh->vertex_buffer.vertices;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return cmd->u.draw_vertices.vertices;
    }
}

size_t draw_cmd_vertex_count(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.mesh->vertex_buffer.vertex_count;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.vertex_count;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.mesh->vertex_buffer.vertex_count;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.vertex_count;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.mesh->vertex_buffer.vertex_count;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.vertex_count;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.mesh->vertex_buffer.vertex_count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.array->vertex_count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.array->vertex_count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.array->vertex_count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.array->vertex_count;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return cmd->u.draw_vertices.vertex_count;
    }
}

const fgfx_vertex_array_t *draw_cmd_vertex_array(
                                      const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.array;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.array;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.array;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.array;
      default:
        return NULL;
    }
}

float read_float_unaligned(const uint8_t *src)
{
  float value;
  memcpy(&value, src, sizeof(value));
  return value;
}

uint8_t float_unorm_to_u8(float value)
{
  if (value <= 0.0f)
    {
      return 0;
    }
  if (value >= 1.0f)
    {
      return 255;
    }

  return clamp_u8((int)lrintf(value * 255.0f));
}

bool decode_vertex_array_vertex(const fgfx_vertex_array_t *array,
                                       uint32_t index,
                                       fgfx_vertex_t *out)
{
  size_t i;

  if (array == NULL || out == NULL || index >= array->vertex_count)
    {
      return false;
    }

  *out = (fgfx_vertex_t){0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                         {255, 255, 255, 255}, 0.0f, 0.0f, 1.0f};

  for (i = 0; i < array->attribute_count; i++)
    {
      const fgfx_vertex_attribute_desc_t *attr = &array->attributes[i];
      const fgfx_vertex_stream_t *stream;
      const uint8_t *src;
      float f0;
      float f1;
      float f2;
      float f3;

      if (attr->stream_index >= array->stream_count)
        {
          return false;
        }

      stream = &array->streams[attr->stream_index];
      if (stream->data == NULL || stream->stride == 0)
        {
          return false;
        }

      src = (const uint8_t *)stream->data + stream->stride * index +
            attr->offset;

      switch (attr->format)
        {
          case FGFX_VERTEX_FORMAT_FLOAT2:
            f0 = read_float_unaligned(src);
            f1 = read_float_unaligned(src + sizeof(float));
            if (attr->attribute == FGFX_VERTEX_ATTR_POSITION)
              {
                out->x = f0;
                out->y = f1;
                out->z = 0.0f;
                out->w = 1.0f;
              }
            else if (attr->attribute == FGFX_VERTEX_ATTR_TEXCOORD0)
              {
                out->u = f0;
                out->v = f1;
              }
            break;

          case FGFX_VERTEX_FORMAT_FLOAT3:
            f0 = read_float_unaligned(src);
            f1 = read_float_unaligned(src + sizeof(float));
            f2 = read_float_unaligned(src + sizeof(float) * 2u);
            if (attr->attribute == FGFX_VERTEX_ATTR_POSITION)
              {
                out->x = f0;
                out->y = f1;
                out->z = f2;
                out->w = 1.0f;
              }
            else if (attr->attribute == FGFX_VERTEX_ATTR_NORMAL)
              {
                out->normal_x = f0;
                out->normal_y = f1;
                out->normal_z = f2;
              }
            break;

          case FGFX_VERTEX_FORMAT_FLOAT4:
            f0 = read_float_unaligned(src);
            f1 = read_float_unaligned(src + sizeof(float));
            f2 = read_float_unaligned(src + sizeof(float) * 2u);
            f3 = read_float_unaligned(src + sizeof(float) * 3u);
            if (attr->attribute == FGFX_VERTEX_ATTR_POSITION)
              {
                out->x = f0;
                out->y = f1;
                out->z = f2;
                out->w = f3;
              }
            else if (attr->attribute == FGFX_VERTEX_ATTR_COLOR0)
              {
                out->color = (fgfx_color_t){float_unorm_to_u8(f0),
                                            float_unorm_to_u8(f1),
                                            float_unorm_to_u8(f2),
                                            float_unorm_to_u8(f3)};
              }
            break;

          case FGFX_VERTEX_FORMAT_U8X4_UNORM:
            if (attr->attribute == FGFX_VERTEX_ATTR_COLOR0)
              {
                out->color = (fgfx_color_t){src[0], src[1], src[2],
                                            src[3]};
              }
            break;
        }
    }

  return true;
}

bool draw_cmd_vertex_at(const fgfx_command_t *cmd, uint32_t index,
                               fgfx_vertex_t *out)
{
  const fgfx_vertex_array_t *array = draw_cmd_vertex_array(cmd);
  if (array != NULL)
    {
      return decode_vertex_array_vertex(array, index, out);
    }

  if (index >= draw_cmd_vertex_count(cmd) || out == NULL)
    {
      return false;
    }

  *out = draw_cmd_vertices(cmd)[index];
  return true;
}

const fgfx_surface_t *draw_cmd_texture(const fgfx_command_t *cmd)
{
  const fgfx_material_t *material;

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_MESH:
        return cmd->u.draw_mesh.texture;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return cmd->u.draw_mesh_transform.texture;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return cmd->u.draw_vertices_transform.texture;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        material = cmd->u.draw_vertices_material.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        material = cmd->u.draw_mesh_material.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        material = cmd->u.draw_vertices_material_transform.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        material = cmd->u.draw_mesh_material_transform.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return cmd->u.draw_vertex_array_transform.texture;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        material = cmd->u.draw_vertex_array_material.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        material = cmd->u.draw_vertex_array_material_transform.material;
        return material != NULL && material->texture != NULL ?
               material->texture->surface : NULL;
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return cmd->u.draw_vertex_array.texture;
      case FGFX_CMD_DRAW_VERTICES:
      default:
        return cmd->u.draw_vertices.texture;
    }
}

const fgfx_material_t *draw_cmd_material(const fgfx_command_t *cmd)
{
  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return cmd->u.draw_vertices_material.material;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return cmd->u.draw_mesh_material.material;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertices_material_transform.material;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return cmd->u.draw_mesh_material_transform.material;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return cmd->u.draw_vertex_array_material.material;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return cmd->u.draw_vertex_array_material_transform.material;
      default:
        return NULL;
    }
}

const fgfx_sampler_state_t *draw_cmd_sampler(const fgfx_command_t *cmd)
{
  const fgfx_material_t *material = draw_cmd_material(cmd);
  return material == NULL ? &draw_cmd_state(cmd)->sampler : &material->sampler;
}

void normalize3(float *x, float *y, float *z)
{
  float len = sqrtf((*x) * (*x) + (*y) * (*y) + (*z) * (*z));
  if (len <= 0.000001f)
    {
      *x = 0.0f;
      *y = 0.0f;
      *z = 0.0f;
      return;
    }

  *x /= len;
  *y /= len;
  *z /= len;
}

fgfx_color_t vertex_light_color(const fgfx_command_t *cmd,
                                       const fgfx_vertex_t *src)
{
  const fgfx_material_t *material = draw_cmd_material(cmd);
  const fgfx_3d_state_t *state = draw_cmd_state(cmd);
  const fgfx_transform3d_t *transform = draw_cmd_transform(cmd);
  float px = src->x;
  float py = src->y;
  float pz = src->z;
  float nx;
  float ny;
  float nz;
  float r;
  float g;
  float b;
  size_t i;

  if (material == NULL || material->shading == FGFX_MATERIAL_SHADING_UNLIT)
    {
      return (fgfx_color_t){255, 255, 255, 255};
    }

  nx = src->normal_x;
  ny = src->normal_y;
  nz = src->normal_z;
  if (fabsf(nx) <= 0.000001f && fabsf(ny) <= 0.000001f &&
      fabsf(nz) <= 0.000001f)
    {
      nz = 1.0f;
    }

  if (transform != NULL)
    {
      const float *m = transform->model;
      float w = src->w == 0.0f ? 1.0f : src->w;
      float wx = m[0] * src->x + m[4] * src->y + m[8] * src->z + m[12] * w;
      float wy = m[1] * src->x + m[5] * src->y + m[9] * src->z + m[13] * w;
      float wz = m[2] * src->x + m[6] * src->y + m[10] * src->z + m[14] * w;
      float ww = m[3] * src->x + m[7] * src->y + m[11] * src->z + m[15] * w;

      if (fabsf(ww) > 0.000001f)
        {
          wx /= ww;
          wy /= ww;
          wz /= ww;
        }

      px = wx;
      py = wy;
      pz = wz;

      if (transform->has_normal_matrix)
        {
          const float *n = transform->normal_matrix;
          float tx = n[0] * nx + n[3] * ny + n[6] * nz;
          float ty = n[1] * nx + n[4] * ny + n[7] * nz;
          float tz = n[2] * nx + n[5] * ny + n[8] * nz;
          nx = tx;
          ny = ty;
          nz = tz;
        }
    }

  normalize3(&nx, &ny, &nz);

  r = (float)state->ambient_light.r / 255.0f;
  g = (float)state->ambient_light.g / 255.0f;
  b = (float)state->ambient_light.b / 255.0f;

  for (i = 0; i < state->light_count && i < FGFX_LIGHT_MAX; i++)
    {
      const fgfx_light_t *light = &state->lights[i];
      float lx = light->x;
      float ly = light->y;
      float lz = light->z;
      float attenuation = 1.0f;
      float diffuse;

      if (light->type == FGFX_LIGHT_POINT)
        {
          float dx = lx - px;
          float dy = ly - py;
          float dz = lz - pz;
          float distance = sqrtf(dx * dx + dy * dy + dz * dz);
          if (light->range <= 0.0f || distance >= light->range)
            {
              continue;
            }

          attenuation = 1.0f - distance / light->range;
          lx = dx;
          ly = dy;
          lz = dz;
        }

      normalize3(&lx, &ly, &lz);
      diffuse = nx * lx + ny * ly + nz * lz;
      if (diffuse <= 0.0f)
        {
          continue;
        }

      r += ((float)light->color.r / 255.0f) * diffuse * attenuation;
      g += ((float)light->color.g / 255.0f) * diffuse * attenuation;
      b += ((float)light->color.b / 255.0f) * diffuse * attenuation;
    }

  if (r > 1.0f)
    {
      r = 1.0f;
    }
  if (g > 1.0f)
    {
      g = 1.0f;
    }
  if (b > 1.0f)
    {
      b = 1.0f;
    }

  return (fgfx_color_t){
    clamp_u8((int)lrintf(r * 255.0f)),
    clamp_u8((int)lrintf(g * 255.0f)),
    clamp_u8((int)lrintf(b * 255.0f)),
    255
  };
}

size_t draw_cmd_index_count(const fgfx_command_t *cmd)
{
  if (cmd->kind == FGFX_CMD_DRAW_MESH)
    {
      return cmd->u.draw_mesh.mesh->index_buffer == NULL ?
             draw_cmd_vertex_count(cmd) :
             cmd->u.draw_mesh.mesh->index_buffer->index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM)
    {
      return cmd->u.draw_mesh_transform.mesh->index_buffer == NULL ?
             draw_cmd_vertex_count(cmd) :
             cmd->u.draw_mesh_transform.mesh->index_buffer->index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL)
    {
      return cmd->u.draw_mesh_material.mesh->index_buffer == NULL ?
             draw_cmd_vertex_count(cmd) :
             cmd->u.draw_mesh_material.mesh->index_buffer->index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM)
    {
      return cmd->u.draw_mesh_material_transform.mesh->index_buffer == NULL ?
             draw_cmd_vertex_count(cmd) :
             cmd->u.draw_mesh_material_transform.mesh->index_buffer->index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM)
    {
      const fgfx_vertex_array_t *array = draw_cmd_vertex_array(cmd);
      return array->index_buffer == NULL ? draw_cmd_vertex_count(cmd) :
             array->index_buffer->index_count;
    }

  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL)
    {
      return cmd->u.draw_vertices_material.indices == NULL ?
             cmd->u.draw_vertices_material.vertex_count :
             cmd->u.draw_vertices_material.index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_TRANSFORM)
    {
      return cmd->u.draw_vertices_transform.indices == NULL ?
             cmd->u.draw_vertices_transform.vertex_count :
             cmd->u.draw_vertices_transform.index_count;
    }
  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM)
    {
      return cmd->u.draw_vertices_material_transform.indices == NULL ?
             cmd->u.draw_vertices_material_transform.vertex_count :
             cmd->u.draw_vertices_material_transform.index_count;
    }

  return cmd->u.draw_vertices.indices == NULL ?
         cmd->u.draw_vertices.vertex_count : cmd->u.draw_vertices.index_count;
}

clip_vertex_t make_clip_vertex(const fgfx_command_t *cmd,
                                      const fgfx_vertex_t *src)
{
  const float *m = draw_cmd_mvp(cmd);
  float x = src->x;
  float y = src->y;
  float z = src->z;
  float w = src->w == 0.0f ? 1.0f : src->w;
  clip_vertex_t out;

  out.x = m[0] * x + m[4] * y + m[8] * z + m[12] * w;
  out.y = m[1] * x + m[5] * y + m[9] * z + m[13] * w;
  out.z = m[2] * x + m[6] * y + m[10] * z + m[14] * w;
  out.w = m[3] * x + m[7] * y + m[11] * z + m[15] * w;
  out.u = src->u;
  out.v = src->v;
  out.color = src->color;
  out.light = vertex_light_color(cmd, src);
  return out;
}

clip_vertex_t lerp_clip_vertex(clip_vertex_t a, clip_vertex_t b,
                                      float t)
{
  clip_vertex_t out;

  out.x = a.x + (b.x - a.x) * t;
  out.y = a.y + (b.y - a.y) * t;
  out.z = a.z + (b.z - a.z) * t;
  out.w = a.w + (b.w - a.w) * t;
  out.u = a.u + (b.u - a.u) * t;
  out.v = a.v + (b.v - a.v) * t;
  out.color.r = clamp_u8((int)lrintf((float)a.color.r +
                                     ((float)b.color.r -
                                      (float)a.color.r) * t));
  out.color.g = clamp_u8((int)lrintf((float)a.color.g +
                                     ((float)b.color.g -
                                      (float)a.color.g) * t));
  out.color.b = clamp_u8((int)lrintf((float)a.color.b +
                                     ((float)b.color.b -
                                      (float)a.color.b) * t));
  out.color.a = clamp_u8((int)lrintf((float)a.color.a +
                                     ((float)b.color.a -
                                      (float)a.color.a) * t));
  out.light.r = clamp_u8((int)lrintf((float)a.light.r +
                                     ((float)b.light.r -
                                      (float)a.light.r) * t));
  out.light.g = clamp_u8((int)lrintf((float)a.light.g +
                                     ((float)b.light.g -
                                      (float)a.light.g) * t));
  out.light.b = clamp_u8((int)lrintf((float)a.light.b +
                                     ((float)b.light.b -
                                      (float)a.light.b) * t));
  out.light.a = 255;
  return out;
}

float clip_plane_distance(clip_vertex_t v, clip_plane_t plane)
{
  switch (plane)
    {
      case FGFX_CLIP_PLANE_W_MIN:
        return v.w - FGFX_NEAR_CLIP_EPSILON;
      case FGFX_CLIP_PLANE_LEFT:
        return v.x + v.w;
      case FGFX_CLIP_PLANE_RIGHT:
        return v.w - v.x;
      case FGFX_CLIP_PLANE_BOTTOM:
        return v.y + v.w;
      case FGFX_CLIP_PLANE_TOP:
        return v.w - v.y;
      case FGFX_CLIP_PLANE_NEAR_Z:
        return v.z + v.w;
      case FGFX_CLIP_PLANE_FAR_Z:
      default:
        return v.w - v.z;
    }
}

bool clip_vertex_projectable(clip_vertex_t v)
{
  return v.w >= FGFX_NEAR_CLIP_EPSILON;
}

bool clip_vertex_inside_plane(clip_vertex_t v, clip_plane_t plane)
{
  if (plane == FGFX_CLIP_PLANE_W_MIN)
    {
      return clip_vertex_projectable(v);
    }

  return clip_plane_distance(v, plane) >= -FGFX_CLIP_DISTANCE_EPSILON;
}

bool clip_plane_enabled(clip_plane_t plane, fgfx_depth_clip_mode_t mode)
{
  if ((plane == FGFX_CLIP_PLANE_NEAR_Z ||
       plane == FGFX_CLIP_PLANE_FAR_Z) &&
      mode != FGFX_DEPTH_CLIP_MODE_CANONICAL)
    {
      return false;
    }

  return true;
}

bool clip_vertex_inside_frustum(clip_vertex_t v,
                                       fgfx_depth_clip_mode_t mode)
{
  int plane;

  for (plane = 0; plane < FGFX_CLIP_PLANE_COUNT; plane++)
    {
      if (!clip_plane_enabled((clip_plane_t)plane, mode))
        {
          continue;
        }

      if (!clip_vertex_inside_plane(v, (clip_plane_t)plane))
        {
          return false;
        }
    }

  return true;
}

bool project_clip_vertex(const clip_vertex_t *src,
                                const fgfx_surface_t *target,
                                const fgfx_3d_state_t *state,
                                soft_vertex_t *dst)
{
  fgfx_rect_t viewport = effective_viewport(target, state);
  float inv_w;
  float z01;

  if (!clip_vertex_projectable(*src) || viewport.w <= 0 || viewport.h <= 0)
    {
      memset(dst, 0, sizeof(*dst));
      return false;
    }

  inv_w = 1.0f / src->w;
  z01 = src->z * inv_w * 0.5f + 0.5f;
  if (state->depth_clip_mode == FGFX_DEPTH_CLIP_MODE_CLAMP)
    {
      if (z01 < 0.0f)
        {
          z01 = 0.0f;
        }
      else if (z01 > 1.0f)
        {
          z01 = 1.0f;
        }
    }

  dst->x = (float)viewport.x +
           (src->x * inv_w * 0.5f + 0.5f) * (float)(viewport.w - 1);
  dst->y = (float)viewport.y +
           (0.5f - src->y * inv_w * 0.5f) * (float)(viewport.h - 1);
  dst->z01 = z01;
  dst->z = state->depth_min + z01 * (state->depth_max - state->depth_min);
  dst->inv_w = inv_w;
  dst->u = src->u * inv_w;
  dst->v = src->v * inv_w;
  dst->color = src->color;
  dst->light = src->light;
  return true;
}

bool transform_vertex(const fgfx_command_t *cmd,
                             const fgfx_vertex_t *src,
                             const fgfx_surface_t *target,
                             soft_vertex_t *dst)
{
  const fgfx_3d_state_t *state = draw_cmd_state(cmd);
  clip_vertex_t clip = make_clip_vertex(cmd, src);
  if (!clip_vertex_inside_frustum(clip,
                                  state->depth_clip_mode))
    {
      memset(dst, 0, sizeof(*dst));
      return false;
    }

  return project_clip_vertex(&clip, target, state, dst);
}

bool clip_segment_plane(clip_vertex_t *a, clip_vertex_t *b,
                               clip_plane_t plane)
{
  bool a_in = clip_vertex_inside_plane(*a, plane);
  bool b_in = clip_vertex_inside_plane(*b, plane);
  float da;
  float db;
  float denom;
  float t;

  if (!a_in && !b_in)
    {
      return false;
    }

  if (a_in && b_in)
    {
      return true;
    }

  da = clip_plane_distance(*a, plane);
  db = clip_plane_distance(*b, plane);
  denom = da - db;
  if (denom == 0.0f)
    {
      return false;
    }

  t = da / denom;
  if (t < 0.0f)
    {
      t = 0.0f;
    }
  else if (t > 1.0f)
    {
      t = 1.0f;
    }

  if (!a_in)
    {
      *a = lerp_clip_vertex(*a, *b, t);
    }
  else
    {
      *b = lerp_clip_vertex(*a, *b, t);
    }

  return true;
}

bool clip_line_frustum(clip_vertex_t a, clip_vertex_t b,
                              fgfx_depth_clip_mode_t mode,
                              clip_vertex_t *out_a, clip_vertex_t *out_b)
{
  int plane;

  for (plane = 0; plane < FGFX_CLIP_PLANE_COUNT; plane++)
    {
      if (!clip_plane_enabled((clip_plane_t)plane, mode))
        {
          continue;
        }

      if (!clip_segment_plane(&a, &b, (clip_plane_t)plane))
        {
          return false;
        }
    }

  *out_a = a;
  *out_b = b;
  return true;
}

size_t clip_polygon_plane(const clip_vertex_t *in, size_t in_count,
                                 clip_vertex_t *out, clip_plane_t plane)
{
  size_t count = 0;
  size_t i;

  for (i = 0; i < in_count; i++)
    {
      clip_vertex_t current = in[i];
      clip_vertex_t next = in[(i + 1) % in_count];
      bool current_in = clip_vertex_inside_plane(current, plane);
      bool next_in = clip_vertex_inside_plane(next, plane);

      if (current_in && next_in)
        {
          if (count < FGFX_CLIP_POLY_MAX)
            {
              out[count++] = next;
            }
        }
      else if (current_in && !next_in)
        {
          float da = clip_plane_distance(current, plane);
          float db = clip_plane_distance(next, plane);
          float denom = da - db;
          float t = denom == 0.0f ? 0.0f : da / denom;

          if (t < 0.0f)
            {
              t = 0.0f;
            }
          else if (t > 1.0f)
            {
              t = 1.0f;
            }

          if (count < FGFX_CLIP_POLY_MAX)
            {
              out[count++] = lerp_clip_vertex(current, next, t);
            }
        }
      else if (!current_in && next_in)
        {
          float da = clip_plane_distance(current, plane);
          float db = clip_plane_distance(next, plane);
          float denom = da - db;
          float t = denom == 0.0f ? 0.0f : da / denom;

          if (t < 0.0f)
            {
              t = 0.0f;
            }
          else if (t > 1.0f)
            {
              t = 1.0f;
            }

          if (count < FGFX_CLIP_POLY_MAX)
            {
              out[count++] = lerp_clip_vertex(current, next, t);
            }

          if (count < FGFX_CLIP_POLY_MAX)
            {
              out[count++] = next;
            }
        }
    }

  return count;
}

size_t clip_triangle_frustum(const clip_vertex_t in[3],
                                    fgfx_depth_clip_mode_t mode,
                                    clip_vertex_t out[FGFX_CLIP_POLY_MAX])
{
  clip_vertex_t a[FGFX_CLIP_POLY_MAX];
  clip_vertex_t b[FGFX_CLIP_POLY_MAX];
  clip_vertex_t *src = a;
  clip_vertex_t *dst = b;
  size_t count = 3;
  int plane;
  size_t i;

  if (clip_vertex_inside_frustum(in[0], mode) &&
      clip_vertex_inside_frustum(in[1], mode) &&
      clip_vertex_inside_frustum(in[2], mode))
    {
      out[0] = in[0];
      out[1] = in[1];
      out[2] = in[2];
      return 3;
    }

  a[0] = in[0];
  a[1] = in[1];
  a[2] = in[2];

  for (plane = 0; plane < FGFX_CLIP_PLANE_COUNT; plane++)
    {
      if (!clip_plane_enabled((clip_plane_t)plane, mode))
        {
          continue;
        }

      count = clip_polygon_plane(src, count, dst, (clip_plane_t)plane);
      if (count < 3)
        {
          return 0;
        }

      {
        clip_vertex_t *tmp = src;
        src = dst;
        dst = tmp;
      }
    }

  for (i = 0; i < count; i++)
    {
      out[i] = src[i];
    }

  return count;
}

float edge(float ax, float ay, float bx, float by, float px, float py)
{
  return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

bool depth_pass(fgfx_surface_t *target, int32_t x, int32_t y,
                       float z, fgfx_depth_func_t func)
{
  float current;

  if (target->depth == NULL)
    {
      return true;
    }

  current = target->depth[(uint32_t)y * target->depth_stride + (uint32_t)x];
  switch (func)
    {
      case FGFX_DEPTH_LESS:
        return z < current;
      case FGFX_DEPTH_LEQUAL:
        return z <= current;
      case FGFX_DEPTH_EQUAL:
        return fabsf(z - current) <= 0.000001f;
      case FGFX_DEPTH_NOTEQUAL:
        return fabsf(z - current) > 0.000001f;
      case FGFX_DEPTH_GREATER:
        return z > current;
      case FGFX_DEPTH_GEQUAL:
        return z >= current;
      case FGFX_DEPTH_ALWAYS:
      default:
        return true;
    }
}

void depth_write(fgfx_surface_t *target, int32_t x, int32_t y, float z)
{
  if (target->depth != NULL)
    {
      target->depth[(uint32_t)y * target->depth_stride + (uint32_t)x] = z;
    }
}

bool compare_u8(uint8_t left, uint8_t right,
                       fgfx_compare_func_t func)
{
  switch (func)
    {
      case FGFX_COMPARE_EQUAL:
        return left == right;
      case FGFX_COMPARE_NOTEQUAL:
        return left != right;
      case FGFX_COMPARE_LESS:
        return left < right;
      case FGFX_COMPARE_LEQUAL:
        return left <= right;
      case FGFX_COMPARE_GREATER:
        return left > right;
      case FGFX_COMPARE_GEQUAL:
        return left >= right;
      case FGFX_COMPARE_ALWAYS:
      default:
        return true;
    }
}

uint8_t stencil_read(const fgfx_surface_t *target, int32_t x,
                            int32_t y)
{
  if (target->stencil == NULL)
    {
      return 0;
    }

  return target->stencil[(uint32_t)y * target->stencil_stride +
                         (uint32_t)x];
}

bool stencil_pass(const fgfx_surface_t *target, int32_t x, int32_t y,
                         const fgfx_stencil_state_t *state)
{
  uint8_t current;
  uint8_t reference;

  if (!state->enabled || target->stencil == NULL)
    {
      return true;
    }

  current = stencil_read(target, x, y) & state->read_mask;
  reference = state->reference & state->read_mask;
  return compare_u8(reference, current, state->func);
}

uint8_t stencil_apply_op(uint8_t current, uint8_t reference,
                                uint8_t write_mask, fgfx_stencil_op_t op)
{
  uint8_t value;

  switch (op)
    {
      case FGFX_STENCIL_ZERO:
        value = 0;
        break;
      case FGFX_STENCIL_REPLACE:
        value = reference;
        break;
      case FGFX_STENCIL_INCR:
        value = current == 0xff ? 0xff : (uint8_t)(current + 1);
        break;
      case FGFX_STENCIL_DECR:
        value = current == 0 ? 0 : (uint8_t)(current - 1);
        break;
      case FGFX_STENCIL_INVERT:
        value = (uint8_t)~current;
        break;
      case FGFX_STENCIL_KEEP:
      default:
        value = current;
        break;
    }

  return (uint8_t)((current & (uint8_t)~write_mask) |
                   (value & write_mask));
}

void stencil_update(fgfx_surface_t *target, int32_t x, int32_t y,
                           const fgfx_stencil_state_t *state,
                           fgfx_stencil_op_t op)
{
  uint8_t *slot;

  if (!state->enabled || target->stencil == NULL)
    {
      return;
    }

  slot = target->stencil + (uint32_t)y * target->stencil_stride +
         (uint32_t)x;
  *slot = stencil_apply_op(*slot, state->reference, state->write_mask, op);
}

static void draw_fragment_3d(fgfx_surface_t *target, int32_t x, int32_t y,
                             float z, float z01, fgfx_color_t color,
                             const fgfx_3d_state_t *state,
                             fgfx_diagnostics_t *diag)
{
  if (state->depth_clip && (z01 < 0.0f || z01 > 1.0f))
    {
      return;
    }

  if (!stencil_pass(target, x, y, &state->stencil))
    {
      stencil_update(target, x, y, &state->stencil,
                     state->stencil.fail_op);
      return;
    }

  if (!depth_pass(target, x, y, z, state->depth_func))
    {
      stencil_update(target, x, y, &state->stencil,
                     state->stencil.depth_fail_op);
      return;
    }

  write_pixel_masked(target, x, y, color, state->blend,
                     state->color_write_mask);

  if (state->depth_write)
    {
      depth_write(target, x, y, z);
    }

  stencil_update(target, x, y, &state->stencil, state->stencil.pass_op);
  diag->pixels_touched++;
}

static void draw_line_fragment_3d(fgfx_surface_t *target, fgfx_rect_t clip,
                                  int32_t x0, int32_t y0, float z0,
                                  float z01_0, int32_t x1, int32_t y1,
                                  float z1, float z01_1,
                                  fgfx_color_t color,
                                  const fgfx_3d_state_t *state,
                                  fgfx_diagnostics_t *diag)
{
  int32_t dx = x0 < x1 ? x1 - x0 : x0 - x1;
  int32_t sx = x0 < x1 ? 1 : -1;
  int32_t dy = y0 < y1 ? y0 - y1 : y1 - y0;
  int32_t sy = y0 < y1 ? 1 : -1;
  int32_t err = dx + dy;
  int32_t steps = dx > -dy ? dx : -dy;
  int32_t step = 0;

  if (steps <= 0)
    {
      steps = 1;
    }

  for (;;)
    {
      if (point_in_rect_i32(x0, y0, clip))
        {
          float t = (float)step / (float)steps;
          float z = z0 + (z1 - z0) * t;
          float z01 = z01_0 + (z01_1 - z01_0) * t;
          draw_fragment_3d(target, x0, y0, z, z01, color, state, diag);
        }

      if (x0 == x1 && y0 == y1)
        {
          break;
        }

      {
        int32_t e2 = 2 * err;
        if (e2 >= dy)
          {
            err += dy;
            x0 += sx;
          }
        if (e2 <= dx)
          {
            err += dx;
            y0 += sy;
          }
      }
      step++;
    }
}

fgfx_color_t shade_triangle(const fgfx_command_t *cmd,
                                   const soft_vertex_t v[3],
                                   float w0, float w1, float w2)
{
  float iw = v[0].inv_w * w0 + v[1].inv_w * w1 + v[2].inv_w * w2;
  float inv_iw = iw == 0.0f ? 1.0f : 1.0f / iw;
  const fgfx_material_t *material = draw_cmd_material(cmd);
  fgfx_color_t color;
  fgfx_color_t light;

  color.r = clamp_u8((int)((v[0].color.r * w0 * v[0].inv_w +
                            v[1].color.r * w1 * v[1].inv_w +
                            v[2].color.r * w2 * v[2].inv_w) * inv_iw));
  color.g = clamp_u8((int)((v[0].color.g * w0 * v[0].inv_w +
                            v[1].color.g * w1 * v[1].inv_w +
                            v[2].color.g * w2 * v[2].inv_w) * inv_iw));
  color.b = clamp_u8((int)((v[0].color.b * w0 * v[0].inv_w +
                            v[1].color.b * w1 * v[1].inv_w +
                            v[2].color.b * w2 * v[2].inv_w) * inv_iw));
  color.a = clamp_u8((int)((v[0].color.a * w0 * v[0].inv_w +
                            v[1].color.a * w1 * v[1].inv_w +
                            v[2].color.a * w2 * v[2].inv_w) * inv_iw));

  if (material != NULL &&
      (material->mode == FGFX_MATERIAL_SOLID_COLOR ||
       material->mode == FGFX_MATERIAL_TEXTURED))
    {
      color = material->base_color;
    }
  else if (material != NULL &&
           material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR)
    {
      color.r = (uint8_t)(((int)color.r * material->base_color.r + 127) /
                          255);
      color.g = (uint8_t)(((int)color.g * material->base_color.g + 127) /
                          255);
      color.b = (uint8_t)(((int)color.b * material->base_color.b + 127) /
                          255);
      color.a = (uint8_t)(((int)color.a * material->base_color.a + 127) /
                          255);
    }

  if (material != NULL && material->shading == FGFX_MATERIAL_SHADING_LAMBERT)
    {
      light.r = clamp_u8((int)((v[0].light.r * w0 * v[0].inv_w +
                                v[1].light.r * w1 * v[1].inv_w +
                                v[2].light.r * w2 * v[2].inv_w) * inv_iw));
      light.g = clamp_u8((int)((v[0].light.g * w0 * v[0].inv_w +
                                v[1].light.g * w1 * v[1].inv_w +
                                v[2].light.g * w2 * v[2].inv_w) * inv_iw));
      light.b = clamp_u8((int)((v[0].light.b * w0 * v[0].inv_w +
                                v[1].light.b * w1 * v[1].inv_w +
                                v[2].light.b * w2 * v[2].inv_w) * inv_iw));

      color.r = (uint8_t)(((int)color.r * light.r + 127) / 255);
      color.g = (uint8_t)(((int)color.g * light.g + 127) / 255);
      color.b = (uint8_t)(((int)color.b * light.b + 127) / 255);
    }

  if (valid_surface(draw_cmd_texture(cmd)))
    {
      const fgfx_surface_t *texture = draw_cmd_texture(cmd);
      float u = (v[0].u * w0 + v[1].u * w1 + v[2].u * w2) * inv_iw;
      float vv = (v[0].v * w0 + v[1].v * w1 + v[2].v * w2) * inv_iw;
      fgfx_color_t tex = sample_surface_sampler(
          texture,
          u * (texture->width - 1),
          vv * (texture->height - 1),
          draw_cmd_sampler(cmd));
      color.r = (uint8_t)(((int)color.r * tex.r + 127) / 255);
      color.g = (uint8_t)(((int)color.g * tex.g + 127) / 255);
      color.b = (uint8_t)(((int)color.b * tex.b + 127) / 255);
      color.a = (uint8_t)(((int)color.a * tex.a + 127) / 255);
    }

  return color;
}

fgfx_color_t shade_soft_vertex(const fgfx_command_t *cmd,
                                      const soft_vertex_t *v)
{
  const fgfx_material_t *material = draw_cmd_material(cmd);
  fgfx_color_t color = v->color;

  if (material != NULL &&
      (material->mode == FGFX_MATERIAL_SOLID_COLOR ||
       material->mode == FGFX_MATERIAL_TEXTURED))
    {
      color = material->base_color;
    }
  else if (material != NULL &&
           material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR)
    {
      color.r = (uint8_t)(((int)color.r * material->base_color.r + 127) /
                          255);
      color.g = (uint8_t)(((int)color.g * material->base_color.g + 127) /
                          255);
      color.b = (uint8_t)(((int)color.b * material->base_color.b + 127) /
                          255);
      color.a = (uint8_t)(((int)color.a * material->base_color.a + 127) /
                          255);
    }

  if (material != NULL && material->shading == FGFX_MATERIAL_SHADING_LAMBERT)
    {
      color.r = (uint8_t)(((int)color.r * v->light.r + 127) / 255);
      color.g = (uint8_t)(((int)color.g * v->light.g + 127) / 255);
      color.b = (uint8_t)(((int)color.b * v->light.b + 127) / 255);
    }
  return color;
}

void raster_triangle(fgfx_surface_t *target, const soft_state_t *st,
                            const fgfx_command_t *cmd,
                            const soft_vertex_t v[3],
                            fgfx_diagnostics_t *diag)
{
  float area;
  float min_xf;
  float max_xf;
  float min_yf;
  float max_yf;
  fgfx_rect_t clip;
  int32_t min_x;
  int32_t max_x;
  int32_t min_y;
  int32_t max_y;
  int32_t x;
  int32_t y;
  const fgfx_3d_state_t *state = draw_cmd_state(cmd);

  area = edge(v[0].x, v[0].y, v[1].x, v[1].y, v[2].x, v[2].y);
  if (area == 0.0f)
    {
      return;
    }

  if ((state->cull == FGFX_CULL_BACK && area < 0.0f) ||
      (state->cull == FGFX_CULL_FRONT && area > 0.0f))
    {
      return;
    }

  min_xf = fminf(v[0].x, fminf(v[1].x, v[2].x));
  max_xf = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
  min_yf = fminf(v[0].y, fminf(v[1].y, v[2].y));
  max_yf = fmaxf(v[0].y, fmaxf(v[1].y, v[2].y));

  min_x = (int32_t)floorf(min_xf);
  max_x = (int32_t)ceilf(max_xf);
  min_y = (int32_t)floorf(min_yf);
  max_y = (int32_t)ceilf(max_yf);

  clip = effective_3d_clip(target, st, state);
  if (clip.w <= 0 || clip.h <= 0)
    {
      return;
    }

  min_x = min_x < clip.x ? clip.x : min_x;
  min_y = min_y < clip.y ? clip.y : min_y;
  max_x = max_x >= clip.x + clip.w ? clip.x + clip.w - 1 : max_x;
  max_y = max_y >= clip.y + clip.h ? clip.y + clip.h - 1 : max_y;

  for (y = min_y; y <= max_y; y++)
    {
      for (x = min_x; x <= max_x; x++)
        {
          float px = (float)x + 0.5f;
          float py = (float)y + 0.5f;
          float w0 = edge(v[1].x, v[1].y, v[2].x, v[2].y, px, py) / area;
          float w1 = edge(v[2].x, v[2].y, v[0].x, v[0].y, px, py) / area;
          float w2 = edge(v[0].x, v[0].y, v[1].x, v[1].y, px, py) / area;
          float z01;
          float z;
          fgfx_color_t color;
          if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f)
            {
              continue;
            }

          z01 = v[0].z01 * w0 + v[1].z01 * w1 + v[2].z01 * w2;
          z = v[0].z * w0 + v[1].z * w1 + v[2].z * w2;
          color = shade_triangle(cmd, v, w0, w1, w2);
          draw_fragment_3d(target, x, y, z, z01, color, state, diag);
        }
    }
}

void draw_triangle(fgfx_surface_t *target, const soft_state_t *st,
                          const fgfx_command_t *cmd,
                          uint32_t i0, uint32_t i1, uint32_t i2,
                          fgfx_diagnostics_t *diag)
{
  clip_vertex_t in[3];
  clip_vertex_t clipped[FGFX_CLIP_POLY_MAX];
  fgfx_vertex_t v0;
  fgfx_vertex_t v1;
  fgfx_vertex_t v2;
  size_t vertex_count = draw_cmd_vertex_count(cmd);
  const fgfx_3d_state_t *state = draw_cmd_state(cmd);
  size_t clipped_count;
  size_t i;

  if (i0 >= vertex_count || i1 >= vertex_count || i2 >= vertex_count)
    {
      return;
    }

  if (!draw_cmd_vertex_at(cmd, i0, &v0) ||
      !draw_cmd_vertex_at(cmd, i1, &v1) ||
      !draw_cmd_vertex_at(cmd, i2, &v2))
    {
      return;
    }

  in[0] = make_clip_vertex(cmd, &v0);
  in[1] = make_clip_vertex(cmd, &v1);
  in[2] = make_clip_vertex(cmd, &v2);
  clipped_count = clip_triangle_frustum(in, state->depth_clip_mode, clipped);
  if (clipped_count < 3)
    {
      return;
    }

  for (i = 1; i + 1 < clipped_count; i++)
    {
      soft_vertex_t projected[3];

      if (!project_clip_vertex(&clipped[0], target, state, &projected[0]) ||
          !project_clip_vertex(&clipped[i], target, state, &projected[1]) ||
          !project_clip_vertex(&clipped[i + 1], target, state,
                               &projected[2]))
        {
          continue;
        }

      raster_triangle(target, st, cmd, projected, diag);
    }
}

uint32_t fetch_index(const fgfx_command_t *cmd, size_t i)
{
  if (cmd->kind == FGFX_CMD_DRAW_MESH ||
      cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL ||
      cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM ||
      cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM)
    {
      const fgfx_index_buffer_t *indices =
        cmd->kind == FGFX_CMD_DRAW_MESH ?
        cmd->u.draw_mesh.mesh->index_buffer :
        cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM ?
        cmd->u.draw_mesh_transform.mesh->index_buffer :
        cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL ?
        cmd->u.draw_mesh_material.mesh->index_buffer :
        cmd->u.draw_mesh_material_transform.mesh->index_buffer;
      if (indices != NULL)
        {
          if (indices->index_type == FGFX_INDEX_U16)
            {
              return ((const uint16_t *)indices->indices)[i];
            }

          return ((const uint32_t *)indices->indices)[i];
        }

      return (uint32_t)i;
    }

  if (cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM ||
      cmd->kind == FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM)
    {
      const fgfx_vertex_array_t *array = draw_cmd_vertex_array(cmd);
      const fgfx_index_buffer_t *indices = array->index_buffer;
      if (indices != NULL)
        {
          if (indices->index_type == FGFX_INDEX_U16)
            {
              return ((const uint16_t *)indices->indices)[i];
            }

          return ((const uint32_t *)indices->indices)[i];
        }

      return (uint32_t)i;
    }

  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL)
    {
      if (cmd->u.draw_vertices_material.indices != NULL)
        {
          return cmd->u.draw_vertices_material.indices[i];
        }

      return (uint32_t)i;
    }
  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_TRANSFORM)
    {
      if (cmd->u.draw_vertices_transform.indices != NULL)
        {
          return cmd->u.draw_vertices_transform.indices[i];
        }

      return (uint32_t)i;
    }
  if (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM)
    {
      if (cmd->u.draw_vertices_material_transform.indices != NULL)
        {
          return cmd->u.draw_vertices_material_transform.indices[i];
        }

      return (uint32_t)i;
    }

  if (cmd->u.draw_vertices.indices != NULL)
    {
      return cmd->u.draw_vertices.indices[i];
    }

  return (uint32_t)i;
}

void op_draw_vertices(fgfx_surface_t *target, const soft_state_t *st,
                             const fgfx_command_t *cmd,
                             fgfx_diagnostics_t *diag)
{
  const fgfx_3d_state_t *state = draw_cmd_state(cmd);
  size_t vertex_count = draw_cmd_vertex_count(cmd);
  size_t count = draw_cmd_index_count(cmd);
  size_t i;

  switch (draw_cmd_primitive(cmd))
    {
      case FGFX_PRIMITIVE_POINTS:
        for (i = 0; i < count; i++)
          {
            uint32_t idx = fetch_index(cmd, i);
            fgfx_vertex_t vertex;
            soft_vertex_t v;
            fgfx_rect_t clip;
            if (idx >= vertex_count)
              {
                continue;
              }

            if (!draw_cmd_vertex_at(cmd, idx, &vertex) ||
                !transform_vertex(cmd, &vertex, target, &v))
              {
                continue;
              }

            clip = effective_3d_clip(target, st, state);
            if (point_in_rect_i32((int32_t)roundf(v.x), (int32_t)roundf(v.y),
                                  clip))
              {
                draw_fragment_3d(target, (int32_t)roundf(v.x),
                                 (int32_t)roundf(v.y), v.z, v.z01,
                                 shade_soft_vertex(cmd, &v), state, diag);
              }
          }
        break;

      case FGFX_PRIMITIVE_LINES:
        for (i = 0; i + 1 < count; i += 2)
          {
            uint32_t a = fetch_index(cmd, i);
            uint32_t b = fetch_index(cmd, i + 1);
            fgfx_vertex_t vertex_a;
            fgfx_vertex_t vertex_b;
            clip_vertex_t ca;
            clip_vertex_t cb;
            clip_vertex_t clipped_a;
            clip_vertex_t clipped_b;
            soft_vertex_t va;
            soft_vertex_t vb;
            if (a >= vertex_count || b >= vertex_count)
              {
                continue;
              }

            if (!draw_cmd_vertex_at(cmd, a, &vertex_a) ||
                !draw_cmd_vertex_at(cmd, b, &vertex_b))
              {
                continue;
              }

            ca = make_clip_vertex(cmd, &vertex_a);
            cb = make_clip_vertex(cmd, &vertex_b);
            if (!clip_line_frustum(ca, cb, state->depth_clip_mode,
                                   &clipped_a, &clipped_b) ||
                !project_clip_vertex(&clipped_a, target, state, &va) ||
                !project_clip_vertex(&clipped_b, target, state, &vb))
              {
                continue;
              }

            draw_line_fragment_3d(target, effective_3d_clip(target, st, state),
                                  (int32_t)roundf(va.x),
                                  (int32_t)roundf(va.y), va.z, va.z01,
                                  (int32_t)roundf(vb.x),
                                  (int32_t)roundf(vb.y), vb.z, vb.z01,
                                  shade_soft_vertex(cmd, &va), state, diag);
          }
        break;

      case FGFX_PRIMITIVE_TRIANGLE_STRIP:
        for (i = 0; i + 2 < count; i++)
          {
            if ((i & 1u) == 0)
              {
                draw_triangle(target, st, cmd, fetch_index(cmd, i),
                              fetch_index(cmd, i + 1),
                              fetch_index(cmd, i + 2), diag);
              }
            else
              {
                draw_triangle(target, st, cmd, fetch_index(cmd, i + 1),
                              fetch_index(cmd, i),
                              fetch_index(cmd, i + 2), diag);
              }
          }
        break;

      case FGFX_PRIMITIVE_TRIANGLES:
      default:
        for (i = 0; i + 2 < count; i += 3)
          {
            draw_triangle(target, st, cmd, fetch_index(cmd, i),
                          fetch_index(cmd, i + 1),
                          fetch_index(cmd, i + 2), diag);
          }
        break;
    }
}
