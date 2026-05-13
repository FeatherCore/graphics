/*
 * FGFX source note / FGFX 源码说明:
 * Non-submit command-encoder scaffold; it previews hardware-shaped packets only.
 * 非 submit 的命令编码 scaffold；这里只预览硬件形态的包。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "../../core/fgfx_internal.h"

#include <string.h>

static void nema_mark_overflow(fgfx_nema_cmd_buffer_t *buffer)
{
  fgfx_nema_cmd_t cmd;

  if (buffer == NULL || buffer->overflow)
    {
      return;
    }

  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMA_CMD_OVERFLOW;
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

static void nema_push(fgfx_nema_cmd_buffer_t *buffer,
                      const fgfx_nema_cmd_t *cmd)
{
  if (buffer == NULL || cmd == NULL || buffer->overflow)
    {
      return;
    }

  if (buffer->count >= buffer->capacity)
    {
      nema_mark_overflow(buffer);
      return;
    }

  buffer->commands[buffer->count++] = *cmd;
}

static fgfx_caps_t nema_get_caps(const fgfx_backend_t *backend)
{
  const fgfx_nema_backend_t *nema;
  fgfx_caps_t caps;

  memset(&caps, 0, sizeof(caps));
  if (backend == NULL)
    {
      return caps;
    }

  nema = (const fgfx_nema_backend_t *)backend->userdata;
  return nema == NULL ? caps : nema->caps;
}

static fgfx_status_t nema_render(const fgfx_backend_t *backend,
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
       * Nema-like mirrors a richer command-list shape but still has no real
       * submit path. Render remains unsupported so soft stays the pixel oracle.
       *
       * Nema-like 只镜像更丰富的 command-list 形态，仍然没有真实 submit 路径。
       * render 保持 unsupported，确保 soft 仍是像素 oracle。
       */
      memset(diag, 0, sizeof(*diag));
      diag->op_count = (uint32_t)list->count;
      diag->unsupported_ops = (uint32_t)list->count;
    }

  return FGFX_ERR_UNSUPPORTED;
}

static fgfx_status_t nema_estimate(const fgfx_backend_t *backend,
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

static bool nema_blit_is_encodable(const fgfx_command_t *cmd,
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

  return cmd->u.blit.filter == FGFX_FILTER_NEAREST ?
         caps->filter_nearest : caps->filter_bilinear;
}

static bool nema_blit_affine_is_encodable(const fgfx_command_t *cmd,
                                          const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL || !caps->blit ||
      !caps->blit_affine || cmd->u.blit_affine.src == NULL)
    {
      return false;
    }

  return cmd->u.blit_affine.filter == FGFX_FILTER_NEAREST ?
         caps->filter_nearest : caps->filter_bilinear;
}

void fgfx_nema_cmd_buffer_init(fgfx_nema_cmd_buffer_t *buffer,
                               fgfx_nema_cmd_t *commands,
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

void fgfx_nema_cmd_buffer_clear(fgfx_nema_cmd_buffer_t *buffer)
{
  if (buffer != NULL)
    {
      buffer->count = 0;
      buffer->overflow = false;
    }
}

void fgfx_nema_backend_init(fgfx_nema_backend_t *backend,
                            fgfx_nema_cmd_buffer_t *commands,
                            fgfx_caps_t caps)
{
  if (backend == NULL)
    {
      return;
    }

  memset(backend, 0, sizeof(*backend));
  backend->caps = caps;
  backend->commands = commands;
  backend->backend.name = "fgfx-nema-c";
  backend->backend.userdata = backend;
  backend->backend.get_caps = nema_get_caps;
  backend->backend.render = nema_render;
  backend->backend.estimate = nema_estimate;
}

const fgfx_backend_t *fgfx_nema_backend_as_backend(
                            const fgfx_nema_backend_t *backend)
{
  return backend == NULL ? NULL : &backend->backend;
}

struct nema_encode_adapter_s
{
  fgfx_nema_backend_t *backend;
  fgfx_nema_cmd_buffer_t *buffer;
};

static struct nema_encode_adapter_s *nema_adapter(
                                      fgfx_plan_encoder_t *encoder)
{
  return encoder == NULL ? NULL :
    (struct nema_encode_adapter_s *)encoder->userdata;
}

static fgfx_encode_result_t nema_frame_begin(fgfx_plan_encoder_t *encoder,
                                      const fgfx_display_list_t *list,
                                      const fgfx_surface_t *target,
                                      const fgfx_frame_plan_t *plan)
{
  struct nema_encode_adapter_s *adapter = nema_adapter(encoder);
  fgfx_nema_cmd_t cmd;

  (void)list;
  (void)plan;
  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMA_CMD_SET_TARGET;
  cmd.dst_rect = (fgfx_rect_t){0, 0, (int32_t)target->width,
                               (int32_t)target->height};
  cmd.format = target->format;
  cmd.stride = target->stride;
  nema_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t nema_barrier(fgfx_plan_encoder_t *encoder,
                                  uint32_t pass_index,
                                  uint32_t barrier_index,
                                  fgfx_barrier_op_t op,
                                  const fgfx_display_list_t *list,
                                  const fgfx_surface_t *target,
                                  const fgfx_frame_plan_t *plan)
{
  struct nema_encode_adapter_s *adapter = nema_adapter(encoder);
  fgfx_nema_cmd_t cmd;

  (void)pass_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMA_CMD_BARRIER;
  cmd.op_index = barrier_index;
  cmd.barrier = op;
  nema_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t nema_pass_begin(fgfx_plan_encoder_t *encoder,
                                     uint32_t pass_index,
                                     const fgfx_render_pass_t *pass,
                                     const fgfx_display_list_t *list,
                                     const fgfx_surface_t *target,
                                     const fgfx_frame_plan_t *plan)
{
  struct nema_encode_adapter_s *adapter = nema_adapter(encoder);
  fgfx_nema_cmd_t cmd;

  (void)pass_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&cmd, 0, sizeof(cmd));

  if (pass->kind == FGFX_RENDER_PASS_SOFTWARE)
    {
      cmd.kind = FGFX_NEMA_CMD_SOFTWARE_HANDOFF;
      cmd.op_index = pass->first_op;
      cmd.op_count = pass->op_count;
      cmd.dst_rect = pass->bounds;
      nema_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
      return FGFX_ENCODE_PASS_CONSUMED;
    }

  if (pass->kind == FGFX_RENDER_PASS_UNSUPPORTED)
    {
      cmd.kind = FGFX_NEMA_CMD_UNSUPPORTED;
      cmd.op_index = pass->first_op;
      cmd.op_count = pass->op_count;
      cmd.dst_rect = pass->bounds;
      nema_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
      return FGFX_ENCODE_PASS_CONSUMED;
    }

  cmd.kind = FGFX_NEMA_CMD_SET_CLIP;
  cmd.rect = pass->bounds;
  nema_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t nema_op(fgfx_plan_encoder_t *encoder,
                             uint32_t pass_index,
                             uint32_t op_index,
                             const fgfx_render_pass_t *pass,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan)
{
  struct nema_encode_adapter_s *adapter = nema_adapter(encoder);
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  const fgfx_command_t *op;
  fgfx_nema_cmd_t cmd;

  (void)pass_index;
  (void)plan;
  if (adapter == NULL || commands == NULL || op_index >= list->count)
    {
      return FGFX_ENCODE_CONTINUE;
    }

  op = &commands[op_index];
  memset(&cmd, 0, sizeof(cmd));
  cmd.op_index = op_index;
  cmd.op_count = 1;

  switch (op->kind)
    {
      case FGFX_CMD_CLEAR:
        cmd.kind = FGFX_NEMA_CMD_FILL;
        cmd.dst_rect = (fgfx_rect_t){0, 0, (int32_t)target->width,
                                     (int32_t)target->height};
        cmd.color = op->u.clear.color;
        cmd.blend = FGFX_BLEND_REPLACE;
        break;

      case FGFX_CMD_FILL_RECT:
        cmd.kind = FGFX_NEMA_CMD_FILL;
        cmd.dst_rect = op->u.fill_rect.rect;
        cmd.color = op->u.fill_rect.color;
        cmd.blend = op->u.fill_rect.blend;
        break;

      case FGFX_CMD_STROKE_RECT:
        cmd.kind = FGFX_NEMA_CMD_STROKE_RECT;
        cmd.dst_rect = op->u.stroke_rect.rect;
        cmd.thickness = op->u.stroke_rect.thickness;
        cmd.color = op->u.stroke_rect.color;
        cmd.blend = op->u.stroke_rect.blend;
        break;

      case FGFX_CMD_LINE:
        cmd.kind = FGFX_NEMA_CMD_LINE;
        cmd.x0 = op->u.line.x0;
        cmd.y0 = op->u.line.y0;
        cmd.x1 = op->u.line.x1;
        cmd.y1 = op->u.line.y1;
        cmd.color = op->u.line.color;
        cmd.blend = op->u.line.blend;
        break;

      case FGFX_CMD_GRADIENT_RECT:
        cmd.kind = FGFX_NEMA_CMD_GRADIENT;
        cmd.dst_rect = op->u.gradient_rect.rect;
        cmd.c0 = op->u.gradient_rect.c0;
        cmd.c1 = op->u.gradient_rect.c1;
        cmd.vertical = op->u.gradient_rect.vertical;
        cmd.blend = op->u.gradient_rect.blend;
        break;

      case FGFX_CMD_BLIT:
        if (nema_blit_is_encodable(op, &adapter->backend->caps))
          {
            cmd.kind = FGFX_NEMA_CMD_BLIT;
            cmd.src = op->u.blit.src;
            cmd.src_rect = op->u.blit.src_rect;
            cmd.dst_rect = op->u.blit.dst_rect;
            cmd.filter = op->u.blit.filter;
            cmd.blend = op->u.blit.blend;
            cmd.alpha_mode = op->u.blit.alpha_mode;
            break;
          }

        cmd.kind = FGFX_NEMA_CMD_SOFTWARE_HANDOFF;
        cmd.dst_rect = pass->bounds;
        break;

      case FGFX_CMD_BLIT_AFFINE:
        if (nema_blit_affine_is_encodable(op, &adapter->backend->caps))
          {
            cmd.kind = FGFX_NEMA_CMD_BLIT_AFFINE;
            cmd.src = op->u.blit_affine.src;
            cmd.src_rect = op->u.blit_affine.src_rect;
            cmd.dst_rect = op->u.blit_affine.dst_bounds;
            cmd.transform = op->u.blit_affine.dst_to_src;
            cmd.filter = op->u.blit_affine.filter;
            cmd.blend = op->u.blit_affine.blend;
            cmd.alpha_mode = op->u.blit_affine.alpha_mode;
            break;
          }

        cmd.kind = FGFX_NEMA_CMD_SOFTWARE_HANDOFF;
        cmd.dst_rect = pass->bounds;
        break;

      case FGFX_CMD_MASK_BLEND:
        cmd.kind = FGFX_NEMA_CMD_MASK_BLEND;
        cmd.mask = op->u.mask_blend.mask;
        cmd.src_rect = op->u.mask_blend.mask_rect;
        cmd.dst_rect = op->u.mask_blend.dst_rect;
        cmd.color = op->u.mask_blend.color;
        cmd.blend = op->u.mask_blend.blend;
        break;

      default:
        cmd.kind = FGFX_NEMA_CMD_SOFTWARE_HANDOFF;
        cmd.dst_rect = pass->bounds;
        break;
    }

  nema_push(adapter->buffer, &cmd);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t nema_fallback_surface(
                             fgfx_plan_encoder_t *encoder,
                             uint32_t surface_index,
                             const fgfx_fallback_surface_t *surface,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan)
{
  struct nema_encode_adapter_s *adapter = nema_adapter(encoder);
  fgfx_nema_cmd_t cmd;

  (void)surface_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMA_CMD_FALLBACK_SURFACE;
  cmd.surface_id = surface->id;
  cmd.dst_rect = surface->bounds;
  cmd.format = surface->format;
  cmd.stride = surface->stride;
  cmd.estimated_bytes = surface->estimated_bytes;
  cmd.op_index = surface->producer_pass_index;
  nema_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t nema_composite(fgfx_plan_encoder_t *encoder,
                             uint32_t composite_index,
                             const fgfx_composite_t *composite,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan)
{
  struct nema_encode_adapter_s *adapter = nema_adapter(encoder);
  fgfx_nema_cmd_t cmd;

  (void)composite_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_NEMA_CMD_COMPOSITE;
  cmd.surface_id = composite->source_surface_id;
  cmd.dst_rect = composite->target_bounds;
  cmd.blend = composite->blend;
  cmd.op_index = composite->insert_after_op;
  cmd.backend_kind = (uint32_t)composite->eligible_backend;
  nema_push(adapter == NULL ? NULL : adapter->buffer, &cmd);
  return FGFX_ENCODE_CONTINUE;
}

fgfx_status_t fgfx_nema_encode_plan(fgfx_nema_backend_t *backend,
                                    const fgfx_display_list_t *list,
                                    const fgfx_surface_t *target,
                                    const fgfx_frame_plan_t *plan)
{
  struct nema_encode_adapter_s adapter;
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
  encoder.frame_begin = nema_frame_begin;
  encoder.barrier = nema_barrier;
  encoder.pass_begin = nema_pass_begin;
  encoder.op = nema_op;
  encoder.fallback_surface = nema_fallback_surface;
  encoder.synthetic_composite = nema_composite;

  status = fgfx_encode_frame_plan(&encoder, list, target, plan);
  if (status != FGFX_OK)
    {
      return status;
    }

  return backend->commands != NULL && backend->commands->overflow ?
         FGFX_ERR_OVERFLOW : FGFX_OK;
}
