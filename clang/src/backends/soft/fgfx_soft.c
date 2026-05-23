/*
 * FGFX source note / FGFX 源码说明:
 * Software oracle renderer; this path owns pixel-correct fallback behavior.
 * 软件 oracle 渲染器；这里负责像素正确的兜底行为。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_soft/fgfx_soft_internal.h"

static fgfx_caps_t soft_get_caps(const fgfx_backend_t *backend)
{
  fgfx_caps_t caps;

  (void)backend;
  memset(&caps, 0, sizeof(caps));
  /*
   * Soft advertises the complete current FGFX feature set because it is the
   * correctness oracle. Hardware-shaped backends must not copy this wholesale;
   * they should expose only what their encoder can represent safely.
   *
   * soft 暴露当前 FGFX 的完整能力，因为它是正确性 oracle。硬件形态后端不能
   * 直接照抄这里的 caps，只能声明自身 encoder 能安全表达的能力。
   */
  caps.profile_2d = true;
  caps.profile_3d = true;
  caps.surface_formats = (1u << FGFX_FORMAT_RGBA8888) |
                         (1u << FGFX_FORMAT_ARGB8888) |
                         (1u << FGFX_FORMAT_RGB565) |
                         (1u << FGFX_FORMAT_A8);
  caps.texture_formats = caps.surface_formats;
  caps.blend_modes = (1u << FGFX_BLEND_REPLACE) |
                     (1u << FGFX_BLEND_SRC_OVER) |
                     (1u << FGFX_BLEND_ADD);
  caps.clip = true;
  caps.clear = true;
  caps.fill_rect = true;
  caps.fill_rect_transform = true;
  caps.stroke_rect = true;
  caps.stroke_rect_transform = true;
  caps.stroke_style = true;
  caps.line_stroke_style = true;
  caps.line_dash_stroke = true;
  caps.rect_stroke_style = true;
  caps.rect_dash_stroke = true;
  caps.dash_stroke = true;
  caps.rounded_rect = true;
  caps.corner_radii = true;
  caps.rounded_rect_radii_stroke = true;
  caps.rounded_rect_radii_dash_stroke = true;
  caps.ellipse = true;
  caps.ellipse_stroke_style = true;
  caps.ellipse_dash_stroke = true;
  caps.line = true;
  caps.line_transform = true;
  caps.blit = true;
  caps.blit_scale = true;
  caps.blit_affine = true;
  caps.blit_transform = true;
  caps.filter_nearest = true;
  caps.filter_bilinear = true;
  caps.mask = true;
  caps.mask_transform = true;
  caps.path = true;
  caps.gradient = true;
  caps.gradient_transform = true;
  caps.transform_2d = true;
  caps.opacity = true;
  caps.texture_opacity = true;
  caps.layer = true;
  caps.depth_stencil = true;
  caps.viewport_3d = true;
  caps.sampler_state_3d = true;
  caps.mvp_matrix = true;
  caps.depth_clip_mode_3d = true;
  caps.mesh_resource = true;
  caps.index_u16 = true;
  caps.index_u32 = true;
  caps.texture_resource = true;
  caps.material_resource = true;
  caps.render_target = true;
  caps.texture_feedback = true;
  caps.material_solid_color = true;
  caps.material_textured = true;
  caps.vertex_normals = true;
  caps.material_lighting = true;
  caps.directional_light = true;
  caps.point_light = true;
  caps.max_lights = FGFX_LIGHT_MAX;
  caps.transform_3d = true;
  caps.normal_matrix_3d = true;
  caps.camera_3d = true;
  caps.vertex_layout = true;
  caps.vertex_streams = true;
  caps.vertex_format_float = true;
  caps.vertex_format_unorm8 = true;
  caps.max_vertex_streams = FGFX_VERTEX_STREAM_MAX;
  caps.max_vertex_attributes = FGFX_VERTEX_ATTRIBUTE_MAX;
  caps.command_list = true;
  return caps;
}

static uint64_t soft_region_area(const fgfx_region_t *region)
{
  uint64_t area = 0;
  size_t i;

  if (region == NULL)
    {
      return 0;
    }

  for (i = 0; i < region->count; i++)
    {
      fgfx_rect_t rect = fgfx_rect_normalize(region->rects[i]);
      if (!fgfx_rect_is_empty(rect))
        {
          area += (uint64_t)rect.w * (uint64_t)rect.h;
        }
    }

  return area;
}

static bool soft_barrier_has_op(const fgfx_barrier_plan_t *plan,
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

static fgfx_status_t soft_estimate(const fgfx_backend_t *backend,
                                   const fgfx_display_list_t *list,
                                   const fgfx_surface_t *target,
                                   const fgfx_frame_plan_t *plan,
                                   fgfx_cost_t *cost)
{
  uint64_t dirty_area;
  uint64_t bytes_per_pixel;

  (void)backend;
  if (list == NULL || target == NULL || plan == NULL || cost == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(cost, 0, sizeof(*cost));
  dirty_area = soft_region_area(plan->dirty);
  bytes_per_pixel = target->format == FGFX_FORMAT_RGB565 ? 2u :
                    target->format == FGFX_FORMAT_A8 ? 1u : 4u;

  cost->cpu_cycles = (uint64_t)list->count * 96u + dirty_area * 10u +
                     (uint64_t)plan->barriers->count * 64u;
  cost->bus_bytes_read = dirty_area * bytes_per_pixel;
  cost->bus_bytes_written = dirty_area * bytes_per_pixel;
  cost->submit_count = list->count == 0 ? 0u : 1u;
  cost->barrier_count = (uint32_t)plan->barriers->count;
  cost->command_bytes = (uint32_t)list->count * 32u;

  if (soft_barrier_has_op(plan->barriers, FGFX_BARRIER_FLUSH_CPU))
    {
      cost->cache_flush_bytes = (uint32_t)(dirty_area * bytes_per_pixel);
    }

  if (soft_barrier_has_op(plan->barriers, FGFX_BARRIER_INVALIDATE_CPU))
    {
      cost->cache_invalidate_bytes =
        (uint32_t)(dirty_area * bytes_per_pixel);
    }

  return FGFX_OK;
}

static void soft_render_command(const fgfx_command_t *cmd,
                                fgfx_surface_t *target,
                                soft_state_t *state,
                                fgfx_diagnostics_t *diag)
{
  diag->op_count++;
  diag->soft_ops++;

  switch (cmd->kind)
    {
      case FGFX_CMD_CLEAR:
        op_clear(target, cmd->u.clear.color, diag);
        break;

      case FGFX_CMD_FILL_RECT:
        op_fill_rect(target, state, cmd->u.fill_rect.rect,
                     cmd->u.fill_rect.color,
                     cmd->u.fill_rect.blend, diag);
        break;

      case FGFX_CMD_STROKE_RECT:
        {
          fgfx_rect_t r = cmd->u.stroke_rect.rect;
          int32_t t = cmd->u.stroke_rect.thickness <= 0 ?
                      1 : cmd->u.stroke_rect.thickness;
          op_fill_rect(target, state, (fgfx_rect_t){r.x, r.y, r.w, t},
                       cmd->u.stroke_rect.color,
                       cmd->u.stroke_rect.blend, diag);
          op_fill_rect(target, state,
                       (fgfx_rect_t){r.x, r.y + r.h - t, r.w, t},
                       cmd->u.stroke_rect.color,
                       cmd->u.stroke_rect.blend, diag);
          op_fill_rect(target, state, (fgfx_rect_t){r.x, r.y, t, r.h},
                       cmd->u.stroke_rect.color,
                       cmd->u.stroke_rect.blend, diag);
          op_fill_rect(target, state,
                       (fgfx_rect_t){r.x + r.w - t, r.y, t, r.h},
                       cmd->u.stroke_rect.color,
                       cmd->u.stroke_rect.blend, diag);
        }
        break;

      case FGFX_CMD_STROKE_RECT_STYLED:
        op_stroke_rect_styled(target, state,
                              cmd->u.stroke_rect_styled.rect,
                              &cmd->u.stroke_rect_styled.style,
                              cmd->u.stroke_rect_styled.color,
                              cmd->u.stroke_rect_styled.blend, diag);
        break;

      case FGFX_CMD_FILL_ROUNDED_RECT:
        op_rounded_rect(target, state, cmd->u.fill_rounded_rect.rect,
                        cmd->u.fill_rounded_rect.radius, 0, false,
                        cmd->u.fill_rounded_rect.color,
                        cmd->u.fill_rounded_rect.blend, diag);
        break;

      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        op_rounded_rect_radii(target, state,
                              cmd->u.fill_rounded_rect_radii.rect,
                              cmd->u.fill_rounded_rect_radii.radii, 0,
                              false,
                              cmd->u.fill_rounded_rect_radii.color,
                              cmd->u.fill_rounded_rect_radii.blend, diag);
        break;

      case FGFX_CMD_STROKE_ROUNDED_RECT:
        op_rounded_rect(target, state, cmd->u.stroke_rounded_rect.rect,
                        cmd->u.stroke_rounded_rect.radius,
                        cmd->u.stroke_rounded_rect.thickness, true,
                        cmd->u.stroke_rounded_rect.color,
                        cmd->u.stroke_rounded_rect.blend, diag);
        break;

      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        op_stroke_rounded_rect_radii_styled(
                              target, state,
                              cmd->u.stroke_rounded_rect_radii.rect,
                              cmd->u.stroke_rounded_rect_radii.radii,
                              &cmd->u.stroke_rounded_rect_radii.style,
                              cmd->u.stroke_rounded_rect_radii.color,
                              cmd->u.stroke_rounded_rect_radii.blend, diag);
        break;

      case FGFX_CMD_FILL_ELLIPSE:
        op_ellipse(target, state, cmd->u.fill_ellipse.rect, 0, false,
                   cmd->u.fill_ellipse.color,
                   cmd->u.fill_ellipse.blend, diag);
        break;

      case FGFX_CMD_STROKE_ELLIPSE:
        op_ellipse(target, state, cmd->u.stroke_ellipse.rect,
                   cmd->u.stroke_ellipse.thickness, true,
                   cmd->u.stroke_ellipse.color,
                   cmd->u.stroke_ellipse.blend, diag);
        break;

      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        op_stroke_ellipse_styled(target, state,
                                 cmd->u.stroke_ellipse_styled.rect,
                                 &cmd->u.stroke_ellipse_styled.style,
                                 cmd->u.stroke_ellipse_styled.color,
                                 cmd->u.stroke_ellipse_styled.blend, diag);
        break;

      case FGFX_CMD_LINE:
        if (state != NULL)
          {
            fgfx_point_t p0 = transform_point(state,
                                (fgfx_point_t){cmd->u.line.x0,
                                               cmd->u.line.y0});
            fgfx_point_t p1 = transform_point(state,
                                (fgfx_point_t){cmd->u.line.x1,
                                               cmd->u.line.y1});
            op_line(target, state, p0.x, p0.y, p1.x, p1.y,
                    cmd->u.line.color, cmd->u.line.blend, diag);
          }
        else
          {
            op_line(target, NULL, cmd->u.line.x0, cmd->u.line.y0,
                    cmd->u.line.x1, cmd->u.line.y1,
                    cmd->u.line.color, cmd->u.line.blend, diag);
          }
        break;

      case FGFX_CMD_LINE_STYLED:
        op_line_styled(target, state, cmd->u.line_styled.x0,
                       cmd->u.line_styled.y0, cmd->u.line_styled.x1,
                       cmd->u.line_styled.y1, &cmd->u.line_styled.style,
                       cmd->u.line_styled.color, cmd->u.line_styled.blend,
                       diag);
        break;

      case FGFX_CMD_GRADIENT_RECT:
        {
          fgfx_rect_t r = state == NULL ? cmd->u.gradient_rect.rect :
                          fgfx_transform2d_rect_bounds(
                            state->state.transform,
                            cmd->u.gradient_rect.rect);
          int32_t x;
          int32_t y;
          if (state != NULL && !state->invertible)
            {
              break;
            }
          r = clip_rect_state(r, target, state);
          for (y = r.y; y < r.y + r.h; y++)
            {
              for (x = r.x; x < r.x + r.w; x++)
                {
                  int32_t lx = x;
                  int32_t ly = y;
                  if (state != NULL)
                    {
                      int64_t lxc = fixed_center_x(&state->inverse, x, y);
                      int64_t lyc = fixed_center_y(&state->inverse, x, y);
                      if (!center_inside_rect(lxc, lyc,
                                              cmd->u.gradient_rect.rect))
                        {
                          continue;
                        }
                      lx = fixed_center_to_pixel(lxc);
                      ly = fixed_center_to_pixel(lyc);
                    }
                  int32_t num = cmd->u.gradient_rect.vertical ?
                                ly - cmd->u.gradient_rect.rect.y :
                                lx - cmd->u.gradient_rect.rect.x;
                  int32_t den = cmd->u.gradient_rect.vertical ?
                                cmd->u.gradient_rect.rect.h - 1 :
                                cmd->u.gradient_rect.rect.w - 1;
                  fgfx_color_t c = lerp_color(cmd->u.gradient_rect.c0,
                                              cmd->u.gradient_rect.c1,
                                              num, den);
                  write_pixel_state(target, state, x, y, c,
                                    cmd->u.gradient_rect.blend,
                                    FGFX_ALPHA_STRAIGHT);
                }
            }
          diag->pixels_touched += (uint64_t)r.w * (uint64_t)r.h;
        }
        break;

      case FGFX_CMD_BLIT:
        op_blit(target, state, cmd, diag);
        break;

      case FGFX_CMD_BLIT_AFFINE:
        op_blit_affine(target, state, cmd, diag);
        break;

      case FGFX_CMD_MASK_BLEND:
        op_mask_blend(target, state, cmd, diag);
        break;

      case FGFX_CMD_FILL_PATH:
        op_fill_path(target, state, cmd, diag);
        break;

      case FGFX_CMD_STROKE_PATH:
        op_stroke_path(target, state, cmd, diag);
        break;

      case FGFX_CMD_STROKE_PATH_STYLED:
        op_stroke_path_styled(target, state,
                              cmd->u.stroke_path_styled.points,
                              cmd->u.stroke_path_styled.point_count,
                              cmd->u.stroke_path_styled.closed,
                              &cmd->u.stroke_path_styled.style,
                              cmd->u.stroke_path_styled.color,
                              cmd->u.stroke_path_styled.blend, diag);
        break;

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
        op_draw_vertices(target, state, cmd, diag);
        break;

      default:
        diag->unsupported_ops++;
        break;
    }
}

fgfx_status_t fgfx_soft_render_range(const fgfx_display_list_t *list,
                                     size_t first, size_t count,
                                     fgfx_surface_t *target,
                                     fgfx_diagnostics_t *diag)
{
  return fgfx_soft_render_range_with_workspace(list, first, count, target,
                                               diag, NULL);
}

fgfx_status_t fgfx_soft_render_range_with_workspace(
                                     const fgfx_display_list_t *list,
                                     size_t first, size_t count,
                                     fgfx_surface_t *target,
                                     fgfx_diagnostics_t *diag,
                                     fgfx_layer_workspace_t *workspace)
{
  fgfx_diagnostics_t local_diag;
  const fgfx_command_t *commands;
  fgfx_surface_t *current_target;
  soft_state_t state;
  soft_state_t stack[FGFX_STATE_STACK_MAX];
  soft_layer_t layers[FGFX_LAYER_STACK_MAX];
  size_t state_depth = 0;
  size_t layer_depth = 0;
  size_t i;
  size_t end;

  if (list == NULL || !valid_surface(target))
    {
      return FGFX_ERR_INVALID;
    }

  if (diag == NULL)
    {
      memset(&local_diag, 0, sizeof(local_diag));
      diag = &local_diag;
    }

  if (first > list->count || count > list->count - first)
    {
      return FGFX_ERR_INVALID;
    }

  commands = (const fgfx_command_t *)list->commands;
  end = first + count;
  current_target = target;
  soft_state_init(&state, target);
  for (i = 0; i < first; i++)
    {
      if (commands[i].kind == FGFX_CMD_BEGIN_LAYER ||
          commands[i].kind == FGFX_CMD_END_LAYER)
        {
          return FGFX_ERR_UNSUPPORTED;
        }
      else if (soft_is_state_command(&commands[i]))
        {
          fgfx_status_t status =
            soft_apply_state_command(&commands[i], target, &state, stack,
                                     &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }
        }
    }

  for (i = first; i < end; i++)
    {
      if (commands[i].kind == FGFX_CMD_BEGIN_LAYER)
        {
          fgfx_status_t status =
            soft_begin_layer(&commands[i], &current_target, &state, layers,
                             &layer_depth, state_depth, workspace);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      if (commands[i].kind == FGFX_CMD_END_LAYER)
        {
          fgfx_status_t status =
            soft_end_layer(&current_target, &state, layers, &layer_depth,
                           &state_depth, workspace, diag);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      if (layer_depth > 0 && !layers[layer_depth - 1].active)
        {
          continue;
        }

      if (soft_is_state_command(&commands[i]))
        {
          fgfx_status_t status =
            soft_apply_state_command(&commands[i], current_target, &state,
                                     stack, &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }

          continue;
        }

      soft_render_command(&commands[i], current_target, &state, diag);
    }

  if (layer_depth != 0)
    {
      return FGFX_ERR_INVALID;
    }

  return diag->unsupported_ops == 0 ? FGFX_OK : FGFX_ERR_UNSUPPORTED;
}

static fgfx_status_t soft_render(const fgfx_backend_t *backend,
                                 const fgfx_display_list_t *list,
                                 fgfx_surface_t *target,
                                 fgfx_diagnostics_t *diag)
{
  fgfx_diagnostics_t local_diag;
  fgfx_barrier_op_t barrier_ops[4];
  fgfx_barrier_plan_t barrier_plan;
  fgfx_status_t ret;

  (void)backend;
  if (list == NULL || !valid_surface(target))
    {
      return FGFX_ERR_INVALID;
    }

  if (diag == NULL)
    {
      memset(&local_diag, 0, sizeof(local_diag));
      diag = &local_diag;
    }

  fgfx_barrier_plan_init(&barrier_plan, barrier_ops,
                         sizeof(barrier_ops) / sizeof(barrier_ops[0]));
  if (fgfx_surface_prepare(target, FGFX_SURFACE_CPU_WRITE,
                           &barrier_plan) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  ret = fgfx_soft_render_range(list, 0, list->count, target, diag);
  fgfx_surface_commit(target, FGFX_SURFACE_CPU_WRITE);
  return ret;
}

const fgfx_backend_t *fgfx_soft_backend(void)
{
  static const fgfx_backend_t backend =
  {
    "fgfx-soft-c",
    NULL,
    soft_get_caps,
    soft_render,
    soft_estimate
  };

  return &backend;
}
