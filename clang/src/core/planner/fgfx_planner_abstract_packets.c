/*
 * FGFX source note / FGFX 源码说明:
 * Abstract command-list packet records and summaries.
 * abstract command-list packet 记录与汇总。
 */

#include "fgfx_planner_abstract_internal.h"

#include <string.h>

uint32_t fgfx_abstract_command_list_blocker_bit(
                              fgfx_abstract_command_list_blocker_t blocker)
{
  if (blocker == FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)blocker;
}

void fgfx_abstract_command_list_add_blocker(
                              fgfx_abstract_command_list_t *list,
                              fgfx_abstract_command_list_blocker_t blocker)
{
  if (list == NULL || blocker == FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_NONE)
    {
      return;
    }
  if (list->primary_blocker == FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_NONE)
    {
      list->primary_blocker = blocker;
    }
  list->blocker_mask |= fgfx_abstract_command_list_blocker_bit(blocker);
}

fgfx_abstract_command_packet_kind_t
fgfx_abstract_command_packet_kind_from_requirement(
                              fgfx_resource_requirement_kind_t kind)
{
  switch (kind)
    {
      case FGFX_RESOURCE_REQUIREMENT_GPU_WRITE_TARGET:
        return FGFX_ABSTRACT_COMMAND_PACKET_BIND_TARGET;
      case FGFX_RESOURCE_REQUIREMENT_GPU_READ_RESOURCE:
      case FGFX_RESOURCE_REQUIREMENT_UPLOAD_HANDLE:
        return FGFX_ABSTRACT_COMMAND_PACKET_BIND_RESOURCE;
      case FGFX_RESOURCE_REQUIREMENT_BARRIER:
        return FGFX_ABSTRACT_COMMAND_PACKET_BARRIER;
      case FGFX_RESOURCE_REQUIREMENT_FALLBACK_SURFACE:
        return FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_SURFACE;
      case FGFX_RESOURCE_REQUIREMENT_SYNTHETIC_COMPOSITE:
        return FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_COMPOSITE;
      case FGFX_RESOURCE_REQUIREMENT_READBACK_RISK:
        return FGFX_ABSTRACT_COMMAND_PACKET_READBACK_BLOCKER;
    }
  return FGFX_ABSTRACT_COMMAND_PACKET_COMMAND;
}

static void fgfx_abstract_command_list_add_packet_summary(
                              fgfx_abstract_command_list_manifest_t *manifest,
                              fgfx_abstract_command_list_t *list,
                              fgfx_abstract_command_packet_kind_t kind)
{
  switch (kind)
    {
      case FGFX_ABSTRACT_COMMAND_PACKET_BIND_TARGET:
        list->bind_target_count++;
        manifest->bind_target_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_BIND_RESOURCE:
        list->bind_resource_count++;
        manifest->bind_resource_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_BARRIER:
        list->barrier_count++;
        manifest->barrier_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_COMMAND:
        list->command_count++;
        manifest->command_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_SURFACE:
        list->fallback_surface_count++;
        manifest->fallback_surface_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_COMPOSITE:
        list->fallback_composite_count++;
        manifest->fallback_composite_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_READBACK_BLOCKER:
        list->readback_blocker_count++;
        manifest->readback_blocker_count++;
        break;
    }
  list->estimated_packet_count++;
  list->estimated_packet_bytes += 16u;
  manifest->estimated_packet_count++;
  manifest->estimated_packet_bytes += 16u;
}

bool fgfx_abstract_command_list_add_packet(
                              fgfx_abstract_command_list_manifest_t *manifest,
                              fgfx_abstract_command_list_t *list,
                              fgfx_abstract_command_packet_kind_t kind,
                              uint32_t island_index,
                              uint32_t chain_index,
                              uint32_t graph_pass_index,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              uint32_t source_requirement_index,
                              uint64_t resource_id,
                              uint64_t generation,
                              bool anonymous,
                              uint32_t desired_access,
                              uint32_t completed_access)
{
  fgfx_abstract_command_packet_t *packet;

  if (manifest == NULL || list == NULL)
    {
      return false;
    }
  if (manifest->packets == NULL ||
      manifest->packet_count >= manifest->packet_capacity)
    {
      manifest->packet_overflow = true;
      fgfx_abstract_command_list_add_blocker(
        list, FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_PACKET_CAPACITY_OVERFLOW);
      return false;
    }

  packet = &manifest->packets[manifest->packet_count];
  memset(packet, 0, sizeof(*packet));
  packet->list_index = (uint32_t)manifest->count;
  packet->island_index = island_index;
  packet->chain_index = chain_index;
  packet->graph_pass_index = graph_pass_index;
  packet->pass_index = pass_index;
  packet->op_index = op_index;
  packet->command_kind = command_kind;
  packet->source_requirement_index = source_requirement_index;
  packet->kind = kind;
  packet->resource_id = resource_id;
  packet->generation = generation;
  packet->anonymous = anonymous;
  packet->desired_access = desired_access;
  packet->completed_access = completed_access;
  manifest->packet_count++;
  list->packet_count++;
  fgfx_abstract_command_list_add_packet_summary(manifest, list, kind);
  return true;
}
