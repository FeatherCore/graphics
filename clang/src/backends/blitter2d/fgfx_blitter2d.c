/*
 * FGFX source note / FGFX 源码说明:
 * Non-submit command-encoder scaffold; it previews hardware-shaped packets only.
 * 非 submit 的命令编码 scaffold；这里只预览硬件形态的包。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "../../core/fgfx_internal.h"

#include <string.h>

static void blitter_mark_overflow(fgfx_blitter2d_cmd_buffer_t *buffer)
{
  fgfx_blitter2d_cmd_t cmd;

  if (buffer == NULL || buffer->overflow)
    {
      return;
    }

  memset(&cmd, 0, sizeof(cmd));
  cmd.kind = FGFX_BLITTER2D_CMD_OVERFLOW;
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

static void blitter_push(fgfx_blitter2d_cmd_buffer_t *buffer,
                         const fgfx_blitter2d_cmd_t *cmd)
{
  if (buffer == NULL || cmd == NULL || buffer->overflow)
    {
      return;
    }

  if (buffer->count >= buffer->capacity)
    {
      blitter_mark_overflow(buffer);
      return;
    }

  buffer->commands[buffer->count++] = *cmd;
}

static fgfx_caps_t blitter_get_caps(const fgfx_backend_t *backend)
{
  const fgfx_blitter2d_backend_t *blitter;
  fgfx_caps_t caps;

  memset(&caps, 0, sizeof(caps));
  if (backend == NULL)
    {
      return caps;
    }

  blitter = (const fgfx_blitter2d_backend_t *)backend->userdata;
  return blitter == NULL ? caps : blitter->caps;
}

static fgfx_status_t blitter_render(const fgfx_backend_t *backend,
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
       * Blitter2D-like is an encoder scaffold, not a drawable backend. Runtime
       * render calls therefore report unsupported ops instead of touching
       * target pixels.
       *
       * Blitter2D-like 是编码 scaffold，不是可绘制后端。因此 runtime render
       * 调用只报告 unsupported op，不修改目标像素。
       */
      memset(diag, 0, sizeof(*diag));
      diag->op_count = (uint32_t)list->count;
      diag->unsupported_ops = (uint32_t)list->count;
    }

  return FGFX_ERR_UNSUPPORTED;
}

static fgfx_status_t blitter_estimate(const fgfx_backend_t *backend,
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

  cost->gpu_cycles = (uint64_t)list->count * 32u + dirty_area * 2u;
  cost->bus_bytes_read = dirty_area *
    (target->format == FGFX_FORMAT_RGB565 ? 2u :
     target->format == FGFX_FORMAT_A8 ? 1u : 4u);
  cost->bus_bytes_written = cost->bus_bytes_read;
  cost->submit_count = list->count == 0 ? 0u :
                       plan->passes != NULL && plan->passes->count > 0 ?
                       (uint32_t)plan->passes->count : 1u;
  cost->barrier_count = plan->barriers == NULL ? 0u :
                        (uint32_t)plan->barriers->count;
  cost->command_bytes = (uint32_t)list->count * 16u;
  return FGFX_OK;
}

static bool blitter_blit_is_encodable(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL || !caps->blit)
    {
      return false;
    }

  if (cmd->u.blit.src == NULL)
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
}

void fgfx_blitter2d_cmd_buffer_init(fgfx_blitter2d_cmd_buffer_t *buffer,
                                    fgfx_blitter2d_cmd_t *commands,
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

void fgfx_blitter2d_cmd_buffer_clear(fgfx_blitter2d_cmd_buffer_t *buffer)
{
  if (buffer != NULL)
    {
      buffer->count = 0;
      buffer->overflow = false;
    }
}

void fgfx_blitter2d_backend_init(fgfx_blitter2d_backend_t *backend,
                                 fgfx_blitter2d_cmd_buffer_t *commands,
                                 fgfx_caps_t caps)
{
  if (backend == NULL)
    {
      return;
    }

  memset(backend, 0, sizeof(*backend));
  backend->caps = caps;
  backend->commands = commands;
  backend->backend.name = "fgfx-blitter2d-c";
  backend->backend.userdata = backend;
  backend->backend.get_caps = blitter_get_caps;
  backend->backend.render = blitter_render;
  backend->backend.estimate = blitter_estimate;
}

const fgfx_backend_t *fgfx_blitter2d_backend_as_backend(
                                 const fgfx_blitter2d_backend_t *backend)
{
  return backend == NULL ? NULL : &backend->backend;
}

struct blitter2d_encode_adapter_s
{
  fgfx_blitter2d_cmd_buffer_t *buffer;
  fgfx_blitter2d_backend_t *backend;
};

static struct blitter2d_encode_adapter_s *blitter_adapter(
                                      fgfx_plan_encoder_t *encoder)
{
  return encoder == NULL ? NULL :
    (struct blitter2d_encode_adapter_s *)encoder->userdata;
}

static fgfx_encode_result_t blitter_barrier(fgfx_plan_encoder_t *encoder,
                                  uint32_t pass_index,
                                  uint32_t barrier_index,
                                  fgfx_barrier_op_t op,
                                  const fgfx_display_list_t *list,
                                  const fgfx_surface_t *target,
                                  const fgfx_frame_plan_t *plan)
{
  struct blitter2d_encode_adapter_s *adapter = blitter_adapter(encoder);
  fgfx_blitter2d_cmd_t out;

  (void)pass_index;
  (void)list;
  (void)target;
  (void)plan;
  memset(&out, 0, sizeof(out));
  out.kind = FGFX_BLITTER2D_CMD_BARRIER;
  out.op_index = barrier_index;
  out.barrier = op;
  blitter_push(adapter == NULL ? NULL : adapter->buffer, &out);
  return FGFX_ENCODE_CONTINUE;
}

static fgfx_encode_result_t blitter_pass_begin(fgfx_plan_encoder_t *encoder,
                                     uint32_t pass_index,
                                     const fgfx_render_pass_t *pass,
                                     const fgfx_display_list_t *list,
                                     const fgfx_surface_t *target,
                                     const fgfx_frame_plan_t *plan)
{
  struct blitter2d_encode_adapter_s *adapter = blitter_adapter(encoder);
  fgfx_blitter2d_cmd_t out;

  (void)pass_index;
  (void)list;
  (void)target;
  (void)plan;
  if (pass->kind != FGFX_RENDER_PASS_SOFTWARE &&
      pass->kind != FGFX_RENDER_PASS_UNSUPPORTED)
    {
      return FGFX_ENCODE_CONTINUE;
    }

  memset(&out, 0, sizeof(out));
  out.kind = pass->kind == FGFX_RENDER_PASS_UNSUPPORTED ?
             FGFX_BLITTER2D_CMD_UNSUPPORTED :
             FGFX_BLITTER2D_CMD_SOFTWARE_HANDOFF;
  out.op_index = pass->first_op;
  out.op_count = pass->op_count;
  out.dst_rect = pass->bounds;
  blitter_push(adapter == NULL ? NULL : adapter->buffer, &out);
  return FGFX_ENCODE_PASS_CONSUMED;
}

static fgfx_encode_result_t blitter_op(fgfx_plan_encoder_t *encoder,
                             uint32_t pass_index,
                             uint32_t op_index,
                             const fgfx_render_pass_t *pass,
                             const fgfx_display_list_t *list,
                             const fgfx_surface_t *target,
                             const fgfx_frame_plan_t *plan)
{
  struct blitter2d_encode_adapter_s *adapter = blitter_adapter(encoder);
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  fgfx_blitter2d_cmd_t out;

  (void)pass_index;
  (void)plan;
  if (adapter == NULL || commands == NULL || op_index >= list->count)
    {
      return FGFX_ENCODE_CONTINUE;
    }

  memset(&out, 0, sizeof(out));
  out.op_index = op_index;
  out.op_count = 1;

  switch (commands[op_index].kind)
    {
      case FGFX_CMD_CLEAR:
        out.kind = FGFX_BLITTER2D_CMD_FILL;
        out.dst_rect = (fgfx_rect_t){0, 0, (int32_t)target->width,
                                     (int32_t)target->height};
        out.color = commands[op_index].u.clear.color;
        out.blend = FGFX_BLEND_REPLACE;
        break;

      case FGFX_CMD_FILL_RECT:
        out.kind = FGFX_BLITTER2D_CMD_FILL;
        out.dst_rect = commands[op_index].u.fill_rect.rect;
        out.color = commands[op_index].u.fill_rect.color;
        out.blend = commands[op_index].u.fill_rect.blend;
        break;

      case FGFX_CMD_BLIT:
        if (blitter_blit_is_encodable(&commands[op_index],
                                      &adapter->backend->caps))
          {
            out.kind = FGFX_BLITTER2D_CMD_BLIT;
            out.src = commands[op_index].u.blit.src;
            out.src_rect = commands[op_index].u.blit.src_rect;
            out.dst_rect = commands[op_index].u.blit.dst_rect;
            out.blend = commands[op_index].u.blit.blend;
            out.filter = commands[op_index].u.blit.filter;
            break;
          }

        out.kind = FGFX_BLITTER2D_CMD_SOFTWARE_HANDOFF;
        out.dst_rect = pass->bounds;
        break;

      default:
        out.kind = FGFX_BLITTER2D_CMD_SOFTWARE_HANDOFF;
        out.dst_rect = pass->bounds;
        break;
    }

  blitter_push(adapter->buffer, &out);
  return FGFX_ENCODE_CONTINUE;
}

fgfx_status_t fgfx_blitter2d_encode_plan(
                                 fgfx_blitter2d_backend_t *backend,
                                 const fgfx_display_list_t *list,
                                 const fgfx_surface_t *target,
                                 const fgfx_frame_plan_t *plan)
{
  struct blitter2d_encode_adapter_s adapter;
  fgfx_plan_encoder_t encoder;
  fgfx_status_t status;

  if (backend == NULL || list == NULL || target == NULL || plan == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (plan->passes == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(&adapter, 0, sizeof(adapter));
  adapter.buffer = backend->commands;
  adapter.backend = backend;

  memset(&encoder, 0, sizeof(encoder));
  encoder.userdata = &adapter;
  encoder.barrier = blitter_barrier;
  encoder.pass_begin = blitter_pass_begin;
  encoder.op = blitter_op;

  status = fgfx_encode_frame_plan(&encoder, list, target, plan);
  if (status != FGFX_OK)
    {
      return status;
    }

  return backend->commands != NULL && backend->commands->overflow ?
         FGFX_ERR_OVERFLOW : FGFX_OK;
}
