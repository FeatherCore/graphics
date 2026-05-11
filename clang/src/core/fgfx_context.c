#include "fgfx_internal.h"

#include <string.h>

static int context_bytes_per_pixel(fgfx_format_t format)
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

static bool fgfx_display_list_has_layer(const fgfx_display_list_t *list)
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

static bool fgfx_context_surface_valid(const fgfx_surface_t *surface)
{
  int bpp;

  if (surface == NULL || surface->width == 0u || surface->height == 0u ||
      surface->pixels == NULL)
    {
      return false;
    }

  bpp = context_bytes_per_pixel(surface->format);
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

static fgfx_status_t fgfx_frame_graph_validate_basic(
                                  const fgfx_frame_graph_t *graph);

static bool fgfx_frame_graph_surface_alias(const fgfx_surface_t *a,
                                           const fgfx_surface_t *b)
{
  if (a == NULL || b == NULL)
    {
      return false;
    }

  if (a->resource_id != 0u && b->resource_id != 0u)
    {
      return a->resource_id == b->resource_id;
    }

  return a->pixels != NULL && a->pixels == b->pixels &&
         a->width == b->width && a->height == b->height &&
         a->stride == b->stride && a->format == b->format;
}

static bool fgfx_frame_graph_surface_alias_is_anonymous(
                                           const fgfx_surface_t *a,
                                           const fgfx_surface_t *b)
{
  return fgfx_frame_graph_surface_alias(a, b) &&
         (a == NULL || b == NULL || a->resource_id == 0u ||
          b->resource_id == 0u);
}

static const fgfx_surface_t *fgfx_frame_graph_material_surface(
                                  const fgfx_material_t *material)
{
  if (material == NULL)
    {
      return NULL;
    }

  switch (material->mode)
    {
      case FGFX_MATERIAL_TEXTURED:
      case FGFX_MATERIAL_TEXTURED_VERTEX_COLOR:
        return material->texture == NULL ? NULL : material->texture->surface;
      default:
        return NULL;
    }
}

typedef fgfx_status_t (*fgfx_frame_graph_source_fn)(
                                  const fgfx_surface_t *surface,
                                  uint32_t command_kind,
                                  void *userdata);

static fgfx_status_t fgfx_frame_graph_for_each_command_source(
                                  const fgfx_command_t *command,
                                  fgfx_frame_graph_source_fn fn,
                                  void *userdata)
{
  const fgfx_surface_t *surface = NULL;

  if (command == NULL || fn == NULL)
    {
      return FGFX_OK;
    }

  switch (command->kind)
    {
      case FGFX_CMD_BLIT:
        surface = command->u.blit.src;
        break;

      case FGFX_CMD_BLIT_AFFINE:
        surface = command->u.blit_affine.src;
        break;

      case FGFX_CMD_MASK_BLEND:
        surface = command->u.mask_blend.mask;
        break;

      case FGFX_CMD_DRAW_VERTICES:
        surface = command->u.draw_vertices.texture;
        break;

      case FGFX_CMD_DRAW_MESH:
        surface = command->u.draw_mesh.texture;
        break;

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        surface = command->u.draw_vertices_transform.texture;
        break;

      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        surface = command->u.draw_mesh_transform.texture;
        break;

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        surface = command->u.draw_vertex_array.texture;
        break;

      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        surface = command->u.draw_vertex_array_transform.texture;
        break;

      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        surface = fgfx_frame_graph_material_surface(
                    command->u.draw_vertices_material.material);
        break;

      case FGFX_CMD_DRAW_MESH_MATERIAL:
        surface = fgfx_frame_graph_material_surface(
                    command->u.draw_mesh_material.material);
        break;

      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        surface = fgfx_frame_graph_material_surface(
                    command->u.draw_vertices_material_transform.material);
        break;

      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        surface = fgfx_frame_graph_material_surface(
                    command->u.draw_mesh_material_transform.material);
        break;

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        surface = fgfx_frame_graph_material_surface(
                    command->u.draw_vertex_array_material.material);
        break;

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        surface = fgfx_frame_graph_material_surface(
                    command->u.draw_vertex_array_material_transform.material);
        break;

      default:
        break;
    }

  if (surface == NULL)
    {
      return FGFX_OK;
    }

  return fn(surface, (uint32_t)command->kind, userdata);
}

static void fgfx_frame_graph_hazard_stats_reset(
                                  fgfx_frame_graph_stats_t *stats)
{
  if (stats == NULL)
    {
      return;
    }

  stats->resource_read_count = 0u;
  stats->resource_write_count = 0u;
  stats->same_pass_feedback_count = 0u;
  stats->future_feedback_count = 0u;
  stats->stale_feedback_count = 0u;
  stats->anonymous_feedback_count = 0u;
  stats->hazard_count = 0u;
  stats->hazard_overflow = false;
}

static void fgfx_frame_graph_plan_hazard_stats_reset(
                                  fgfx_frame_graph_plan_stats_t *stats)
{
  if (stats == NULL)
    {
      return;
    }

  stats->resource_read_count = 0u;
  stats->resource_write_count = 0u;
  stats->same_pass_feedback_count = 0u;
  stats->future_feedback_count = 0u;
  stats->stale_feedback_count = 0u;
  stats->anonymous_feedback_count = 0u;
  stats->hazard_count = 0u;
  stats->hazard_overflow = false;
}

static void fgfx_frame_graph_stats_add_hazards(
                                  fgfx_frame_graph_stats_t *dst,
                                  const fgfx_frame_graph_stats_t *src)
{
  if (dst == NULL || src == NULL)
    {
      return;
    }

  dst->feedback_read_count += src->feedback_read_count;
  dst->resource_read_count += src->resource_read_count;
  dst->resource_write_count += src->resource_write_count;
  dst->same_pass_feedback_count += src->same_pass_feedback_count;
  dst->future_feedback_count += src->future_feedback_count;
  dst->stale_feedback_count += src->stale_feedback_count;
  dst->anonymous_feedback_count += src->anonymous_feedback_count;
  dst->hazard_count += src->hazard_count;
  dst->hazard_overflow = dst->hazard_overflow || src->hazard_overflow;
}

static void fgfx_frame_graph_plan_stats_add_hazards(
                                  fgfx_frame_graph_plan_stats_t *dst,
                                  const fgfx_frame_graph_stats_t *src)
{
  if (dst == NULL || src == NULL)
    {
      return;
    }

  dst->feedback_read_count += src->feedback_read_count;
  dst->resource_read_count += src->resource_read_count;
  dst->resource_write_count += src->resource_write_count;
  dst->same_pass_feedback_count += src->same_pass_feedback_count;
  dst->future_feedback_count += src->future_feedback_count;
  dst->stale_feedback_count += src->stale_feedback_count;
  dst->anonymous_feedback_count += src->anonymous_feedback_count;
  dst->hazard_count += src->hazard_count;
  dst->hazard_overflow = dst->hazard_overflow || src->hazard_overflow;
}

static fgfx_status_t fgfx_frame_graph_push_access(
                                  fgfx_frame_graph_hazard_plan_t *plan,
                                  fgfx_frame_graph_access_kind_t kind,
                                  size_t pass_index,
                                  size_t op_index,
                                  uint32_t command_kind,
                                  size_t target_pass_index,
                                  const fgfx_surface_t *surface,
                                  bool anonymous)
{
  fgfx_frame_graph_resource_access_t *access;

  if (plan == NULL)
    {
      return FGFX_OK;
    }

  if (plan->access_count >= plan->access_capacity || plan->accesses == NULL)
    {
      plan->access_overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  access = &plan->accesses[plan->access_count++];
  memset(access, 0, sizeof(*access));
  access->kind = kind;
  access->pass_index = (uint32_t)pass_index;
  access->op_index = (uint32_t)op_index;
  access->command_kind = command_kind;
  access->target_pass_index = target_pass_index > UINT32_MAX ?
                              UINT32_MAX : (uint32_t)target_pass_index;
  access->resource_id = surface == NULL ? 0u : surface->resource_id;
  access->generation = surface == NULL ? 0u : surface->generation;
  access->anonymous = anonymous;
  return FGFX_OK;
}

static fgfx_status_t fgfx_frame_graph_push_hazard(
                                  fgfx_frame_graph_hazard_plan_t *plan,
                                  fgfx_frame_graph_hazard_kind_t kind,
                                  size_t pass_index,
                                  size_t op_index,
                                  uint32_t command_kind,
                                  size_t target_pass_index,
                                  const fgfx_surface_t *source,
                                  const fgfx_surface_t *target,
                                  bool anonymous)
{
  fgfx_frame_graph_hazard_t *hazard;

  if (plan == NULL)
    {
      return FGFX_OK;
    }

  if (plan->hazard_count >= plan->hazard_capacity || plan->hazards == NULL)
    {
      plan->hazard_overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  hazard = &plan->hazards[plan->hazard_count++];
  memset(hazard, 0, sizeof(*hazard));
  hazard->kind = kind;
  hazard->pass_index = (uint32_t)pass_index;
  hazard->op_index = (uint32_t)op_index;
  hazard->command_kind = command_kind;
  hazard->target_pass_index = target_pass_index > UINT32_MAX ?
                              UINT32_MAX : (uint32_t)target_pass_index;
  hazard->resource_id = source == NULL ? 0u : source->resource_id;
  hazard->expected_generation = target == NULL ? 0u : target->generation;
  hazard->actual_generation = source == NULL ? 0u : source->generation;
  hazard->anonymous = anonymous;
  return FGFX_OK;
}

typedef struct
{
  const fgfx_frame_graph_t *graph;
  fgfx_frame_graph_hazard_plan_t *plan;
  fgfx_frame_graph_stats_t *stats;
  size_t pass_index;
  size_t op_index;
  bool failed;
  fgfx_status_t status;
} fgfx_frame_graph_source_context_t;

static fgfx_status_t fgfx_frame_graph_record_source(
                                  const fgfx_surface_t *source,
                                  uint32_t command_kind,
                                  void *userdata)
{
  fgfx_frame_graph_source_context_t *ctx =
    (fgfx_frame_graph_source_context_t *)userdata;
  bool matched = false;
  fgfx_status_t ret;
  size_t i;

  if (ctx == NULL || ctx->graph == NULL || source == NULL)
    {
      return FGFX_OK;
    }

  if (ctx->stats != NULL)
    {
      ctx->stats->resource_read_count++;
    }

  for (i = 0; i < ctx->graph->pass_count; i++)
    {
      const fgfx_surface_t *target = ctx->graph->passes[i].target;
      bool anonymous;

      if (!fgfx_frame_graph_surface_alias(source, target))
        {
          continue;
        }

      matched = true;
      anonymous = fgfx_frame_graph_surface_alias_is_anonymous(source, target);
      ret = fgfx_frame_graph_push_access(
              ctx->plan, FGFX_FRAME_GRAPH_ACCESS_SOURCE_READ,
              ctx->pass_index, ctx->op_index, command_kind, i, source,
              anonymous);
      if (ret != FGFX_OK)
        {
          ctx->failed = true;
          ctx->status = ret;
          return ret;
        }

      if (i == ctx->pass_index)
        {
          if (ctx->stats != NULL)
            {
              ctx->stats->same_pass_feedback_count++;
              ctx->stats->hazard_count++;
            }
          ret = fgfx_frame_graph_push_hazard(
                  ctx->plan, FGFX_FRAME_GRAPH_HAZARD_SAME_PASS_FEEDBACK,
                  ctx->pass_index, ctx->op_index, command_kind, i, source,
                  target, anonymous);
          ctx->failed = true;
          ctx->status = ret == FGFX_OK ? FGFX_ERR_UNSUPPORTED : ret;
          return ctx->status;
        }

      if (i > ctx->pass_index)
        {
          if (ctx->stats != NULL)
            {
              ctx->stats->future_feedback_count++;
              ctx->stats->hazard_count++;
            }
          ret = fgfx_frame_graph_push_hazard(
                  ctx->plan, FGFX_FRAME_GRAPH_HAZARD_FUTURE_PASS_READ,
                  ctx->pass_index, ctx->op_index, command_kind, i, source,
                  target, anonymous);
          ctx->failed = true;
          ctx->status = ret == FGFX_OK ? FGFX_ERR_UNSUPPORTED : ret;
          return ctx->status;
        }

      if (anonymous)
        {
          if (ctx->stats != NULL)
            {
              ctx->stats->feedback_read_count++;
              ctx->stats->anonymous_feedback_count++;
            }
          continue;
        }

      if (source->generation != target->generation)
        {
          if (ctx->stats != NULL)
            {
              ctx->stats->stale_feedback_count++;
              ctx->stats->hazard_count++;
            }
          ret = fgfx_frame_graph_push_hazard(
                  ctx->plan, FGFX_FRAME_GRAPH_HAZARD_STALE_GENERATION,
                  ctx->pass_index, ctx->op_index, command_kind, i, source,
                  target, false);
          ctx->failed = true;
          ctx->status = ret == FGFX_OK ? FGFX_ERR_UNSUPPORTED : ret;
          return ctx->status;
        }

      if (ctx->stats != NULL)
        {
          ctx->stats->feedback_read_count++;
        }
    }

  if (!matched)
    {
      ret = fgfx_frame_graph_push_access(
              ctx->plan, FGFX_FRAME_GRAPH_ACCESS_SOURCE_READ,
              ctx->pass_index, ctx->op_index, command_kind, UINT32_MAX,
              source, source->resource_id == 0u);
      if (ret != FGFX_OK)
        {
          ctx->failed = true;
          ctx->status = ret;
          return ret;
        }
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_frame_graph_analyze_hazards_range(
                                  fgfx_frame_graph_hazard_plan_t *plan,
                                  const fgfx_frame_graph_t *graph,
                                  size_t first_pass,
                                  size_t pass_count,
                                  fgfx_frame_graph_stats_t *stats)
{
  size_t i;

  if (graph == NULL || graph->passes == NULL ||
      first_pass > graph->pass_count ||
      pass_count > graph->pass_count - first_pass)
    {
      return FGFX_ERR_INVALID;
    }

  if (plan != NULL)
    {
      plan->access_count = 0u;
      plan->hazard_count = 0u;
      plan->access_overflow = false;
      plan->hazard_overflow = false;
    }

  if (stats != NULL)
    {
      fgfx_frame_graph_hazard_stats_reset(stats);
    }

  for (i = first_pass; i < first_pass + pass_count; i++)
    {
      const fgfx_frame_graph_pass_t *pass = &graph->passes[i];
      const fgfx_command_t *commands;
      fgfx_status_t ret;
      size_t op_index;

      if (pass->target != NULL)
        {
          if (stats != NULL)
            {
              stats->resource_write_count++;
            }
          ret = fgfx_frame_graph_push_access(
                  plan, FGFX_FRAME_GRAPH_ACCESS_TARGET_WRITE, i,
                  UINT32_MAX, 0u, i, pass->target,
                  pass->target->resource_id == 0u);
          if (ret != FGFX_OK)
            {
              if (stats != NULL)
                {
                  stats->hazard_overflow = true;
                }
              return ret;
            }
        }

      if (pass->list == NULL || pass->list->commands == NULL)
        {
          continue;
        }

      commands = (const fgfx_command_t *)pass->list->commands;
      for (op_index = 0; op_index < pass->list->count; op_index++)
        {
          fgfx_frame_graph_source_context_t source_ctx;

          memset(&source_ctx, 0, sizeof(source_ctx));
          source_ctx.graph = graph;
          source_ctx.plan = plan;
          source_ctx.stats = stats;
          source_ctx.pass_index = i;
          source_ctx.op_index = op_index;
          source_ctx.status = FGFX_OK;

          ret = fgfx_frame_graph_for_each_command_source(
                  &commands[op_index], fgfx_frame_graph_record_source,
                  &source_ctx);
          if (ret != FGFX_OK || source_ctx.failed)
            {
              if (stats != NULL && (ret == FGFX_ERR_OVERFLOW ||
                                    source_ctx.status == FGFX_ERR_OVERFLOW))
                {
                  stats->hazard_overflow = true;
                }
              return source_ctx.failed ? source_ctx.status : ret;
            }
        }
    }

  return FGFX_OK;
}

void fgfx_frame_graph_hazard_plan_init(
                                  fgfx_frame_graph_hazard_plan_t *plan,
                                  fgfx_frame_graph_resource_access_t *accesses,
                                  size_t access_capacity,
                                  fgfx_frame_graph_hazard_t *hazards,
                                  size_t hazard_capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->accesses = accesses;
  plan->access_capacity = access_capacity;
  plan->hazards = hazards;
  plan->hazard_capacity = hazard_capacity;
}

fgfx_status_t fgfx_frame_graph_analyze_hazards_prepared(
                                  fgfx_frame_graph_hazard_plan_t *plan,
                                  const fgfx_frame_graph_t *graph)
{
  fgfx_status_t ret;
  fgfx_frame_graph_stats_t stats;

  if (plan == NULL || graph == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  ret = fgfx_frame_graph_validate_basic(graph);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  memset(&stats, 0, sizeof(stats));
  return fgfx_frame_graph_analyze_hazards_range(plan, graph, 0,
                                                graph->pass_count, &stats);
}

static fgfx_status_t fgfx_frame_graph_validate_basic(
                                  const fgfx_frame_graph_t *graph)
{
  if (graph == NULL || graph->passes == NULL || graph->pass_count == 0)
    {
      return FGFX_ERR_INVALID;
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_frame_graph_validate_pass(
                                  const fgfx_frame_graph_t *graph,
                                  size_t pass_index)
{
  const fgfx_frame_graph_pass_t *pass;

  if (fgfx_frame_graph_validate_basic(graph) != FGFX_OK ||
      pass_index >= graph->pass_count)
    {
      return FGFX_ERR_INVALID;
    }

  pass = &graph->passes[pass_index];
  if (pass->target == NULL || pass->list == NULL ||
      pass->list->commands == NULL ||
      !fgfx_context_surface_valid(pass->target))
    {
      return FGFX_ERR_INVALID;
    }

  if (fgfx_display_list_has_layer(pass->list) &&
      pass->layer_workspace == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  return fgfx_frame_graph_analyze_hazards_range(NULL, graph, pass_index, 1,
                                                NULL);
}

fgfx_status_t fgfx_frame_graph_validate(const fgfx_frame_graph_t *graph)
{
  size_t i;

  if (fgfx_frame_graph_validate_basic(graph) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  for (i = 0; i < graph->pass_count; i++)
    {
      fgfx_status_t ret = fgfx_frame_graph_validate_pass(graph, i);
      if (ret != FGFX_OK)
        {
          return ret;
        }
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_context_render_frame_graph(fgfx_context_t *ctx,
                                              fgfx_frame_graph_t *graph)
{
  fgfx_status_t ret;
  size_t i;

  if (ctx == NULL || graph == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(&graph->stats, 0, sizeof(graph->stats));
  if (fgfx_frame_graph_validate_basic(graph) != FGFX_OK)
    {
      graph->stats.validation_failure_count++;
      return FGFX_ERR_INVALID;
    }

  graph->stats.pass_count = (uint32_t)graph->pass_count;

  for (i = 0; i < graph->pass_count; i++)
    {
      fgfx_frame_graph_pass_t *pass = &graph->passes[i];

      if (pass->prepare != NULL)
        {
          ret = pass->prepare(graph, i, pass, pass->userdata);
          if (ret != FGFX_OK)
            {
              graph->stats.validation_failure_count++;
              return ret;
            }
        }

      ret = fgfx_frame_graph_validate_pass(graph, i);
      if (ret != FGFX_OK)
        {
          graph->stats.validation_failure_count++;
          return ret;
        }

      {
        fgfx_frame_graph_stats_t hazard_stats;

        memset(&hazard_stats, 0, sizeof(hazard_stats));
        ret = fgfx_frame_graph_analyze_hazards_range(NULL, graph, i, 1,
                                                     &hazard_stats);
        if (ret != FGFX_OK)
          {
            graph->stats.validation_failure_count++;
            fgfx_frame_graph_stats_add_hazards(&graph->stats, &hazard_stats);
            return ret;
          }
        fgfx_frame_graph_stats_add_hazards(&graph->stats, &hazard_stats);
      }

      if (pass->layer_workspace != NULL)
        {
          ret = fgfx_context_render_with_workspace(ctx, pass->list,
                                                   pass->target,
                                                   pass->layer_workspace);
        }
      else
        {
          ret = fgfx_context_render(ctx, pass->list, pass->target);
        }

      if (ret != FGFX_OK)
        {
          return ret;
        }

      graph->stats.rendered_pass_count++;
      if (fgfx_surface_has_resource_identity(pass->target))
        {
          graph->stats.generation_sync_count++;
        }

      if (pass->complete != NULL)
        {
          ret = pass->complete(graph, i, pass, pass->userdata);
          if (ret != FGFX_OK)
            {
              return ret;
            }
        }
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_frame_graph_plan_validate_storage(
                                      const fgfx_frame_graph_plan_t *plan,
                                      const fgfx_frame_graph_t *graph)
{
  size_t i;

  if (plan == NULL || graph == NULL || plan->passes == NULL ||
      plan->capacity < graph->pass_count)
    {
      return FGFX_ERR_INVALID;
    }

  for (i = 0; i < graph->pass_count; i++)
    {
      if (plan->passes[i].plan == NULL)
        {
          return FGFX_ERR_INVALID;
        }
    }

  return FGFX_OK;
}

static void fgfx_frame_graph_plan_stats_add(
                                      fgfx_frame_graph_plan_stats_t *stats,
                                      const fgfx_frame_plan_t *pass_plan)
{
  if (stats == NULL || pass_plan == NULL)
    {
      return;
    }

  stats->barrier_count += pass_plan->stats.barrier_count;
  stats->submit_count += pass_plan->stats.submit_count;
  stats->fallback_surface_count += pass_plan->stats.fallback_surface_count;
  stats->synthetic_composite_count +=
    pass_plan->stats.synthetic_composite_count;
  stats->cost.cpu_cycles += pass_plan->cost.cpu_cycles;
  stats->cost.gpu_cycles += pass_plan->cost.gpu_cycles;
  stats->cost.bus_bytes_read += pass_plan->cost.bus_bytes_read;
  stats->cost.bus_bytes_written += pass_plan->cost.bus_bytes_written;
  stats->cost.submit_count += pass_plan->cost.submit_count;
  stats->cost.barrier_count += pass_plan->cost.barrier_count;
  stats->cost.temporary_bytes += pass_plan->cost.temporary_bytes;
  stats->cost.command_bytes += pass_plan->cost.command_bytes;
  stats->cost.cache_flush_bytes += pass_plan->cost.cache_flush_bytes;
  stats->cost.cache_invalidate_bytes +=
    pass_plan->cost.cache_invalidate_bytes;
  stats->cost.quality_loss += pass_plan->cost.quality_loss;
  stats->outcomes.native_hardware += pass_plan->outcomes.native_hardware;
  stats->outcomes.decomposed_hardware +=
    pass_plan->outcomes.decomposed_hardware;
  stats->outcomes.convert_then_hardware +=
    pass_plan->outcomes.convert_then_hardware;
  stats->outcomes.software_fallback +=
    pass_plan->outcomes.software_fallback;
  stats->outcomes.software_op += pass_plan->outcomes.software_op;
  stats->outcomes.unsupported += pass_plan->outcomes.unsupported;
  stats->dirty_overflow = stats->dirty_overflow ||
                          pass_plan->stats.dirty_overflow;
  stats->tile_overflow = stats->tile_overflow ||
                         pass_plan->stats.tile_overflow;
  stats->barrier_overflow = stats->barrier_overflow ||
                            pass_plan->stats.barrier_overflow;
  stats->pass_overflow = stats->pass_overflow ||
                         pass_plan->stats.pass_overflow;
  stats->fallback_surface_overflow = stats->fallback_surface_overflow ||
                                     pass_plan->stats.fallback_surface_overflow;
  stats->synthetic_composite_overflow =
    stats->synthetic_composite_overflow ||
    pass_plan->stats.synthetic_composite_overflow;
}

void fgfx_frame_graph_plan_init(fgfx_frame_graph_plan_t *plan,
                                fgfx_frame_graph_pass_plan_t *passes,
                                size_t capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->passes = passes;
  plan->capacity = capacity;
}

void fgfx_frame_graph_plan_set_hazard_plan(
                                  fgfx_frame_graph_plan_t *plan,
                                  fgfx_frame_graph_hazard_plan_t *hazards)
{
  if (plan != NULL)
    {
      plan->hazards = hazards;
    }
}

static void fgfx_frame_graph_barrier_plan_clear(
                                  fgfx_frame_graph_barrier_plan_t *plan)
{
  if (plan == NULL)
    {
      return;
    }

  plan->transition_count = 0u;
  plan->transition_overflow = false;
  fgfx_barrier_plan_clear(&plan->barriers);
}

void fgfx_frame_graph_barrier_plan_init(
                                fgfx_frame_graph_barrier_plan_t *plan,
                                fgfx_frame_graph_resource_transition_t *transitions,
                                size_t transition_capacity,
                                fgfx_barrier_op_t *barrier_ops,
                                size_t barrier_capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->transitions = transitions;
  plan->transition_capacity = transition_capacity;
  fgfx_barrier_plan_init(&plan->barriers, barrier_ops, barrier_capacity);
}

void fgfx_frame_graph_plan_set_barrier_plan(
                                  fgfx_frame_graph_plan_t *plan,
                                  fgfx_frame_graph_barrier_plan_t *barriers)
{
  if (plan != NULL)
    {
      plan->graph_barriers = barriers;
    }
}

static uint32_t fgfx_frame_graph_completed_access(
                                  const fgfx_frame_graph_plan_t *plan,
                                  uint32_t pass_index)
{
  if (plan == NULL || pass_index >= plan->count ||
      plan->passes == NULL || plan->passes[pass_index].plan == NULL)
    {
      return 0u;
    }

  return plan->passes[pass_index].plan->planned_surface_state &
         (FGFX_SURFACE_CPU_READ | FGFX_SURFACE_CPU_WRITE |
          FGFX_SURFACE_GPU_READ | FGFX_SURFACE_GPU_WRITE |
          FGFX_SURFACE_DISPLAY_READ);
}

static fgfx_render_pass_kind_t fgfx_frame_graph_render_pass_kind_for_op(
                                  const fgfx_frame_plan_t *plan,
                                  uint32_t op_index)
{
  size_t i;

  if (plan == NULL || plan->passes == NULL ||
      plan->passes->passes == NULL || op_index == UINT32_MAX)
    {
      return FGFX_RENDER_PASS_SOFTWARE;
    }

  for (i = 0; i < plan->passes->count; i++)
    {
      const fgfx_render_pass_t *pass = &plan->passes->passes[i];
      uint32_t end = pass->first_op + pass->op_count;

      if (op_index >= pass->first_op && op_index < end)
        {
          return pass->kind;
        }
    }

  return FGFX_RENDER_PASS_SOFTWARE;
}

static uint32_t fgfx_frame_graph_desired_source_access(
                                  const fgfx_frame_graph_plan_t *plan,
                                  const fgfx_frame_graph_resource_access_t *access)
{
  fgfx_render_pass_kind_t kind;

  if (plan == NULL || access == NULL || access->pass_index >= plan->count ||
      plan->passes == NULL || plan->passes[access->pass_index].plan == NULL)
    {
      return FGFX_SURFACE_CPU_READ;
    }

  kind = fgfx_frame_graph_render_pass_kind_for_op(
           plan->passes[access->pass_index].plan, access->op_index);
  return kind == FGFX_RENDER_PASS_NATIVE ? FGFX_SURFACE_GPU_READ :
                                           FGFX_SURFACE_CPU_READ;
}

static fgfx_status_t fgfx_frame_graph_push_transition(
                                  fgfx_frame_graph_barrier_plan_t *plan,
                                  const fgfx_frame_graph_resource_access_t *access,
                                  size_t access_index,
                                  uint32_t desired_access,
                                  uint32_t completed_access,
                                  size_t barrier_first,
                                  size_t barrier_count)
{
  fgfx_frame_graph_resource_transition_t *transition;

  if (plan == NULL || access == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (plan->transitions == NULL ||
      plan->transition_count >= plan->transition_capacity)
    {
      plan->transition_overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  transition = &plan->transitions[plan->transition_count++];
  memset(transition, 0, sizeof(*transition));
  transition->pass_index = access->pass_index;
  transition->access_index = (uint32_t)access_index;
  transition->target_pass_index = access->target_pass_index;
  transition->resource_id = access->resource_id;
  transition->generation = access->generation;
  transition->desired_access = desired_access;
  transition->completed_access = completed_access;
  transition->barrier_first = (uint32_t)barrier_first;
  transition->barrier_count = (uint32_t)barrier_count;
  transition->anonymous = access->anonymous;
  return FGFX_OK;
}

static fgfx_status_t fgfx_frame_graph_replay_resource_state(
                                  fgfx_surface_t *surface,
                                  const fgfx_frame_graph_t *graph,
                                  const fgfx_frame_graph_plan_t *plan,
                                  size_t target_pass_index,
                                  size_t before_access_index)
{
  size_t i;

  if (surface == NULL || graph == NULL || plan == NULL ||
      plan->hazards == NULL || target_pass_index >= graph->pass_count)
    {
      return FGFX_ERR_INVALID;
    }

  *surface = *graph->passes[target_pass_index].target;
  for (i = 0; i < before_access_index && i < plan->hazards->access_count; i++)
    {
      const fgfx_frame_graph_resource_access_t *access =
        &plan->hazards->accesses[i];

      if (access->target_pass_index != target_pass_index)
        {
          continue;
        }

      if (access->kind == FGFX_FRAME_GRAPH_ACCESS_TARGET_WRITE)
        {
          uint32_t completed =
            fgfx_frame_graph_completed_access(plan, access->pass_index);
          if (completed != 0u)
            {
              fgfx_surface_commit(surface, completed);
            }
        }
      else
        {
          fgfx_barrier_op_t ignored_ops[8];
          fgfx_barrier_plan_t ignored;
          uint32_t desired =
            fgfx_frame_graph_desired_source_access(plan, access);

          fgfx_barrier_plan_init(&ignored, ignored_ops,
                                 sizeof(ignored_ops) / sizeof(ignored_ops[0]));
          fgfx_surface_prepare(surface, desired, &ignored);
        }
    }

  return FGFX_OK;
}

static void fgfx_frame_graph_plan_stats_add_graph_barriers(
                                  fgfx_frame_graph_plan_stats_t *stats,
                                  const fgfx_frame_graph_barrier_plan_t *plan)
{
  if (stats == NULL || plan == NULL)
    {
      return;
    }

  stats->graph_barrier_count += (uint32_t)plan->barriers.count;
  stats->resource_transition_count += (uint32_t)plan->transition_count;
  stats->graph_barrier_overflow =
    stats->graph_barrier_overflow || plan->transition_overflow ||
    plan->barriers.overflow;
}

static void fgfx_frame_graph_stats_add_graph_barriers(
                                  fgfx_frame_graph_stats_t *stats,
                                  const fgfx_frame_graph_barrier_plan_t *plan)
{
  if (stats == NULL || plan == NULL)
    {
      return;
    }

  stats->graph_barrier_count += (uint32_t)plan->barriers.count;
  stats->resource_transition_count += (uint32_t)plan->transition_count;
  stats->graph_barrier_overflow =
    stats->graph_barrier_overflow || plan->transition_overflow ||
    plan->barriers.overflow;
}

fgfx_status_t fgfx_frame_graph_build_barriers_prepared(
                                fgfx_frame_graph_barrier_plan_t *barriers,
                                const fgfx_frame_graph_t *graph,
                                const fgfx_frame_graph_plan_t *plan)
{
  size_t i;

  if (barriers == NULL || graph == NULL || plan == NULL ||
      plan->hazards == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_frame_graph_barrier_plan_clear(barriers);

  for (i = 0; i < plan->hazards->access_count; i++)
    {
      const fgfx_frame_graph_resource_access_t *access =
        &plan->hazards->accesses[i];
      size_t first = barriers->barriers.count;
      fgfx_status_t ret;

      if (access->kind == FGFX_FRAME_GRAPH_ACCESS_TARGET_WRITE)
        {
          uint32_t completed =
            fgfx_frame_graph_completed_access(plan, access->pass_index);

          ret = fgfx_frame_graph_push_transition(barriers, access, i, 0u,
                                                 completed, first, 0u);
          if (ret != FGFX_OK)
            {
              return ret;
            }
          continue;
        }

      if (access->target_pass_index == UINT32_MAX)
        {
          continue;
        }

      if (access->target_pass_index >= graph->pass_count ||
          access->target_pass_index >= access->pass_index)
        {
          return FGFX_ERR_UNSUPPORTED;
        }

      {
        fgfx_surface_t surface_copy;
        uint32_t desired = fgfx_frame_graph_desired_source_access(plan,
                                                                  access);

        ret = fgfx_frame_graph_replay_resource_state(
                &surface_copy, graph, plan, access->target_pass_index, i);
        if (ret != FGFX_OK)
          {
            return ret;
          }

        ret = fgfx_surface_prepare(&surface_copy, desired,
                                   &barriers->barriers);
        if (ret != FGFX_OK)
          {
            return ret;
          }

        if (barriers->barriers.overflow)
          {
            return FGFX_ERR_OVERFLOW;
          }

        ret = fgfx_frame_graph_push_transition(
                barriers, access, i, desired, 0u, first,
                barriers->barriers.count - first);
        if (ret != FGFX_OK)
          {
            return ret;
          }
      }
    }

  return barriers->transition_overflow || barriers->barriers.overflow ?
         FGFX_ERR_OVERFLOW : FGFX_OK;
}

fgfx_status_t fgfx_frame_graph_plan_build_prepared(
                                      fgfx_frame_graph_plan_t *plan,
                                      const fgfx_frame_graph_t *graph,
                                      const fgfx_backend_t *backend,
                                      const fgfx_tile_policy_t *policy)
{
  fgfx_status_t ret;
  size_t i;

  if (plan == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(&plan->stats, 0, sizeof(plan->stats));
  fgfx_frame_graph_plan_hazard_stats_reset(&plan->stats);
  plan->count = 0;

  ret = fgfx_frame_graph_validate_basic(graph);
  if (ret != FGFX_OK ||
      fgfx_frame_graph_plan_validate_storage(plan, graph) != FGFX_OK)
    {
      plan->stats.validation_failure_count++;
      return FGFX_ERR_INVALID;
    }

  if (plan->graph_barriers != NULL && plan->hazards == NULL)
    {
      plan->stats.validation_failure_count++;
      return FGFX_ERR_INVALID;
    }

  plan->stats.pass_count = (uint32_t)graph->pass_count;
  {
    fgfx_frame_graph_stats_t hazard_stats;

    memset(&hazard_stats, 0, sizeof(hazard_stats));
    ret = fgfx_frame_graph_analyze_hazards_range(plan->hazards, graph, 0,
                                                 graph->pass_count,
                                                 &hazard_stats);
    fgfx_frame_graph_plan_stats_add_hazards(&plan->stats, &hazard_stats);
    if (ret != FGFX_OK)
      {
        plan->stats.validation_failure_count++;
        return ret;
      }
  }

  for (i = 0; i < graph->pass_count; i++)
    {
      const fgfx_frame_graph_pass_t *pass = &graph->passes[i];
      fgfx_frame_plan_t *pass_plan = plan->passes[i].plan;

      ret = fgfx_frame_graph_validate_pass(graph, i);
      if (ret != FGFX_OK)
        {
          plan->stats.validation_failure_count++;
          return ret;
        }

      ret = fgfx_frame_plan_build(pass_plan, pass->list, pass->target,
                                  backend, policy);
      if (ret != FGFX_OK)
        {
          plan->stats.validation_failure_count++;
          return ret;
        }

      plan->count++;
      plan->stats.planned_pass_count++;
      fgfx_frame_graph_plan_stats_add(&plan->stats, pass_plan);
    }

  if (plan->graph_barriers != NULL)
    {
      ret = fgfx_frame_graph_build_barriers_prepared(plan->graph_barriers,
                                                     graph, plan);
      fgfx_frame_graph_plan_stats_add_graph_barriers(
        &plan->stats, plan->graph_barriers);
      if (ret != FGFX_OK)
        {
          plan->stats.validation_failure_count++;
          return ret;
        }
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_context_render_frame_graph_planned(
                                      fgfx_context_t *ctx,
                                      fgfx_frame_graph_t *graph,
                                      fgfx_frame_graph_plan_t *plan,
                                      const fgfx_backend_t *backend,
                                      const fgfx_tile_policy_t *policy)
{
  fgfx_status_t ret;
  size_t i;

  if (ctx == NULL || graph == NULL || plan == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(&graph->stats, 0, sizeof(graph->stats));
  memset(&plan->stats, 0, sizeof(plan->stats));
  fgfx_frame_graph_hazard_stats_reset(&graph->stats);
  fgfx_frame_graph_plan_hazard_stats_reset(&plan->stats);
  plan->count = 0;
  if (plan->hazards != NULL)
    {
      plan->hazards->access_count = 0u;
      plan->hazards->hazard_count = 0u;
      plan->hazards->access_overflow = false;
      plan->hazards->hazard_overflow = false;
    }

  ret = fgfx_frame_graph_validate_basic(graph);
  if (ret != FGFX_OK ||
      fgfx_frame_graph_plan_validate_storage(plan, graph) != FGFX_OK)
    {
      graph->stats.validation_failure_count++;
      plan->stats.validation_failure_count++;
      return FGFX_ERR_INVALID;
    }

  if (plan->graph_barriers != NULL && plan->hazards == NULL)
    {
      graph->stats.validation_failure_count++;
      plan->stats.validation_failure_count++;
      return FGFX_ERR_INVALID;
    }

  graph->stats.pass_count = (uint32_t)graph->pass_count;
  plan->stats.pass_count = (uint32_t)graph->pass_count;

  for (i = 0; i < graph->pass_count; i++)
    {
      fgfx_frame_graph_pass_t *pass = &graph->passes[i];
      fgfx_frame_plan_t *pass_plan = plan->passes[i].plan;

      if (pass->prepare != NULL)
        {
          ret = pass->prepare(graph, i, pass, pass->userdata);
          if (ret != FGFX_OK)
            {
              graph->stats.validation_failure_count++;
              plan->stats.validation_failure_count++;
              return ret;
            }
        }

      ret = fgfx_frame_graph_validate_pass(graph, i);
      if (ret != FGFX_OK)
        {
          graph->stats.validation_failure_count++;
          plan->stats.validation_failure_count++;
          return ret;
        }

      {
        fgfx_frame_graph_stats_t hazard_stats;

        memset(&hazard_stats, 0, sizeof(hazard_stats));
        ret = fgfx_frame_graph_analyze_hazards_range(NULL, graph, i, 1,
                                                     &hazard_stats);
        fgfx_frame_graph_stats_add_hazards(&graph->stats, &hazard_stats);
        fgfx_frame_graph_plan_stats_add_hazards(&plan->stats, &hazard_stats);
        if (ret != FGFX_OK)
          {
            graph->stats.validation_failure_count++;
            plan->stats.validation_failure_count++;
            return ret;
          }
      }

      ret = fgfx_frame_plan_build(pass_plan, pass->list, pass->target,
                                  backend, policy);
      if (ret != FGFX_OK)
        {
          plan->stats.validation_failure_count++;
          return ret;
        }

      plan->count++;
      plan->stats.planned_pass_count++;
      fgfx_frame_graph_plan_stats_add(&plan->stats, pass_plan);

      if (pass->layer_workspace != NULL)
        {
          ret = fgfx_context_render_with_workspace(ctx, pass->list,
                                                   pass->target,
                                                   pass->layer_workspace);
        }
      else
        {
          ret = fgfx_context_render(ctx, pass->list, pass->target);
        }

      if (ret != FGFX_OK)
        {
          return ret;
        }

      graph->stats.rendered_pass_count++;
      plan->stats.rendered_pass_count++;
      if (fgfx_surface_has_resource_identity(pass->target))
        {
          graph->stats.generation_sync_count++;
          plan->stats.generation_sync_count++;
        }

      if (pass->complete != NULL)
        {
          ret = pass->complete(graph, i, pass, pass->userdata);
          if (ret != FGFX_OK)
            {
              return ret;
            }
        }
    }

  if (plan->hazards != NULL)
    {
      ret = fgfx_frame_graph_analyze_hazards_range(plan->hazards, graph, 0,
                                                   graph->pass_count, NULL);
      if (ret != FGFX_OK)
        {
          plan->stats.validation_failure_count++;
          return ret;
        }
    }

  if (plan->graph_barriers != NULL)
    {
      ret = fgfx_frame_graph_build_barriers_prepared(plan->graph_barriers,
                                                     graph, plan);
      fgfx_frame_graph_stats_add_graph_barriers(&graph->stats,
                                                plan->graph_barriers);
      fgfx_frame_graph_plan_stats_add_graph_barriers(&plan->stats,
                                                     plan->graph_barriers);
      if (ret != FGFX_OK)
        {
          graph->stats.validation_failure_count++;
          plan->stats.validation_failure_count++;
          return ret;
        }
    }

  return FGFX_OK;
}

void fgfx_fallback_cache_init(fgfx_fallback_cache_t *cache,
                              fgfx_fallback_cache_entry_t *entries,
                              size_t entry_capacity,
                              void *pixels,
                              size_t pixel_capacity)
{
  if (cache == NULL)
    {
      return;
    }

  memset(cache, 0, sizeof(*cache));
  cache->entries = entries;
  cache->entry_capacity = entry_capacity;
  cache->pixels = (uint8_t *)pixels;
  cache->pixel_capacity = pixel_capacity;
  if (entries != NULL && entry_capacity > 0)
    {
      memset(entries, 0, entry_capacity * sizeof(entries[0]));
    }
}

void fgfx_fallback_cache_clear(fgfx_fallback_cache_t *cache)
{
  if (cache == NULL)
    {
      return;
    }

  if (cache->entries != NULL && cache->entry_capacity > 0)
    {
      memset(cache->entries, 0,
             cache->entry_capacity * sizeof(cache->entries[0]));
    }

  cache->entry_count = 0;
  cache->pixels_used = 0;
  cache->frame_counter = 0;
}

void fgfx_fallback_cache_invalidate_resource(fgfx_fallback_cache_t *cache,
                                             uint64_t resource_id)
{
  size_t i;

  if (cache == NULL || cache->entries == NULL || resource_id == 0u)
    {
      return;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      if (entry->valid && entry->dependent_resource_id == resource_id)
        {
          entry->valid = false;
        }
    }
}

void fgfx_fallback_cache_set_policy(fgfx_fallback_cache_t *cache,
                                    const fgfx_cache_policy_t *policy)
{
  if (cache == NULL)
    {
      return;
    }

  if (policy == NULL)
    {
      cache->has_policy = false;
      memset(&cache->policy, 0, sizeof(cache->policy));
      return;
    }

  cache->has_policy = true;
  cache->policy = *policy;
}

static bool fgfx_cacheable_surface(const fgfx_fallback_surface_t *surface)
{
  return surface != NULL &&
         surface->cache_key_stable &&
         (surface->cache_hint == FGFX_FALLBACK_CACHE_STATIC_COMMAND ||
          surface->cache_hint ==
          FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT) &&
         surface->cache_key != 0;
}

typedef enum
{
  FGFX_CACHE_STORE_FAILED,
  FGFX_CACHE_STORE_STORED,
  FGFX_CACHE_STORE_EVICTED,
  FGFX_CACHE_STORE_POLICY_BYPASS,
  FGFX_CACHE_STORE_POLICY_REJECT,
  FGFX_CACHE_STORE_POLICY_PINNED_SKIP,
  FGFX_CACHE_STORE_POLICY_BUDGET_FAILURE
} fgfx_cache_store_result_t;

static bool fgfx_fallback_cache_policy_applies(
                                      const fgfx_fallback_cache_t *cache)
{
  return cache != NULL && cache->has_policy &&
         cache->policy.cache_class == FGFX_CACHE_CLASS_FALLBACK_SURFACE;
}

static size_t fgfx_fallback_cache_entry_budget(
                                      const fgfx_fallback_cache_t *cache)
{
  if (!fgfx_fallback_cache_policy_applies(cache) ||
      cache->policy.entry_budget == 0)
    {
      return cache == NULL ? 0 : cache->entry_capacity;
    }

  return cache->policy.entry_budget < cache->entry_capacity ?
         cache->policy.entry_budget : cache->entry_capacity;
}

static size_t fgfx_fallback_cache_byte_budget(
                                      const fgfx_fallback_cache_t *cache)
{
  if (!fgfx_fallback_cache_policy_applies(cache) ||
      cache->policy.byte_budget == 0)
    {
      return cache == NULL ? 0 : cache->pixel_capacity;
    }

  return cache->policy.byte_budget < cache->pixel_capacity ?
         cache->policy.byte_budget : cache->pixel_capacity;
}

static void fgfx_fallback_cache_class_usage(
                                      const fgfx_fallback_cache_t *cache,
                                      fgfx_cache_class_t cache_class,
                                      size_t *count,
                                      size_t *bytes,
                                      size_t *pinned)
{
  size_t i;

  if (count != NULL)
    {
      *count = 0;
    }

  if (bytes != NULL)
    {
      *bytes = 0;
    }

  if (pinned != NULL)
    {
      *pinned = 0;
    }

  if (cache == NULL || cache->entries == NULL)
    {
      return;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      const fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      if (!entry->valid || entry->cache_class != cache_class)
        {
          continue;
        }

      if (count != NULL)
        {
          (*count)++;
        }

      if (bytes != NULL)
        {
          *bytes += entry->byte_size;
        }

      if (pinned != NULL &&
          entry->cache_priority == FGFX_CACHE_PRIORITY_PINNED)
        {
          (*pinned)++;
        }
    }
}

static bool fgfx_cache_entry_matches(
                           const fgfx_fallback_cache_entry_t *entry,
                           const fgfx_fallback_surface_t *surface)
{
  if (entry == NULL || surface == NULL || !entry->valid)
    {
      return false;
    }

  return entry->cache_key == surface->cache_key &&
         entry->cache_hint == surface->cache_hint &&
         entry->dependent_resource_id == surface->dependent_resource_id &&
         entry->bounds.x == surface->bounds.x &&
         entry->bounds.y == surface->bounds.y &&
         entry->bounds.w == surface->bounds.w &&
         entry->bounds.h == surface->bounds.h &&
         entry->format == surface->format &&
         entry->stride == surface->stride &&
         entry->byte_size == surface->estimated_bytes;
}

static fgfx_fallback_cache_entry_t *
fgfx_fallback_cache_lookup(fgfx_fallback_cache_t *cache,
                           const fgfx_fallback_surface_t *surface)
{
  size_t i;

  if (cache == NULL || !fgfx_cacheable_surface(surface))
    {
      return NULL;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      if (fgfx_cache_entry_matches(entry, surface))
        {
          entry->last_used_frame = cache->frame_counter;
          return entry;
        }
    }

  return NULL;
}

static fgfx_fallback_cache_entry_t *
fgfx_fallback_cache_select_store_entry(fgfx_fallback_cache_t *cache,
                                       size_t byte_size,
                                       bool *evicted)
{
  fgfx_fallback_cache_entry_t *best = NULL;
  uint32_t best_frame = 0;
  size_t i;

  if (evicted != NULL)
    {
      *evicted = false;
    }

  if (cache == NULL || cache->entries == NULL || cache->pixels == NULL ||
      cache->entry_capacity == 0 || byte_size > cache->pixel_capacity)
    {
      return NULL;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      if (!entry->valid && entry->byte_size >= byte_size)
        {
          return entry;
        }
    }

  if (cache->entry_count < cache->entry_capacity &&
      cache->pixels_used + byte_size <= cache->pixel_capacity)
    {
      fgfx_fallback_cache_entry_t *entry =
        &cache->entries[cache->entry_count++];
      entry->pixel_offset = cache->pixels_used;
      entry->byte_size = byte_size;
      cache->pixels_used += byte_size;
      return entry;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      if (!entry->valid || entry->byte_size < byte_size)
        {
          continue;
        }

      if (best == NULL || entry->last_used_frame < best_frame)
        {
          best = entry;
          best_frame = entry->last_used_frame;
        }
    }

  if (best != NULL && evicted != NULL)
    {
      *evicted = best->valid;
    }

  return best;
}

static fgfx_fallback_cache_entry_t *
fgfx_fallback_cache_select_policy_store_entry(
                                      fgfx_fallback_cache_t *cache,
                                      size_t byte_size,
                                      bool *evicted,
                                      fgfx_cache_store_result_t *failure)
{
  fgfx_fallback_cache_entry_t *best = NULL;
  uint32_t best_frame = 0;
  size_t class_count;
  size_t class_bytes;
  size_t pinned_count;
  size_t entry_budget;
  size_t byte_budget;
  size_t i;

  if (evicted != NULL)
    {
      *evicted = false;
    }

  if (failure != NULL)
    {
      *failure = FGFX_CACHE_STORE_FAILED;
    }

  if (cache == NULL || cache->entries == NULL || cache->pixels == NULL ||
      cache->entry_capacity == 0 || byte_size > cache->pixel_capacity)
    {
      return NULL;
    }

  if (!cache->policy.allow_store)
    {
      if (failure != NULL)
        {
          *failure = FGFX_CACHE_STORE_POLICY_BYPASS;
        }

      return NULL;
    }

  entry_budget = fgfx_fallback_cache_entry_budget(cache);
  byte_budget = fgfx_fallback_cache_byte_budget(cache);
  if (entry_budget == 0 || byte_size > byte_budget)
    {
      if (failure != NULL)
        {
          *failure = FGFX_CACHE_STORE_POLICY_BUDGET_FAILURE;
        }

      return NULL;
    }

  fgfx_fallback_cache_class_usage(cache, FGFX_CACHE_CLASS_FALLBACK_SURFACE,
                                  &class_count, &class_bytes,
                                  &pinned_count);

  if (class_count < entry_budget && class_bytes + byte_size <= byte_budget)
    {
      for (i = 0; i < cache->entry_count; i++)
        {
          fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
          if (!entry->valid && entry->byte_size >= byte_size)
            {
              return entry;
            }
        }

      if (cache->entry_count < cache->entry_capacity &&
          cache->pixels_used + byte_size <= cache->pixel_capacity)
        {
          fgfx_fallback_cache_entry_t *entry =
            &cache->entries[cache->entry_count++];
          entry->pixel_offset = cache->pixels_used;
          entry->byte_size = byte_size;
          cache->pixels_used += byte_size;
          return entry;
        }
    }

  if (!cache->policy.allow_evict)
    {
      if (failure != NULL)
        {
          *failure = FGFX_CACHE_STORE_POLICY_REJECT;
        }

      return NULL;
    }

  for (i = 0; i < cache->entry_count; i++)
    {
      fgfx_fallback_cache_entry_t *entry = &cache->entries[i];
      size_t next_count;
      size_t next_bytes;

      if (!entry->valid ||
          entry->cache_class != FGFX_CACHE_CLASS_FALLBACK_SURFACE ||
          entry->cache_priority == FGFX_CACHE_PRIORITY_PINNED ||
          entry->byte_size < byte_size)
        {
          continue;
        }

      next_count = class_count;
      next_bytes = class_bytes - entry->byte_size + byte_size;
      if (next_count > entry_budget || next_bytes > byte_budget)
        {
          continue;
        }

      if (best == NULL || entry->last_used_frame < best_frame)
        {
          best = entry;
          best_frame = entry->last_used_frame;
        }
    }

  if (best != NULL)
    {
      if (evicted != NULL)
        {
          *evicted = true;
        }

      return best;
    }

  if (failure != NULL)
    {
      *failure = pinned_count > 0 ? FGFX_CACHE_STORE_POLICY_PINNED_SKIP :
                                   FGFX_CACHE_STORE_POLICY_BUDGET_FAILURE;
    }

  return NULL;
}

static fgfx_cache_store_result_t fgfx_fallback_cache_store(
                                  fgfx_fallback_cache_t *cache,
                                  const fgfx_fallback_surface_t *surface,
                                  const fgfx_surface_t *temp)
{
  fgfx_fallback_cache_entry_t *entry;
  fgfx_cache_store_result_t failure = FGFX_CACHE_STORE_FAILED;
  fgfx_cache_priority_t priority = FGFX_CACHE_PRIORITY_NORMAL;
  bool evicted = false;

  if (cache == NULL || surface == NULL || temp == NULL ||
      !fgfx_cacheable_surface(surface))
    {
      return FGFX_CACHE_STORE_FAILED;
    }

  if (fgfx_fallback_cache_policy_applies(cache))
    {
      priority = cache->policy.default_priority;
      entry = fgfx_fallback_cache_select_policy_store_entry(
                                  cache, surface->estimated_bytes, &evicted,
                                  &failure);
    }
  else
    {
      entry = fgfx_fallback_cache_select_store_entry(cache,
                                                   surface->estimated_bytes,
                                                   &evicted);
    }

  if (entry == NULL)
    {
      return failure;
    }

  memcpy(cache->pixels + entry->pixel_offset, temp->pixels,
         surface->estimated_bytes);
  entry->valid = true;
  entry->cache_key = surface->cache_key;
  entry->cache_hint = surface->cache_hint;
  entry->bounds = surface->bounds;
  entry->format = surface->format;
  entry->stride = surface->stride;
  entry->byte_size = surface->estimated_bytes;
  entry->last_used_frame = cache->frame_counter;
  entry->dependent_resource_id = surface->dependent_resource_id;
  entry->cache_class = FGFX_CACHE_CLASS_FALLBACK_SURFACE;
  entry->cache_priority = priority;
  return evicted ? FGFX_CACHE_STORE_EVICTED : FGFX_CACHE_STORE_STORED;
}

static const fgfx_fallback_surface_t *
fgfx_find_fallback_surface(const fgfx_frame_plan_t *plan,
                           uint32_t pass_index)
{
  size_t i;

  if (plan->fallback_surfaces == NULL)
    {
      return NULL;
    }

  for (i = 0; i < plan->fallback_surfaces->count; i++)
    {
      const fgfx_fallback_surface_t *surface =
        &plan->fallback_surfaces->surfaces[i];
      if (surface->producer_pass_index == pass_index)
        {
          return surface;
        }
    }

  return NULL;
}

static const fgfx_composite_t *
fgfx_find_composite(const fgfx_frame_plan_t *plan, uint32_t surface_id)
{
  size_t i;

  if (plan->composites == NULL)
    {
      return NULL;
    }

  for (i = 0; i < plan->composites->count; i++)
    {
      const fgfx_composite_t *composite = &plan->composites->composites[i];
      if (composite->source_surface_id == surface_id)
        {
          return composite;
        }
    }

  return NULL;
}

static bool fgfx_pass_can_prerender(const fgfx_display_list_t *list,
                                    const fgfx_render_pass_t *pass)
{
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  const fgfx_command_t *cmd;

  if (pass->op_count != 1 || pass->first_op >= list->count)
    {
      return false;
    }

  cmd = &commands[pass->first_op];
  switch (cmd->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
      case FGFX_CMD_MASK_BLEND:
        return true;

      case FGFX_CMD_FILL_PATH:
        return cmd->u.fill_path.blend == FGFX_BLEND_SRC_OVER ||
               cmd->u.fill_path.blend == FGFX_BLEND_ADD;

      case FGFX_CMD_STROKE_PATH:
        return cmd->u.stroke_path.blend == FGFX_BLEND_SRC_OVER ||
               cmd->u.stroke_path.blend == FGFX_BLEND_ADD;

      case FGFX_CMD_BLIT_AFFINE:
        return cmd->u.blit_affine.blend == FGFX_BLEND_SRC_OVER ||
               cmd->u.blit_affine.blend == FGFX_BLEND_ADD;

      default:
        return false;
    }
}

static bool fgfx_pass_is_unsafe_prerender(const fgfx_display_list_t *list,
                                          const fgfx_render_pass_t *pass)
{
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  const fgfx_command_t *cmd;

  if (pass->op_count != 1 || pass->first_op >= list->count)
    {
      return false;
    }

  cmd = &commands[pass->first_op];
  return (cmd->kind == FGFX_CMD_FILL_PATH &&
          cmd->u.fill_path.blend == FGFX_BLEND_REPLACE) ||
         (cmd->kind == FGFX_CMD_STROKE_PATH &&
          cmd->u.stroke_path.blend == FGFX_BLEND_REPLACE) ||
         (cmd->kind == FGFX_CMD_BLIT_AFFINE &&
          cmd->u.blit_affine.blend == FGFX_BLEND_REPLACE);
}

static size_t fgfx_pass_path_point_count(const fgfx_display_list_t *list,
                                         const fgfx_render_pass_t *pass)
{
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  const fgfx_command_t *cmd;

  if (pass->op_count != 1 || pass->first_op >= list->count)
    {
      return 0;
    }

  cmd = &commands[pass->first_op];
  if (cmd->kind == FGFX_CMD_FILL_PATH)
    {
      return cmd->u.fill_path.point_count;
    }

  if (cmd->kind == FGFX_CMD_STROKE_PATH)
    {
      return cmd->u.stroke_path.point_count;
    }

  return 0;
}

static bool fgfx_pass_is_path_fallback(const fgfx_display_list_t *list,
                                       const fgfx_render_pass_t *pass)
{
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  const fgfx_command_t *cmd;

  if (pass->op_count != 1 || pass->first_op >= list->count)
    {
      return false;
    }

  cmd = &commands[pass->first_op];
  return cmd->kind == FGFX_CMD_FILL_PATH ||
         cmd->kind == FGFX_CMD_STROKE_PATH;
}

static size_t fgfx_align_up(size_t value, size_t align)
{
  size_t rem;

  if (align <= 1)
    {
      return value;
    }

  rem = value % align;
  return rem == 0 ? value : value + align - rem;
}

static fgfx_status_t fgfx_translate_fallback_command(
                                      const fgfx_display_list_t *list,
                                      const fgfx_render_pass_t *pass,
                                      fgfx_rect_t bounds,
                                      fgfx_point_t *point_storage,
                                      size_t point_capacity,
                                      fgfx_command_t *translated)
{
  const fgfx_command_t *commands = (const fgfx_command_t *)list->commands;
  size_t i;

  if (!fgfx_pass_can_prerender(list, pass) || translated == NULL)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  *translated = commands[pass->first_op];

  switch (translated->kind)
    {
      case FGFX_CMD_GRADIENT_RECT:
        translated->u.gradient_rect.rect.x -= bounds.x;
        translated->u.gradient_rect.rect.y -= bounds.y;
        translated->u.gradient_rect.blend = FGFX_BLEND_REPLACE;
        break;

      case FGFX_CMD_MASK_BLEND:
        translated->u.mask_blend.dst_rect.x -= bounds.x;
        translated->u.mask_blend.dst_rect.y -= bounds.y;
        translated->u.mask_blend.blend = FGFX_BLEND_REPLACE;
        break;

      case FGFX_CMD_BLIT_AFFINE:
        translated->u.blit_affine.dst_bounds.x -= bounds.x;
        translated->u.blit_affine.dst_bounds.y -= bounds.y;
        translated->u.blit_affine.dst_to_src.m02 =
          (int32_t)((int64_t)translated->u.blit_affine.dst_to_src.m02 +
                    (int64_t)translated->u.blit_affine.dst_to_src.m00 *
                    bounds.x +
                    (int64_t)translated->u.blit_affine.dst_to_src.m01 *
                    bounds.y);
        translated->u.blit_affine.dst_to_src.m12 =
          (int32_t)((int64_t)translated->u.blit_affine.dst_to_src.m12 +
                    (int64_t)translated->u.blit_affine.dst_to_src.m10 *
                    bounds.x +
                    (int64_t)translated->u.blit_affine.dst_to_src.m11 *
                    bounds.y);
        translated->u.blit_affine.blend = FGFX_BLEND_REPLACE;
        break;

      case FGFX_CMD_FILL_PATH:
        if (translated->u.fill_path.point_count > point_capacity ||
            (translated->u.fill_path.point_count > 0 &&
             point_storage == NULL))
          {
            return FGFX_ERR_NOMEM;
          }

        for (i = 0; i < translated->u.fill_path.point_count; i++)
          {
            point_storage[i].x = translated->u.fill_path.points[i].x -
                                 bounds.x;
            point_storage[i].y = translated->u.fill_path.points[i].y -
                                 bounds.y;
          }

        translated->u.fill_path.points = point_storage;
        break;

      case FGFX_CMD_STROKE_PATH:
        if (translated->u.stroke_path.point_count > point_capacity ||
            (translated->u.stroke_path.point_count > 0 &&
             point_storage == NULL))
          {
            return FGFX_ERR_NOMEM;
          }

        for (i = 0; i < translated->u.stroke_path.point_count; i++)
          {
            point_storage[i].x = translated->u.stroke_path.points[i].x -
                                 bounds.x;
            point_storage[i].y = translated->u.stroke_path.points[i].y -
                                 bounds.y;
          }

        translated->u.stroke_path.points = point_storage;
        break;

      default:
        return FGFX_ERR_UNSUPPORTED;
    }

  return FGFX_OK;
}

static fgfx_status_t fgfx_composite_temp_surface(fgfx_surface_t *target,
                                                 const fgfx_surface_t *temp,
                                                 fgfx_rect_t target_bounds,
                                                 fgfx_blend_t blend,
                                                 fgfx_diagnostics_t *diag)
{
  fgfx_command_t blit;
  fgfx_display_list_t blit_list;

  memset(&blit, 0, sizeof(blit));
  blit.kind = FGFX_CMD_BLIT;
  blit.u.blit.src = temp;
  blit.u.blit.src_rect = (fgfx_rect_t){0, 0, (int32_t)temp->width,
                                       (int32_t)temp->height};
  blit.u.blit.dst_rect = target_bounds;
  blit.u.blit.filter = FGFX_FILTER_NEAREST;
  blit.u.blit.blend = blend;
  blit.u.blit.alpha_mode = FGFX_ALPHA_STRAIGHT;

  memset(&blit_list, 0, sizeof(blit_list));
  blit_list.commands = &blit;
  blit_list.count = 1;
  blit_list.capacity = 1;
  return fgfx_soft_render_range(&blit_list, 0, 1, target, diag);
}

static uint8_t fgfx_unpremul_channel(uint8_t value, uint8_t alpha)
{
  uint32_t out;

  if (alpha == 0)
    {
      return 0;
    }

  out = ((uint32_t)value * 255u + alpha / 2u) / alpha;
  return out > 255u ? 255u : (uint8_t)out;
}

static void fgfx_unpremultiply_temp_surface(fgfx_surface_t *surface)
{
  uint32_t x;
  uint32_t y;

  if (surface == NULL ||
      (surface->format != FGFX_FORMAT_RGBA8888 &&
       surface->format != FGFX_FORMAT_ARGB8888))
    {
      return;
    }

  for (y = 0; y < surface->height; y++)
    {
      for (x = 0; x < surface->width; x++)
        {
          uint8_t *px = surface->pixels + y * surface->stride + x * 4u;
          uint8_t alpha = surface->format == FGFX_FORMAT_RGBA8888 ?
                          px[3] : px[0];
          uint8_t *r = surface->format == FGFX_FORMAT_RGBA8888 ?
                       &px[0] : &px[1];
          uint8_t *g = surface->format == FGFX_FORMAT_RGBA8888 ?
                       &px[1] : &px[2];
          uint8_t *b = surface->format == FGFX_FORMAT_RGBA8888 ?
                       &px[2] : &px[3];

          *r = fgfx_unpremul_channel(*r, alpha);
          *g = fgfx_unpremul_channel(*g, alpha);
          *b = fgfx_unpremul_channel(*b, alpha);
        }
    }
}

static fgfx_status_t fgfx_execute_independent_fallback(
                                      const fgfx_display_list_t *list,
                                      fgfx_surface_t *target,
                                      const fgfx_frame_plan_t *plan,
                                      uint32_t pass_index,
                                      const fgfx_render_pass_t *pass,
                                      fgfx_executor_workspace_t *workspace,
                                      fgfx_diagnostics_t *diag)
{
  const fgfx_fallback_surface_t *surface;
  const fgfx_composite_t *composite;
  fgfx_fallback_cache_t *cache;
  fgfx_fallback_cache_entry_t *cache_entry;
  fgfx_command_t translated;
  fgfx_display_list_t temp_list;
  fgfx_surface_t temp;
  fgfx_rect_t bounds;
  fgfx_point_t *point_storage = NULL;
  size_t aligned_surface_bytes;
  size_t point_count;
  size_t point_bytes;
  size_t scratch_needed;
  int bpp;
  fgfx_status_t ret;

  surface = fgfx_find_fallback_surface(plan, pass_index);
  if (surface == NULL || workspace == NULL)
    {
      if (workspace != NULL)
        {
          workspace->fallback_downgrades++;
          workspace->ordered_direct_passes++;
        }
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  cache = workspace->fallback_cache;
  if (!fgfx_pass_can_prerender(list, pass))
    {
      workspace->fallback_downgrades++;
      if (fgfx_pass_is_unsafe_prerender(list, pass))
        {
          workspace->downgraded_unsafe_fallbacks++;
        }
      workspace->ordered_direct_passes++;
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  composite = fgfx_find_composite(plan, surface->id);
  if (composite == NULL)
    {
      workspace->fallback_downgrades++;
      workspace->ordered_direct_passes++;
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  if (fgfx_cacheable_surface(surface) && cache != NULL)
    {
      cache_entry = fgfx_fallback_cache_lookup(cache, surface);
      if (cache_entry != NULL)
        {
          bounds = fgfx_rect_normalize(surface->bounds);
          memset(&temp, 0, sizeof(temp));
          temp.width = (uint32_t)bounds.w;
          temp.height = (uint32_t)bounds.h;
          temp.stride = surface->stride;
          temp.format = surface->format;
          temp.pixels = cache->pixels + cache_entry->pixel_offset;

          workspace->cache_hits++;
          workspace->cache_bytes_used = cache->pixels_used;
          workspace->independent_fallback_passes++;
          return fgfx_composite_temp_surface(target, &temp,
                                             composite->target_bounds,
                                             composite->blend, diag);
        }

      workspace->cache_misses++;
    }

  if (workspace->scratch == NULL)
    {
      workspace->fallback_downgrades++;
      workspace->scratch_downgrades++;
      workspace->ordered_direct_passes++;
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  aligned_surface_bytes = fgfx_align_up(surface->estimated_bytes,
                                        sizeof(fgfx_point_t));
  point_count = fgfx_pass_path_point_count(list, pass);
  point_bytes = point_count * sizeof(fgfx_point_t);
  scratch_needed = aligned_surface_bytes + point_bytes;
  if (scratch_needed > workspace->scratch_size)
    {
      workspace->fallback_downgrades++;
      workspace->scratch_downgrades++;
      workspace->ordered_direct_passes++;
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  if (point_count > 0)
    {
      point_storage = (fgfx_point_t *)(workspace->scratch +
                                      aligned_surface_bytes);
    }

  bounds = fgfx_rect_normalize(surface->bounds);
  bpp = context_bytes_per_pixel(surface->format);
  if (bpp <= 0 || bounds.w <= 0 || bounds.h <= 0)
    {
      return FGFX_ERR_INVALID;
    }

  if (fgfx_translate_fallback_command(list, pass, bounds,
                                      point_storage, point_count,
                                      &translated) != FGFX_OK)
    {
      workspace->fallback_downgrades++;
      workspace->scratch_downgrades++;
      workspace->ordered_direct_passes++;
      return fgfx_soft_render_range(list, pass->first_op, pass->op_count,
                                    target, diag);
    }

  memset(workspace->scratch, 0, surface->estimated_bytes);
  workspace->scratch_used = scratch_needed;
  if (workspace->high_watermark < workspace->scratch_used)
    {
      workspace->high_watermark = workspace->scratch_used;
    }

  memset(&temp, 0, sizeof(temp));
  temp.width = (uint32_t)bounds.w;
  temp.height = (uint32_t)bounds.h;
  temp.stride = surface->stride;
  temp.format = surface->format;
  temp.pixels = workspace->scratch;

  memset(&temp_list, 0, sizeof(temp_list));
  temp_list.commands = &translated;
  temp_list.count = 1;
  temp_list.capacity = 1;

  ret = fgfx_soft_render_range(&temp_list, 0, 1, &temp, diag);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  if (fgfx_pass_is_path_fallback(list, pass) &&
      composite->blend == FGFX_BLEND_SRC_OVER)
    {
      fgfx_unpremultiply_temp_surface(&temp);
    }

  if (fgfx_cacheable_surface(surface) && cache != NULL)
    {
      switch (fgfx_fallback_cache_store(cache, surface, &temp))
        {
          case FGFX_CACHE_STORE_STORED:
            workspace->cache_stores++;
            break;

          case FGFX_CACHE_STORE_EVICTED:
            workspace->cache_stores++;
            workspace->cache_evictions++;
            break;

          case FGFX_CACHE_STORE_POLICY_BYPASS:
            workspace->cache_policy_bypasses++;
            break;

          case FGFX_CACHE_STORE_POLICY_REJECT:
            workspace->cache_policy_rejects++;
            workspace->cache_store_failures++;
            break;

          case FGFX_CACHE_STORE_POLICY_PINNED_SKIP:
            workspace->cache_policy_pinned_skips++;
            workspace->cache_store_failures++;
            break;

          case FGFX_CACHE_STORE_POLICY_BUDGET_FAILURE:
            workspace->cache_policy_budget_failures++;
            workspace->cache_store_failures++;
            break;

          case FGFX_CACHE_STORE_FAILED:
          default:
            workspace->cache_store_failures++;
            break;
        }

      workspace->cache_bytes_used = cache->pixels_used;
    }

  workspace->temporary_bytes_used += surface->estimated_bytes;
  workspace->independent_fallback_passes++;
  if (fgfx_pass_is_path_fallback(list, pass))
    {
      workspace->executed_path_fallbacks++;
    }
  return fgfx_composite_temp_surface(target, &temp,
                                     composite->target_bounds,
                                     composite->blend, diag);
}

fgfx_status_t fgfx_context_render_planned(fgfx_context_t *ctx,
                                          const fgfx_display_list_t *list,
                                          fgfx_surface_t *target,
                                          const fgfx_frame_plan_t *plan,
                                          fgfx_executor_workspace_t *workspace)
{
  fgfx_barrier_op_t barrier_ops[4];
  fgfx_barrier_plan_t barrier_plan;
  const fgfx_render_pass_plan_t *passes;
  fgfx_status_t ret = FGFX_OK;
  bool has_layer;
  size_t i;

  if (ctx == NULL || list == NULL || target == NULL || plan == NULL ||
      plan->passes == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  has_layer = fgfx_display_list_has_layer(list);
  if (has_layer && (workspace == NULL || workspace->layer_workspace == NULL))
    {
      return FGFX_ERR_NOMEM;
    }

  if (workspace != NULL)
    {
      uint8_t *scratch = workspace->scratch;
      size_t scratch_size = workspace->scratch_size;
      fgfx_fallback_cache_t *cache = workspace->fallback_cache;
      fgfx_layer_workspace_t *layer_workspace = workspace->layer_workspace;
      memset(workspace, 0, sizeof(*workspace));
      workspace->scratch = scratch;
      workspace->scratch_size = scratch_size;
      workspace->fallback_cache = cache;
      workspace->layer_workspace = layer_workspace;
      if (cache != NULL)
        {
          cache->frame_counter++;
          workspace->cache_bytes_used = cache->pixels_used;
        }
    }

  memset(&ctx->diag, 0, sizeof(ctx->diag));
  fgfx_barrier_plan_init(&barrier_plan, barrier_ops,
                         sizeof(barrier_ops) / sizeof(barrier_ops[0]));
  if (fgfx_surface_prepare(target, FGFX_SURFACE_CPU_WRITE,
                           &barrier_plan) != FGFX_OK)
    {
      return FGFX_ERR_INVALID;
    }

  if (has_layer)
    {
      memset(&ctx->diag, 0, sizeof(ctx->diag));
      workspace->layer_passes = plan->stats.layer_pass_count;
      workspace->layer_fallback_passes = plan->stats.layer_fallback_count;
      workspace->ordered_direct_passes += plan->stats.layer_fallback_count;

      ret = fgfx_soft_render_range_with_workspace(list, 0, list->count,
                                                  target, &ctx->diag,
                                                  workspace->layer_workspace);
      fgfx_surface_commit(target, FGFX_SURFACE_CPU_WRITE);

      return ret;
    }

  passes = plan->passes;
  for (i = 0; i < passes->count; i++)
    {
      const fgfx_render_pass_t *pass = &passes->passes[i];

      switch (pass->kind)
        {
          case FGFX_RENDER_PASS_NATIVE:
            if (workspace != NULL)
              {
                workspace->native_soft_emulated_passes++;
              }
            ret = fgfx_soft_render_range(list, pass->first_op,
                                         pass->op_count, target,
                                         &ctx->diag);
            break;

          case FGFX_RENDER_PASS_SOFTWARE:
            if (pass->fallback == FGFX_FALLBACK_INDEPENDENT_PRERENDER)
              {
                ret = fgfx_execute_independent_fallback(list, target, plan,
                                                        (uint32_t)i, pass,
                                                        workspace,
                                                        &ctx->diag);
              }
            else
              {
                if (workspace != NULL)
                  {
                    workspace->ordered_direct_passes++;
                  }
                ret = fgfx_soft_render_range(list, pass->first_op,
                                             pass->op_count, target,
                                             &ctx->diag);
              }
            break;

          case FGFX_RENDER_PASS_UNSUPPORTED:
          default:
            if (workspace != NULL)
              {
                workspace->unsupported_passes++;
              }
            ret = FGFX_ERR_UNSUPPORTED;
            break;
        }

      if (ret != FGFX_OK)
        {
          break;
        }
    }

  fgfx_surface_commit(target, FGFX_SURFACE_CPU_WRITE);
  return ret;
}
