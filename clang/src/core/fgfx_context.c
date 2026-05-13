/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_context_internal.h"

#include <string.h>

int fgfx_context_bytes_per_pixel(fgfx_format_t format)
{
  switch (format)
    {
      case FGFX_FORMAT_RGBA8888:
      case FGFX_FORMAT_ARGB8888:
        return 4;
      case FGFX_FORMAT_RGB565:
        return 2;
      case FGFX_FORMAT_A8:
        return 1;
      default:
        return 0;
    }
}

void fgfx_context_init(fgfx_context_t *ctx)
{
  if (ctx == NULL)
    {
      return;
    }

  memset(ctx, 0, sizeof(*ctx));
  ctx->backend = fgfx_soft_backend();
}

fgfx_status_t fgfx_context_render(fgfx_context_t *ctx,
                                  const fgfx_display_list_t *list,
                                  fgfx_surface_t *target)
{
  fgfx_status_t ret;

  if (ctx == NULL || ctx->backend == NULL || ctx->backend->render == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(&ctx->diag, 0, sizeof(ctx->diag));
  ret = ctx->backend->render(ctx->backend, list, target, &ctx->diag);
  return ret;
}

void fgfx_layer_workspace_init(fgfx_layer_workspace_t *workspace,
                               void *pixels,
                               size_t pixel_capacity)
{
  if (workspace == NULL)
    {
      return;
    }

  memset(workspace, 0, sizeof(*workspace));
  workspace->pixels = (uint8_t *)pixels;
  workspace->pixel_capacity = pixel_capacity;
}

fgfx_status_t fgfx_context_render_with_workspace(
                                  fgfx_context_t *ctx,
                                  const fgfx_display_list_t *list,
                                  fgfx_surface_t *target,
                                  fgfx_layer_workspace_t *workspace)
{
  fgfx_status_t ret;

  if (ctx == NULL || ctx->backend == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (ctx->backend != fgfx_soft_backend())
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  memset(&ctx->diag, 0, sizeof(ctx->diag));
  ret = fgfx_soft_render_range_with_workspace(list, 0,
                                              list == NULL ? 0 : list->count,
                                              target, &ctx->diag,
                                              workspace);
  return ret;
}

void fgfx_executor_workspace_init(fgfx_executor_workspace_t *workspace,
                                  void *scratch, size_t scratch_size)
{
  if (workspace == NULL)
    {
      return;
    }

  memset(workspace, 0, sizeof(*workspace));
  workspace->scratch = (uint8_t *)scratch;
  workspace->scratch_size = scratch_size;
}

void fgfx_executor_workspace_set_cache(fgfx_executor_workspace_t *workspace,
                                       fgfx_fallback_cache_t *cache)
{
  if (workspace != NULL)
    {
      workspace->fallback_cache = cache;
    }
}

void fgfx_executor_workspace_set_layer_workspace(
                                       fgfx_executor_workspace_t *workspace,
                                       fgfx_layer_workspace_t *layer_workspace)
{
  if (workspace != NULL)
    {
      workspace->layer_workspace = layer_workspace;
    }
}

bool fgfx_display_list_has_layer(const fgfx_display_list_t *list)
{
  const fgfx_command_t *commands;
  size_t i;

  if (list == NULL)
    {
      return false;
    }

  commands = (const fgfx_command_t *)list->commands;
  for (i = 0; i < list->count; i++)
    {
      if (commands[i].kind == FGFX_CMD_BEGIN_LAYER ||
          commands[i].kind == FGFX_CMD_END_LAYER)
        {
          return true;
        }
    }

  return false;
}

bool fgfx_context_surface_valid(const fgfx_surface_t *surface)
{
  int bpp;

  if (surface == NULL || surface->width == 0u || surface->height == 0u ||
      surface->pixels == NULL)
    {
      return false;
    }

  bpp = fgfx_context_bytes_per_pixel(surface->format);
  if (bpp <= 0)
    {
      return false;
    }

  if (surface->stride < surface->width * (uint32_t)bpp)
    {
      return false;
    }

  if (surface->depth != NULL && surface->depth_stride < surface->width)
    {
      return false;
    }

  if (surface->stencil != NULL && surface->stencil_stride < surface->width)
    {
      return false;
    }

  return true;
}
