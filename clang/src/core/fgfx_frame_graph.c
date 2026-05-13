/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_context_internal.h"

#include <string.h>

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

void fgfx_frame_graph_dependency_plan_init(
                                  fgfx_frame_graph_dependency_plan_t *plan,
                                  fgfx_frame_graph_dependency_t *dependencies,
                                  size_t dependency_capacity,
                                  uint32_t *schedule,
                                  size_t schedule_capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->dependencies = dependencies;
  plan->dependency_capacity = dependency_capacity;
  plan->schedule = schedule;
  plan->schedule_capacity = schedule_capacity;
}

void fgfx_frame_graph_dependency_plan_clear(
                                  fgfx_frame_graph_dependency_plan_t *plan)
{
  if (plan == NULL)
    {
      return;
    }

  plan->dependency_count = 0u;
  plan->schedule_count = 0u;
  plan->dependency_overflow = false;
  plan->schedule_overflow = false;
}

static fgfx_status_t fgfx_frame_graph_push_dependency(
                                  fgfx_frame_graph_dependency_plan_t *plan,
                                  const fgfx_frame_graph_resource_access_t *access,
                                  size_t access_index)
{
  fgfx_frame_graph_dependency_t *dependency;

  if (plan == NULL || access == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (plan->dependencies == NULL ||
      plan->dependency_count >= plan->dependency_capacity)
    {
      plan->dependency_overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  dependency = &plan->dependencies[plan->dependency_count++];
  memset(dependency, 0, sizeof(*dependency));
  dependency->producer_pass_index = access->target_pass_index;
  dependency->consumer_pass_index = access->pass_index;
  dependency->access_index = (uint32_t)access_index;
  dependency->command_kind = access->command_kind;
  dependency->resource_id = access->resource_id;
  dependency->generation = access->generation;
  dependency->anonymous = access->anonymous;
  return FGFX_OK;
}

fgfx_status_t fgfx_frame_graph_build_dependencies_prepared(
                                  fgfx_frame_graph_dependency_plan_t *dependencies,
                                  const fgfx_frame_graph_t *graph,
                                  const fgfx_frame_graph_hazard_plan_t *hazards)
{
  size_t i;
  fgfx_status_t ret;

  if (dependencies == NULL || graph == NULL || hazards == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_frame_graph_dependency_plan_clear(dependencies);

  ret = fgfx_frame_graph_validate_basic(graph);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  if (hazards->access_overflow || hazards->hazard_overflow)
    {
      dependencies->dependency_overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  if (hazards->hazard_count != 0u)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  for (i = 0; i < hazards->access_count; i++)
    {
      const fgfx_frame_graph_resource_access_t *access =
        &hazards->accesses[i];

      if (access->kind != FGFX_FRAME_GRAPH_ACCESS_SOURCE_READ ||
          access->target_pass_index == UINT32_MAX)
        {
          continue;
        }

      if (access->pass_index >= graph->pass_count ||
          access->target_pass_index >= graph->pass_count)
        {
          return FGFX_ERR_INVALID;
        }

      if (access->target_pass_index >= access->pass_index)
        {
          return FGFX_ERR_UNSUPPORTED;
        }

      ret = fgfx_frame_graph_push_dependency(dependencies, access, i);
      if (ret != FGFX_OK)
        {
          return ret;
        }
    }

  if (dependencies->schedule == NULL ||
      dependencies->schedule_capacity < graph->pass_count)
    {
      dependencies->schedule_overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  for (i = 0; i < graph->pass_count; i++)
    {
      dependencies->schedule[dependencies->schedule_count++] = (uint32_t)i;
    }

  return FGFX_OK;
}

void fgfx_frame_graph_schedule_plan_init(
                                  fgfx_frame_graph_schedule_plan_t *plan,
                                  fgfx_frame_graph_schedule_step_t *steps,
                                  size_t step_capacity,
                                  uint32_t *scratch,
                                  size_t scratch_capacity)
{
  if (plan == NULL)
    {
      return;
    }

  memset(plan, 0, sizeof(*plan));
  plan->steps = steps;
  plan->step_capacity = step_capacity;
  plan->scratch = scratch;
  plan->scratch_capacity = scratch_capacity;
}

void fgfx_frame_graph_schedule_plan_clear(
                                  fgfx_frame_graph_schedule_plan_t *plan)
{
  if (plan == NULL)
    {
      return;
    }

  plan->step_count = 0u;
  plan->scratch_count = 0u;
  plan->dependency_overflow = false;
  plan->schedule_overflow = false;
  plan->scratch_overflow = false;
  plan->cycle_detected = false;
}

static uint32_t fgfx_frame_graph_dependency_count_for_pass(
                                  const fgfx_frame_graph_dependency_plan_t *dependencies,
                                  uint32_t pass_index)
{
  uint32_t count = 0u;
  size_t i;

  if (dependencies == NULL || dependencies->dependencies == NULL)
    {
      return 0u;
    }

  for (i = 0; i < dependencies->dependency_count; i++)
    {
      if (dependencies->dependencies[i].consumer_pass_index == pass_index &&
          count < UINT32_MAX)
        {
          count++;
        }
    }

  return count;
}

fgfx_status_t fgfx_frame_graph_build_schedule_prepared(
                                  fgfx_frame_graph_schedule_plan_t *schedule,
                                  const fgfx_frame_graph_t *graph,
                                  const fgfx_frame_graph_dependency_plan_t *dependencies)
{
  size_t i;
  fgfx_status_t ret;

  if (schedule == NULL || graph == NULL || dependencies == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_frame_graph_schedule_plan_clear(schedule);

  ret = fgfx_frame_graph_validate_basic(graph);
  if (ret != FGFX_OK)
    {
      return ret;
    }

  if (graph->pass_count > UINT32_MAX)
    {
      schedule->schedule_overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  if (dependencies->dependency_overflow || dependencies->schedule_overflow)
    {
      schedule->dependency_overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  if (dependencies->dependency_count > 0u &&
      dependencies->dependencies == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (schedule->steps == NULL || schedule->step_capacity < graph->pass_count)
    {
      schedule->schedule_overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  if (schedule->scratch == NULL ||
      schedule->scratch_capacity < graph->pass_count)
    {
      schedule->scratch_overflow = true;
      return FGFX_ERR_OVERFLOW;
    }

  schedule->scratch_count = graph->pass_count;
  for (i = 0; i < graph->pass_count; i++)
    {
      schedule->scratch[i] = 0u;
    }

  for (i = 0; i < dependencies->dependency_count; i++)
    {
      const fgfx_frame_graph_dependency_t *dependency =
        &dependencies->dependencies[i];

      if (dependency->producer_pass_index >= graph->pass_count ||
          dependency->consumer_pass_index >= graph->pass_count)
        {
          return FGFX_ERR_INVALID;
        }

      if (schedule->scratch[dependency->consumer_pass_index] ==
          UINT32_MAX - 1u)
        {
          schedule->dependency_overflow = true;
          return FGFX_ERR_OVERFLOW;
        }

      schedule->scratch[dependency->consumer_pass_index]++;
    }

  while (schedule->step_count < graph->pass_count)
    {
      size_t selected = graph->pass_count;
      size_t j;

      for (i = 0; i < graph->pass_count; i++)
        {
          if (schedule->scratch[i] == 0u)
            {
              selected = i;
              break;
            }
        }

      if (selected == graph->pass_count)
        {
          schedule->cycle_detected = true;
          return FGFX_ERR_UNSUPPORTED;
        }

      schedule->steps[schedule->step_count].pass_index = (uint32_t)selected;
      schedule->steps[schedule->step_count].dependency_count =
        fgfx_frame_graph_dependency_count_for_pass(dependencies,
                                                   (uint32_t)selected);
      schedule->step_count++;
      schedule->scratch[selected] = UINT32_MAX;

      for (j = 0; j < dependencies->dependency_count; j++)
        {
          const fgfx_frame_graph_dependency_t *dependency =
            &dependencies->dependencies[j];
          uint32_t consumer = dependency->consumer_pass_index;

          if (dependency->producer_pass_index == selected &&
              schedule->scratch[consumer] != UINT32_MAX &&
              schedule->scratch[consumer] > 0u)
            {
              schedule->scratch[consumer]--;
            }
        }
    }

  return FGFX_OK;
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
