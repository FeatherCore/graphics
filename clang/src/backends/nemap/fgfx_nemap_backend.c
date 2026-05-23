/*
 * FGFX source note / FGFX 源码说明:
 * NEMAP planner command encoder and register-stream bridge.
 * NEMAP planner 命令编码器与 register-stream 桥接。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_nemap_internal.h"

#include "../../core/fgfx_internal.h"

#include <limits.h>
#include <string.h>

static void nemap_mark_overflow(fgfx_nemap_cmd_buffer_t *buffer)
{
  fgfx_nemap_cmd_t cmd;

  if (buffer == NULL || buffer->overflow)
    {
      return;
    }

  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMAP_CMD_OVERFLOW;
  buffer->overflow = true;

  if (buffer->count < buffer->capacity)
    {
      buffer->commands[buffer->count++] = cmd;
    }
  else if (buffer->capacity > 0)
    {
      buffer->commands[buffer->capacity - 1] = cmd;
      buffer->count = buffer->capacity;
    }
}

static void nemap_push(fgfx_nemap_cmd_buffer_t *buffer,
                      const fgfx_nemap_cmd_t *cmd)
{
  if (buffer == NULL || cmd == NULL || buffer->overflow)
    {
      return;
    }

  if (buffer->count >= buffer->capacity)
    {
      nemap_mark_overflow(buffer);
      return;
    }

  buffer->commands[buffer->count++] = *cmd;
}

static fgfx_caps_t nemap_get_caps(const fgfx_backend_t *backend)
{
  const fgfx_nemap_backend_t *nemap;
  fgfx_caps_t caps;

  memset(&caps, 0, sizeof(caps));
  if (backend == NULL)
    {
      return caps;
    }

  nemap = (const fgfx_nemap_backend_t *)backend->userdata;
  return nemap == NULL ? caps : nemap->caps;
}

static fgfx_status_t nemap_render(const fgfx_backend_t *backend,
                                 const fgfx_display_list_t *list,
                                 fgfx_surface_t *target,
                                 fgfx_diagnostics_t *diag)
{
  (void)backend;
  (void)target;

  if (list == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (diag != NULL)
    {
      /*
       * The generic fgfx_backend_t render hook still does not own a hardware
       * target. NEMAP submission is exposed through the command-stream path.
       *
       * 通用 fgfx_backend_t render hook 仍不直接拥有硬件目标。NEMAP 提交经
       * command-stream 路径暴露。
       */
      memset(diag, 0, sizeof(*diag));
      diag->op_count = (uint32_t)list->count;
      diag->unsupported_ops = (uint32_t)list->count;
    }

  return FGFX_ERR_UNSUPPORTED;
}

static fgfx_status_t nemap_estimate(const fgfx_backend_t *backend,
                                   const fgfx_display_list_t *list,
                                   const fgfx_surface_t *target,
                                   const fgfx_frame_plan_t *plan,
                                   fgfx_cost_t *cost)
{
  uint64_t dirty_area = 0;
  size_t i;

  (void)backend;
  if (list == NULL || target == NULL || plan == NULL || cost == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(cost, 0, sizeof(*cost));
  if (plan->dirty != NULL)
    {
      for (i = 0; i < plan->dirty->count; i++)
        {
          fgfx_rect_t rect = fgfx_rect_normalize(plan->dirty->rects[i]);
          if (!fgfx_rect_is_empty(rect))
            {
              dirty_area += (uint64_t)rect.w * (uint64_t)rect.h;
            }
        }
    }

  cost->gpu_cycles = (uint64_t)list->count * 40u + dirty_area * 2u;
  cost->bus_bytes_read = dirty_area *
    (target->format == FGFX_FORMAT_RGB565 ? 2u :
     target->format == FGFX_FORMAT_A8 ? 1u : 4u);
  cost->bus_bytes_written = cost->bus_bytes_read;
  cost->submit_count = list->count == 0 ? 0u :
                       plan->passes != NULL && plan->passes->count > 0 ?
                       (uint32_t)plan->passes->count : 1u;
  cost->barrier_count = plan->barriers == NULL ? 0u :
                        (uint32_t)plan->barriers->count;
  cost->command_bytes = (uint32_t)list->count * 24u;
  cost->temporary_bytes = plan->cost.temporary_bytes;
  return FGFX_OK;
}

static bool nemap_blit_is_encodable(const fgfx_command_t *cmd,
                                   const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL || !caps->blit ||
      cmd->u.blit.src == NULL)
    {
      return false;
    }

  if ((cmd->u.blit.src_rect.w != cmd->u.blit.dst_rect.w ||
       cmd->u.blit.src_rect.h != cmd->u.blit.dst_rect.h) &&
      !caps->blit_scale)
    {
      return false;
    }

  if (cmd->u.blit.alpha_mode != FGFX_ALPHA_STRAIGHT &&
      cmd->u.blit.alpha_mode != FGFX_ALPHA_PREMULTIPLIED)
    {
      return false;
    }

  return cmd->u.blit.filter == FGFX_FILTER_NEAREST ?
         caps->filter_nearest : caps->filter_bilinear;
}

static bool nemap_blit_affine_is_encodable(const fgfx_command_t *cmd,
                                          const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL || !caps->blit ||
      !caps->blit_affine || cmd->u.blit_affine.src == NULL)
    {
      return false;
    }

  if (cmd->u.blit_affine.alpha_mode != FGFX_ALPHA_STRAIGHT &&
      cmd->u.blit_affine.alpha_mode != FGFX_ALPHA_PREMULTIPLIED)
    {
      return false;
    }

  return cmd->u.blit_affine.filter == FGFX_FILTER_NEAREST ?
         caps->filter_nearest : caps->filter_bilinear;
}

static bool nemap_line_styled_is_encodable(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps)
{
  if (style == NULL || caps == NULL || !caps->line ||
      (!caps->line_stroke_style && !caps->line_dash_stroke))
    {
      return false;
    }

  if (style->dash_count == 0)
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

static bool nemap_stroke_rect_styled_is_encodable(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps)
{
  if (style == NULL || caps == NULL || !caps->stroke_rect ||
      (!caps->rect_stroke_style && !caps->rect_dash_stroke))
    {
      return false;
    }

  if (style->dash_count == 0)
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

static bool nemap_rounded_rect_radii_stroke_is_encodable(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps)
{
  if (style == NULL || caps == NULL || !caps->rounded_rect ||
      !caps->corner_radii)
    {
      return false;
    }

  if (style->thickness <= 0 ||
      style->cap != FGFX_STROKE_CAP_BUTT ||
      style->join != FGFX_STROKE_JOIN_BEVEL)
    {
      return false;
    }

  if (style->dash_count > 0)
    {
      return caps->rounded_rect_radii_dash_stroke;
    }

  return caps->rounded_rect_radii_stroke;
}

static bool nemap_ellipse_stroke_style_is_encodable(
                                      const fgfx_stroke_style_t *style,
                                      const fgfx_caps_t *caps)
{
  if (style == NULL || caps == NULL || !caps->ellipse)
    {
      return false;
    }

  if (style->thickness <= 0 ||
      style->cap != FGFX_STROKE_CAP_BUTT ||
      style->join != FGFX_STROKE_JOIN_BEVEL)
    {
      return false;
    }

  if (style->dash_count > 0)
    {
      return caps->ellipse_dash_stroke;
    }

  return caps->ellipse_stroke_style;
}

void fgfx_nemap_cmd_buffer_init(fgfx_nemap_cmd_buffer_t *buffer,
                               fgfx_nemap_cmd_t *commands,
                               size_t capacity)
{
  if (buffer == NULL)
    {
      return;
    }

  buffer->commands = commands;
  buffer->count = 0;
  buffer->capacity = capacity;
  buffer->overflow = false;
}

void fgfx_nemap_cmd_buffer_clear(fgfx_nemap_cmd_buffer_t *buffer)
{
  if (buffer != NULL)
    {
      buffer->count = 0;
      buffer->overflow = false;
    }
}

void fgfx_nemap_backend_init(fgfx_nemap_backend_t *backend,
                            fgfx_nemap_cmd_buffer_t *commands,
                            fgfx_caps_t caps)
{
  if (backend == NULL)
    {
      return;
    }

  memset(backend, 0, sizeof(*backend));
  backend->caps = caps;
  backend->commands = commands;
  backend->backend.name = "fgfx-nemap-c";
  backend->backend.userdata = backend;
  backend->backend.get_caps = nemap_get_caps;
  backend->backend.render = nemap_render;
  backend->backend.estimate = nemap_estimate;
}

void fgfx_nemap_backend_init_profile(fgfx_nemap_backend_t *backend,
                            fgfx_nemap_cmd_buffer_t *commands,
                            const fgfx_nemap_ip_profile_t *profile,
                            const fgfx_nemap_platform_ops_t *platform)
{
  fgfx_caps_t caps;

  if (backend == NULL)
    {
      return;
    }

  caps = fgfx_nemap_caps_from_profile(profile);
  fgfx_nemap_backend_init(backend, commands, caps);
  backend->profile = profile;
  backend->platform = platform;
  backend->backend.name = profile != NULL && profile->name != NULL ?
                          profile->name : "fgfx-nemap-c";
}

const fgfx_backend_t *fgfx_nemap_backend_as_backend(
                            const fgfx_nemap_backend_t *backend)
{
  return backend == NULL ? NULL : &backend->backend;
}

struct nemap_encode_adapter_s
{
  fgfx_nemap_backend_t *backend;
  fgfx_nemap_cmd_buffer_t *buffer;
  fgfx_2d_state_t state;
  fgfx_2d_state_t state_stack[FGFX_STATE_STACK_MAX];
  size_t state_depth;
  uint32_t replay_index;
  fgfx_rect_t target_bounds;
  fgfx_rect_t active_clip;
  bool has_active_clip;
};

static bool nemap_rect_equal(fgfx_rect_t a, fgfx_rect_t b)
{
  return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static bool nemap_transform_is_identity(fgfx_transform2d_t transform)
{
  fgfx_transform2d_t identity = fgfx_transform2d_identity();

  return memcmp(&transform, &identity, sizeof(transform)) == 0;
}

static int32_t nemap_clamp_i64_to_i32(int64_t value)
{
  if (value < INT32_MIN)
    {
      return INT32_MIN;
    }

  if (value > INT32_MAX)
    {
      return INT32_MAX;
    }

  return (int32_t)value;
}

static bool nemap_blit_dst_to_src_transform(fgfx_rect_t src_rect,
                                            fgfx_rect_t dst_rect,
                                            fgfx_transform2d_t *out)
{
  int64_t scale_x;
  int64_t scale_y;
  int64_t translate_x;
  int64_t translate_y;

  if (out == NULL)
    {
      return false;
    }

  src_rect = fgfx_rect_normalize(src_rect);
  dst_rect = fgfx_rect_normalize(dst_rect);
  if (src_rect.w <= 0 || src_rect.h <= 0 ||
      dst_rect.w <= 0 || dst_rect.h <= 0)
    {
      memset(out, 0, sizeof(*out));
      return false;
    }

  scale_x = ((int64_t)src_rect.w << 16) / dst_rect.w;
  scale_y = ((int64_t)src_rect.h << 16) / dst_rect.h;
  translate_x = ((int64_t)src_rect.x << 16) - scale_x * dst_rect.x;
  translate_y = ((int64_t)src_rect.y << 16) - scale_y * dst_rect.y;

  out->m00 = nemap_clamp_i64_to_i32(scale_x);
  out->m01 = 0;
  out->m02 = nemap_clamp_i64_to_i32(translate_x);
  out->m10 = 0;
  out->m11 = nemap_clamp_i64_to_i32(scale_y);
  out->m12 = nemap_clamp_i64_to_i32(translate_y);
  return true;
}

static void nemap_transform_point(fgfx_transform2d_t transform,
                                  int32_t x,
                                  int32_t y,
                                  int32_t *out_x,
                                  int32_t *out_y)
{
  int64_t fx = (int64_t)x << 16;
  int64_t fy = (int64_t)y << 16;
  int64_t tx;
  int64_t ty;

  tx = (((int64_t)transform.m00 * fx) >> 16) +
       (((int64_t)transform.m01 * fy) >> 16) +
       transform.m02 + 0x8000;
  ty = (((int64_t)transform.m10 * fx) >> 16) +
       (((int64_t)transform.m11 * fy) >> 16) +
       transform.m12 + 0x8000;

  if (out_x != NULL)
    {
      *out_x = nemap_clamp_i64_to_i32(tx >> 16);
    }

  if (out_y != NULL)
    {
      *out_y = nemap_clamp_i64_to_i32(ty >> 16);
    }
}

static bool nemap_command_is_2d_draw(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_FILL_RECT:
      case FGFX_CMD_STROKE_RECT:
      case FGFX_CMD_STROKE_RECT_STYLED:
      case FGFX_CMD_FILL_ROUNDED_RECT:
      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
      case FGFX_CMD_STROKE_ROUNDED_RECT:
      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
      case FGFX_CMD_FILL_ELLIPSE:
      case FGFX_CMD_STROKE_ELLIPSE:
      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
      case FGFX_CMD_LINE:
      case FGFX_CMD_LINE_STYLED:
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_BLIT:
      case FGFX_CMD_BLIT_AFFINE:
      case FGFX_CMD_MASK_BLEND:
      case FGFX_CMD_FILL_PATH:
      case FGFX_CMD_STROKE_PATH:
      case FGFX_CMD_STROKE_PATH_STYLED:
        return true;

      default:
        return false;
    }
}

static bool nemap_command_is_state(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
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

      default:
        return false;
    }
}

static fgfx_color_t nemap_apply_opacity(fgfx_color_t color,
                                       uint8_t opacity,
                                       fgfx_blend_t blend,
                                       fgfx_alpha_mode_t alpha_mode)
{
  if (opacity == 255u)
    {
      return color;
    }

  if (blend == FGFX_BLEND_ADD || alpha_mode == FGFX_ALPHA_PREMULTIPLIED)
    {
      color.r = (uint8_t)(((uint16_t)color.r * opacity + 127u) / 255u);
      color.g = (uint8_t)(((uint16_t)color.g * opacity + 127u) / 255u);
      color.b = (uint8_t)(((uint16_t)color.b * opacity + 127u) / 255u);
    }

  color.a = (uint8_t)(((uint16_t)color.a * opacity + 127u) / 255u);
  return color;
}

static void nemap_state_init(struct nemap_encode_adapter_s *adapter,
                             const fgfx_surface_t *target)
{
  if (adapter == NULL || target == NULL)
    {
      return;
    }

  adapter->state = fgfx_2d_state_default();
  adapter->target_bounds = (fgfx_rect_t){0, 0, (int32_t)target->width,
                                         (int32_t)target->height};
  adapter->state.clip = adapter->target_bounds;
  adapter->state.transform = fgfx_transform2d_identity();
  adapter->state.opacity = 255u;
  adapter->state_depth = 0;
  adapter->replay_index = 0;
  adapter->active_clip = adapter->target_bounds;
  adapter->has_active_clip = false;
}

static void nemap_emit_clip_if_changed(struct nemap_encode_adapter_s *adapter,
                                       fgfx_rect_t clip,
                                       uint32_t op_index)
{
  fgfx_nemap_cmd_t cmd;

  if (adapter == NULL || adapter->buffer == NULL)
    {
      return;
    }

  if (adapter->has_active_clip && nemap_rect_equal(adapter->active_clip, clip))
    {
      return;
    }

  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMAP_CMD_SET_CLIP;
  cmd.op_index = op_index;
  cmd.op_count = 1;
  cmd.rect = clip;
  nemap_push(adapter->buffer, &cmd);
  adapter->active_clip = clip;
  adapter->has_active_clip = true;
}

static fgfx_status_t nemap_apply_state_command(
                                      struct nemap_encode_adapter_s *adapter,
                                      const fgfx_command_t *cmd,
                                      uint32_t op_index)
{
  fgfx_rect_t clip;

  if (adapter == NULL || cmd == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_PUSH_STATE:
        if (adapter->state_depth >= FGFX_STATE_STACK_MAX)
          {
            return FGFX_ERR_OVERFLOW;
          }
        adapter->state_stack[adapter->state_depth++] = adapter->state;
        return FGFX_OK;

      case FGFX_CMD_POP_STATE:
        if (adapter->state_depth == 0)
          {
            return FGFX_ERR_INVALID;
          }
        adapter->state = adapter->state_stack[--adapter->state_depth];
        nemap_emit_clip_if_changed(adapter, adapter->state.clip, op_index);
        return FGFX_OK;

      case FGFX_CMD_CLIP_RECT:
        clip = fgfx_transform2d_rect_bounds(adapter->state.transform,
                                            cmd->u.clip_rect.rect);
        clip = fgfx_rect_intersection(clip, adapter->target_bounds);
        adapter->state.clip = fgfx_rect_intersection(adapter->state.clip,
                                                     clip);
        nemap_emit_clip_if_changed(adapter, adapter->state.clip, op_index);
        return FGFX_OK;

      case FGFX_CMD_SET_TRANSFORM:
        adapter->state.transform = cmd->u.transform.transform;
        return FGFX_OK;

      case FGFX_CMD_CONCAT_TRANSFORM:
        adapter->state.transform =
          fgfx_transform2d_multiply(adapter->state.transform,
                                    cmd->u.transform.transform);
        return FGFX_OK;

      case FGFX_CMD_RESET_TRANSFORM:
        adapter->state.transform = fgfx_transform2d_identity();
        return FGFX_OK;

      case FGFX_CMD_SET_OPACITY:
        adapter->state.opacity = cmd->u.set_opacity.opacity;
        return FGFX_OK;

      case FGFX_CMD_BEGIN_LAYER:
      case FGFX_CMD_END_LAYER:
        return FGFX_OK;

      default:
        return FGFX_ERR_UNSUPPORTED;
    }
}

static fgfx_status_t nemap_replay_state_until(
                                      struct nemap_encode_adapter_s *adapter,
                                      const fgfx_command_t *commands,
                                      uint32_t op_index)
{
  if (adapter == NULL || commands == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  while (adapter->replay_index < op_index)
    {
      const fgfx_command_t *cmd = &commands[adapter->replay_index];
      if (nemap_command_is_state(cmd))
        {
          fgfx_status_t status =
            nemap_apply_state_command(adapter, cmd, adapter->replay_index);
          if (status != FGFX_OK)
            {
              return status;
            }
        }
      adapter->replay_index++;
    }

  return FGFX_OK;
}

static struct nemap_encode_adapter_s *nemap_adapter(
                                      fgfx_plan_encoder_t *encoder)
{
  return encoder == NULL ? NULL :
    (struct nemap_encode_adapter_s *)encoder->userdata;
}

static fgfx_encode_result_t nemap_frame_begin(fgfx_plan_encoder_t *encoder,
                                      const fgfx_display_list_t *list,
                                      const fgfx_surface_t *target,
                                      const fgfx_frame_plan_t *plan)
{
  struct nemap_encode_adapter_s *adapter = nemap_adapter(encoder);
  fgfx_nemap_cmd_t cmd;

  (void)list;
  (void)plan;
  nemap_state_init(adapter, target);
  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMAP_CMD_SET_TARGET;
  cmd.dst_rect = (fgfx_rect_t){0, 0, (int32_t)target->width,
                               (int32_t)target->height};
  cmd.format = target->format;
  cmd.stride = target->stride;
  nemap_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t nemap_barrier(fgfx_plan_encoder_t *encoder,
                                  uint32_t pass_index,
                                  uint32_t barrier_index,
                                  fgfx_barrier_op_t op,
                                  const fgfx_display_list_t *list,
                                  const fgfx_surface_t *target,
                                  const fgfx_frame_plan_t *plan)
{
  struct nemap_encode_adapter_s *adapter = nemap_adapter(encoder);
  fgfx_nemap_cmd_t cmd;

  (void)pass_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMAP_CMD_BARRIER;
  cmd.op_index = barrier_index;
  cmd.barrier = op;
  nemap_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t nemap_pass_begin(fgfx_plan_encoder_t *encoder,
                                     uint32_t pass_index,
                                     const fgfx_render_pass_t *pass,
                                     const fgfx_display_list_t *list,
                                     const fgfx_surface_t *target,
                                     const fgfx_frame_plan_t *plan)
{
  struct nemap_encode_adapter_s *adapter = nemap_adapter(encoder);
  fgfx_nemap_cmd_t cmd;

  (void)pass_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&cmd, 0, sizeof(cmd));

  if (pass->kind == FGFX_RENDER_PASS_SOFTWARE)
    {
      cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
      cmd.op_index = pass->first_op;
      cmd.op_count = pass->op_count;
      cmd.dst_rect = pass->bounds;
      nemap_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
      return FGFX_ENCODE_PASS_CONSUMED;
    }

  if (pass->kind == FGFX_RENDER_PASS_UNSUPPORTED)
    {
      cmd.kind = FGFX_NEMAP_CMD_UNSUPPORTED;
      cmd.op_index = pass->first_op;
      cmd.op_count = pass->op_count;
      cmd.dst_rect = pass->bounds;
      nemap_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
      return FGFX_ENCODE_PASS_CONSUMED;
    }

  cmd.kind = FGFX_NEMAP_CMD_SET_CLIP;
  cmd.rect = pass->bounds;
  nemap_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
  if (adapter != NULL)
    {
      adapter->active_clip = pass->bounds;
      adapter->has_active_clip = true;
    }
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t nemap_op(fgfx_plan_encoder_t *encoder,
                             uint32_t pass_index,
                             uint32_t op_index,
                             const fgfx_render_pass_t *pass,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan)
{
  struct nemap_encode_adapter_s *adapter = nemap_adapter(encoder);
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  const fgfx_command_t *op;
  fgfx_nemap_cmd_t cmd;

  (void)pass_index;
  (void)plan;
  if (adapter == NULL || commands == NULL || op_index >= list->count)
    {
      return FGFX_ENCODE_CONTINUE;
    }

  op = &commands[op_index];
  if (nemap_replay_state_until(adapter, commands, op_index) != FGFX_OK)
    {
      return FGFX_ENCODE_ABORT;
    }

  if (nemap_command_is_state(op))
    {
      if (nemap_apply_state_command(adapter, op, op_index) != FGFX_OK)
        {
          return FGFX_ENCODE_ABORT;
        }
      adapter->replay_index = op_index + 1u;
      return FGFX_ENCODE_CONTINUE;
    }

  memset(&cmd, 0, sizeof(cmd));
  cmd.op_index = op_index;
  cmd.op_count = 1;

  if (nemap_command_is_2d_draw(op) &&
      !nemap_transform_is_identity(adapter->state.transform) &&
      op->kind != FGFX_CMD_FILL_RECT &&
      op->kind != FGFX_CMD_STROKE_RECT &&
      op->kind != FGFX_CMD_LINE &&
      op->kind != FGFX_CMD_LINE_STYLED &&
      op->kind != FGFX_CMD_STROKE_RECT_STYLED &&
      op->kind != FGFX_CMD_BLIT &&
      op->kind != FGFX_CMD_MASK_BLEND &&
      op->kind != FGFX_CMD_GRADIENT_RECT)
    {
      cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
      cmd.dst_rect = pass->bounds;
      nemap_push(adapter->buffer, &cmd);
      adapter->replay_index = op_index + 1u;
      return FGFX_ENCODE_CONTINUE;
    }

  if (op->kind == FGFX_CMD_CLEAR)
    {
      nemap_emit_clip_if_changed(adapter, pass->bounds, op_index);
    }
  else if (nemap_command_is_2d_draw(op))
    {
      nemap_emit_clip_if_changed(
          adapter, fgfx_rect_intersection(pass->bounds, adapter->state.clip),
          op_index);
    }

  switch (op->kind)
    {
      case FGFX_CMD_CLEAR:
        cmd.kind = FGFX_NEMAP_CMD_FILL;
        cmd.dst_rect = (fgfx_rect_t){0, 0, (int32_t)target->width,
                                     (int32_t)target->height};
        cmd.color = op->u.clear.color;
        cmd.blend = FGFX_BLEND_REPLACE;
        break;

      case FGFX_CMD_FILL_RECT:
        cmd.kind = nemap_transform_is_identity(adapter->state.transform) ?
                   FGFX_NEMAP_CMD_FILL : FGFX_NEMAP_CMD_FILL_QUAD;
        cmd.dst_rect = op->u.fill_rect.rect;
        cmd.transform = adapter->state.transform;
        cmd.color = nemap_apply_opacity(op->u.fill_rect.color,
                                        adapter->state.opacity,
                                        op->u.fill_rect.blend,
                                        FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.fill_rect.blend;
        break;

      case FGFX_CMD_STROKE_RECT:
        cmd.kind = nemap_transform_is_identity(adapter->state.transform) ?
                   FGFX_NEMAP_CMD_STROKE_RECT :
                   FGFX_NEMAP_CMD_STROKE_RECT_TRANSFORMED;
        cmd.rect = op->u.stroke_rect.rect;
        cmd.thickness = op->u.stroke_rect.thickness;
        cmd.transform = adapter->state.transform;
        cmd.color = nemap_apply_opacity(op->u.stroke_rect.color,
                                        adapter->state.opacity,
                                        op->u.stroke_rect.blend,
                                        FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.stroke_rect.blend;
        break;

      case FGFX_CMD_STROKE_RECT_STYLED:
        if (!nemap_stroke_rect_styled_is_encodable(
              &op->u.stroke_rect_styled.style, &adapter->backend->caps))
          {
            cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
            cmd.dst_rect = pass->bounds;
            break;
          }

        cmd.kind = FGFX_NEMAP_CMD_STROKE_RECT_STYLED;
        cmd.rect = op->u.stroke_rect_styled.rect;
        cmd.transform = adapter->state.transform;
        cmd.style = op->u.stroke_rect_styled.style;
        cmd.color = nemap_apply_opacity(op->u.stroke_rect_styled.color,
                                        adapter->state.opacity,
                                        op->u.stroke_rect_styled.blend,
                                        FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.stroke_rect_styled.blend;
        break;

      case FGFX_CMD_FILL_ROUNDED_RECT:
        cmd.kind = FGFX_NEMAP_CMD_FILL_ROUNDED_RECT;
        cmd.rect = op->u.fill_rounded_rect.rect;
        cmd.radius = op->u.fill_rounded_rect.radius;
        cmd.color = nemap_apply_opacity(op->u.fill_rounded_rect.color,
                                        adapter->state.opacity,
                                        op->u.fill_rounded_rect.blend,
                                        FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.fill_rounded_rect.blend;
        break;

      case FGFX_CMD_FILL_ROUNDED_RECT_RADII:
        cmd.kind = FGFX_NEMAP_CMD_FILL_ROUNDED_RECT_RADII;
        cmd.rect = op->u.fill_rounded_rect_radii.rect;
        cmd.radii = op->u.fill_rounded_rect_radii.radii;
        cmd.color = nemap_apply_opacity(
            op->u.fill_rounded_rect_radii.color, adapter->state.opacity,
            op->u.fill_rounded_rect_radii.blend, FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.fill_rounded_rect_radii.blend;
        break;

      case FGFX_CMD_STROKE_ROUNDED_RECT:
        cmd.kind = FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT;
        cmd.rect = op->u.stroke_rounded_rect.rect;
        cmd.radius = op->u.stroke_rounded_rect.radius;
        cmd.thickness = op->u.stroke_rounded_rect.thickness;
        cmd.color = nemap_apply_opacity(op->u.stroke_rounded_rect.color,
                                        adapter->state.opacity,
                                        op->u.stroke_rounded_rect.blend,
                                        FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.stroke_rounded_rect.blend;
        break;

      case FGFX_CMD_STROKE_ROUNDED_RECT_RADII:
        if (!nemap_transform_is_identity(adapter->state.transform) ||
            !nemap_rounded_rect_radii_stroke_is_encodable(
              &op->u.stroke_rounded_rect_radii.style,
              &adapter->backend->caps))
          {
            cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
            cmd.dst_rect = pass->bounds;
            break;
          }

        cmd.kind = FGFX_NEMAP_CMD_STROKE_ROUNDED_RECT_RADII;
        cmd.rect = op->u.stroke_rounded_rect_radii.rect;
        cmd.radii = op->u.stroke_rounded_rect_radii.radii;
        cmd.style = op->u.stroke_rounded_rect_radii.style;
        cmd.color = nemap_apply_opacity(
            op->u.stroke_rounded_rect_radii.color, adapter->state.opacity,
            op->u.stroke_rounded_rect_radii.blend, FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.stroke_rounded_rect_radii.blend;
        break;

      case FGFX_CMD_FILL_ELLIPSE:
        cmd.kind = FGFX_NEMAP_CMD_FILL_ELLIPSE;
        cmd.rect = op->u.fill_ellipse.rect;
        cmd.color = nemap_apply_opacity(op->u.fill_ellipse.color,
                                        adapter->state.opacity,
                                        op->u.fill_ellipse.blend,
                                        FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.fill_ellipse.blend;
        break;

      case FGFX_CMD_STROKE_ELLIPSE:
        cmd.kind = FGFX_NEMAP_CMD_STROKE_ELLIPSE;
        cmd.rect = op->u.stroke_ellipse.rect;
        cmd.thickness = op->u.stroke_ellipse.thickness;
        cmd.color = nemap_apply_opacity(op->u.stroke_ellipse.color,
                                        adapter->state.opacity,
                                        op->u.stroke_ellipse.blend,
                                        FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.stroke_ellipse.blend;
        break;

      case FGFX_CMD_STROKE_ELLIPSE_STYLED:
        if (!nemap_transform_is_identity(adapter->state.transform) ||
            !nemap_ellipse_stroke_style_is_encodable(
              &op->u.stroke_ellipse_styled.style,
              &adapter->backend->caps))
          {
            cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
            cmd.dst_rect = pass->bounds;
            break;
          }

        cmd.kind = FGFX_NEMAP_CMD_STROKE_ELLIPSE_STYLED;
        cmd.rect = op->u.stroke_ellipse_styled.rect;
        cmd.style = op->u.stroke_ellipse_styled.style;
        cmd.color = nemap_apply_opacity(op->u.stroke_ellipse_styled.color,
                                        adapter->state.opacity,
                                        op->u.stroke_ellipse_styled.blend,
                                        FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.stroke_ellipse_styled.blend;
        break;

      case FGFX_CMD_LINE:
        cmd.kind = FGFX_NEMAP_CMD_LINE;
        if (nemap_transform_is_identity(adapter->state.transform))
          {
            cmd.x0 = op->u.line.x0;
            cmd.y0 = op->u.line.y0;
            cmd.x1 = op->u.line.x1;
            cmd.y1 = op->u.line.y1;
          }
        else
          {
            nemap_transform_point(adapter->state.transform,
                                  op->u.line.x0, op->u.line.y0,
                                  &cmd.x0, &cmd.y0);
            nemap_transform_point(adapter->state.transform,
                                  op->u.line.x1, op->u.line.y1,
                                  &cmd.x1, &cmd.y1);
          }
        cmd.color = nemap_apply_opacity(op->u.line.color,
                                        adapter->state.opacity,
                                        op->u.line.blend,
                                        FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.line.blend;
        break;

      case FGFX_CMD_LINE_STYLED:
        if (!nemap_line_styled_is_encodable(&op->u.line_styled.style,
                                            &adapter->backend->caps))
          {
            cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
            cmd.dst_rect = pass->bounds;
            break;
          }

        cmd.kind = FGFX_NEMAP_CMD_LINE_STYLED;
        if (nemap_transform_is_identity(adapter->state.transform))
          {
            cmd.x0 = op->u.line_styled.x0;
            cmd.y0 = op->u.line_styled.y0;
            cmd.x1 = op->u.line_styled.x1;
            cmd.y1 = op->u.line_styled.y1;
          }
        else
          {
            nemap_transform_point(adapter->state.transform,
                                  op->u.line_styled.x0,
                                  op->u.line_styled.y0,
                                  &cmd.x0, &cmd.y0);
            nemap_transform_point(adapter->state.transform,
                                  op->u.line_styled.x1,
                                  op->u.line_styled.y1,
                                  &cmd.x1, &cmd.y1);
          }
        cmd.style = op->u.line_styled.style;
        cmd.color = nemap_apply_opacity(op->u.line_styled.color,
                                        adapter->state.opacity,
                                        op->u.line_styled.blend,
                                        FGFX_ALPHA_STRAIGHT);
        cmd.blend = op->u.line_styled.blend;
        break;

      case FGFX_CMD_GRADIENT_RECT:
        if (nemap_transform_is_identity(adapter->state.transform))
          {
            cmd.kind = FGFX_NEMAP_CMD_GRADIENT;
          }
        else
          {
            fgfx_transform2d_t inverse;

            if (fgfx_transform2d_invert(adapter->state.transform, &inverse))
              {
                cmd.kind = FGFX_NEMAP_CMD_GRADIENT_QUAD;
                cmd.transform = adapter->state.transform;
              }
            else
              {
                cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
                cmd.dst_rect = pass->bounds;
                break;
              }
          }
        cmd.dst_rect = op->u.gradient_rect.rect;
        cmd.c0 = nemap_apply_opacity(op->u.gradient_rect.c0,
                                     adapter->state.opacity,
                                     op->u.gradient_rect.blend,
                                     FGFX_ALPHA_STRAIGHT);
        cmd.c1 = nemap_apply_opacity(op->u.gradient_rect.c1,
                                     adapter->state.opacity,
                                     op->u.gradient_rect.blend,
                                     FGFX_ALPHA_STRAIGHT);
        cmd.vertical = op->u.gradient_rect.vertical;
        cmd.blend = op->u.gradient_rect.blend;
        break;

      case FGFX_CMD_BLIT:
        if (nemap_blit_is_encodable(op, &adapter->backend->caps))
          {
            if (nemap_transform_is_identity(adapter->state.transform))
              {
                cmd.kind = FGFX_NEMAP_CMD_BLIT;
                cmd.dst_rect = op->u.blit.dst_rect;
              }
            else
              {
                fgfx_transform2d_t inverse;
                fgfx_transform2d_t local_dst_to_src;

                if (!fgfx_transform2d_invert(adapter->state.transform,
                                             &inverse) ||
                    !nemap_blit_dst_to_src_transform(op->u.blit.src_rect,
                                                     op->u.blit.dst_rect,
                                                     &local_dst_to_src))
                  {
                    cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
                    cmd.dst_rect = pass->bounds;
                    break;
                  }

                cmd.kind = FGFX_NEMAP_CMD_BLIT_AFFINE;
                cmd.dst_rect = fgfx_transform2d_rect_bounds(
                    adapter->state.transform, op->u.blit.dst_rect);
                cmd.transform =
                  fgfx_transform2d_multiply(local_dst_to_src, inverse);
              }

            cmd.src = op->u.blit.src;
            cmd.src_rect = op->u.blit.src_rect;
            cmd.filter = op->u.blit.filter;
            cmd.blend = op->u.blit.blend;
            cmd.alpha_mode = op->u.blit.alpha_mode;
            cmd.opacity = adapter->state.opacity;
            break;
          }

        cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
        cmd.dst_rect = pass->bounds;
        break;

      case FGFX_CMD_BLIT_AFFINE:
        if (nemap_blit_affine_is_encodable(op, &adapter->backend->caps))
          {
            cmd.kind = FGFX_NEMAP_CMD_BLIT_AFFINE;
            cmd.src = op->u.blit_affine.src;
            cmd.src_rect = op->u.blit_affine.src_rect;
            cmd.dst_rect = op->u.blit_affine.dst_bounds;
            cmd.transform = op->u.blit_affine.dst_to_src;
            cmd.filter = op->u.blit_affine.filter;
            cmd.blend = op->u.blit_affine.blend;
            cmd.alpha_mode = op->u.blit_affine.alpha_mode;
            cmd.opacity = adapter->state.opacity;
            break;
          }

        cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
        cmd.dst_rect = pass->bounds;
        break;

      case FGFX_CMD_MASK_BLEND:
        {
          fgfx_transform2d_t inverse;
          fgfx_transform2d_t local_dst_to_mask;

          if (op->u.mask_blend.mask == NULL ||
              op->u.mask_blend.mask->format != FGFX_FORMAT_A8)
            {
              cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
              cmd.dst_rect = pass->bounds;
              break;
            }

          cmd.kind = FGFX_NEMAP_CMD_MASK_BLEND;
          cmd.mask = op->u.mask_blend.mask;
          cmd.src_rect = op->u.mask_blend.mask_rect;
          cmd.transform = fgfx_transform2d_identity();
          if (nemap_transform_is_identity(adapter->state.transform))
            {
              cmd.dst_rect = op->u.mask_blend.dst_rect;
            }
          else if (fgfx_transform2d_invert(adapter->state.transform,
                                           &inverse) &&
                   nemap_blit_dst_to_src_transform(
                     op->u.mask_blend.mask_rect,
                     op->u.mask_blend.dst_rect,
                     &local_dst_to_mask))
            {
              cmd.dst_rect = fgfx_transform2d_rect_bounds(
                  adapter->state.transform, op->u.mask_blend.dst_rect);
              cmd.transform =
                fgfx_transform2d_multiply(local_dst_to_mask, inverse);
            }
          else
            {
              cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
              cmd.dst_rect = pass->bounds;
              break;
            }

          cmd.color = nemap_apply_opacity(op->u.mask_blend.color,
                                          adapter->state.opacity,
                                          op->u.mask_blend.blend,
                                          FGFX_ALPHA_STRAIGHT);
          cmd.blend = op->u.mask_blend.blend;
          break;
        }

      default:
        cmd.kind = FGFX_NEMAP_CMD_SOFTWARE_HANDOFF;
        cmd.dst_rect = pass->bounds;
        break;
    }

  nemap_push(adapter->buffer, &cmd);
  adapter->replay_index = op_index + 1u;
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t nemap_fallback_surface(
                             fgfx_plan_encoder_t *encoder,
                             uint32_t surface_index,
                             const fgfx_fallback_surface_t *surface,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan)
{
  struct nemap_encode_adapter_s *adapter = nemap_adapter(encoder);
  fgfx_nemap_cmd_t cmd;

  (void)surface_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMAP_CMD_FALLBACK_SURFACE;
  cmd.surface_id = surface->id;
  cmd.dst_rect = surface->bounds;
  cmd.format = surface->format;
  cmd.stride = surface->stride;
  cmd.estimated_bytes = surface->estimated_bytes;
  cmd.op_index = surface->producer_pass_index;
  nemap_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t nemap_composite(fgfx_plan_encoder_t *encoder,
                             uint32_t composite_index,
                             const fgfx_composite_t *composite,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan)
{
  struct nemap_encode_adapter_s *adapter = nemap_adapter(encoder);
  fgfx_nemap_cmd_t cmd;

  (void)composite_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMAP_CMD_COMPOSITE;
  cmd.surface_id = composite->source_surface_id;
  cmd.dst_rect = composite->target_bounds;
  cmd.blend = composite->blend;
  cmd.op_index = composite->insert_after_op;
  cmd.backend_kind = (uint32_t)composite->eligible_backend;
  nemap_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
  return FGFX_ENCODE_CONTINUE;
}

fgfx_status_t fgfx_nemap_encode_plan(fgfx_nemap_backend_t *backend,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_frame_plan_t *plan)
{
  struct nemap_encode_adapter_s adapter;
  fgfx_plan_encoder_t encoder;
  fgfx_status_t status;

  if (backend == NULL || list == NULL || target == NULL || plan == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(&adapter, 0, sizeof(adapter));
  adapter.backend = backend;
  adapter.buffer = backend->commands;

  memset(&encoder, 0, sizeof(encoder));
  encoder.userdata = &adapter;
  encoder.frame_begin = nemap_frame_begin;
  encoder.barrier = nemap_barrier;
  encoder.pass_begin = nemap_pass_begin;
  encoder.op = nemap_op;
  encoder.fallback_surface = nemap_fallback_surface;
  encoder.synthetic_composite = nemap_composite;

  status = fgfx_encode_frame_plan(&encoder, list, target, plan);
  if (status != FGFX_OK)
    {
      return status;
    }

  return backend->commands != NULL && backend->commands->overflow ?
         FGFX_ERR_OVERFLOW : FGFX_OK;
}

fgfx_status_t fgfx_nemap_submit_plan(
                                    fgfx_nemap_backend_t *backend,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_frame_plan_t *plan,
                                    fgfx_nemap_reg_write_t *stream_entries,
                                    size_t stream_capacity,
                                    bool wait_completion,
                                    uint32_t timeout_ms)
{
  fgfx_nemap_command_stream_t stream;
  fgfx_status_t status;

  if (backend == NULL || backend->commands == NULL ||
      backend->platform == NULL || stream_entries == NULL ||
      stream_capacity == 0u)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_nemap_cmd_buffer_clear(backend->commands);
  status = fgfx_nemap_encode_plan(backend, list, target, plan);
  if (status != FGFX_OK)
    {
      return status;
    }

  fgfx_nemap_command_stream_init(&stream, stream_entries, stream_capacity);
  status = fgfx_nemap_command_stream_bootstrap_pipeline(&stream);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_command_stream_encode_buffer(backend->platform,
                                                   backend->commands,
                                                   target, &stream);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_platform_submit_preflight(backend->platform,
                                                backend->profile);
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_command_stream_submit(backend->platform, &stream,
                                          wait_completion, timeout_ms);
}
