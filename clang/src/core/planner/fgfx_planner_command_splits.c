/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral planner stage compiled as normal C.
 * 后端无关 planner 阶段，作为普通 C 编译单元构建。
 */

#include "../fgfx_planner_internal.h"

#include <limits.h>
#include <string.h>

static uint32_t fgfx_command_list_split_blocker_bit(
                              fgfx_command_list_split_blocker_t blocker)
{
  if (blocker == FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)blocker;
}

static void fgfx_command_list_split_add_blocker(
                              fgfx_command_list_split_segment_t *segment,
                              fgfx_command_list_split_blocker_t blocker)
{
  if (segment == NULL || blocker == FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE)
    {
      return;
    }
  if (segment->primary_blocker == FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE)
    {
      segment->primary_blocker = blocker;
    }
  segment->blocker_mask |= fgfx_command_list_split_blocker_bit(blocker);
}

static bool fgfx_command_list_capacity_policy_valid(
                              const fgfx_command_list_capacity_policy_t
                                *policy)
{
  return policy != NULL && policy->max_packets > 0u &&
         policy->max_command_packets > 0u &&
         policy->max_barrier_packets > 0u &&
         policy->max_bind_packets > 0u &&
         policy->max_fallback_bridge_packets > 0u &&
         policy->max_estimated_bytes > 0u;
}

static void fgfx_command_list_split_add_packet_summary(
                              fgfx_command_list_split_segment_t *segment,
                              fgfx_abstract_command_packet_kind_t kind)
{
  switch (kind)
    {
      case FGFX_ABSTRACT_COMMAND_PACKET_BIND_TARGET:
        segment->bind_target_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_BIND_RESOURCE:
        segment->bind_resource_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_BARRIER:
        segment->barrier_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_COMMAND:
        segment->command_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_SURFACE:
        segment->fallback_surface_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_COMPOSITE:
        segment->fallback_composite_count++;
        break;
      case FGFX_ABSTRACT_COMMAND_PACKET_READBACK_BLOCKER:
        segment->readback_blocker_count++;
        break;
    }
  segment->packet_count++;
  segment->estimated_packet_count++;
  segment->estimated_packet_bytes += 16u;
}

static fgfx_command_list_split_reason_t fgfx_command_list_split_would_exceed(
                              const fgfx_command_list_split_segment_t *segment,
                              fgfx_abstract_command_packet_kind_t kind,
                              const fgfx_command_list_capacity_policy_t
                                *policy)
{
  uint32_t bind_count;
  uint32_t fallback_bridge_count;
  uint32_t command_count;
  uint32_t barrier_count;

  bind_count = segment->bind_target_count + segment->bind_resource_count;
  if (kind == FGFX_ABSTRACT_COMMAND_PACKET_BIND_TARGET ||
      kind == FGFX_ABSTRACT_COMMAND_PACKET_BIND_RESOURCE)
    {
      bind_count++;
    }
  fallback_bridge_count = segment->fallback_surface_count +
                          segment->fallback_composite_count;
  if (kind == FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_SURFACE ||
      kind == FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_COMPOSITE)
    {
      fallback_bridge_count++;
    }
  command_count = segment->command_count;
  if (kind == FGFX_ABSTRACT_COMMAND_PACKET_COMMAND)
    {
      command_count++;
    }
  barrier_count = segment->barrier_count;
  if (kind == FGFX_ABSTRACT_COMMAND_PACKET_BARRIER)
    {
      barrier_count++;
    }

  if (segment->packet_count + 1u > policy->max_packets)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_PACKET_CAPACITY;
    }
  if (command_count > policy->max_command_packets)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_COMMAND_CAPACITY;
    }
  if (barrier_count > policy->max_barrier_packets)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_BARRIER_CAPACITY;
    }
  if (bind_count > policy->max_bind_packets)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_BIND_CAPACITY;
    }
  if (fallback_bridge_count > policy->max_fallback_bridge_packets)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_FALLBACK_BRIDGE_CAPACITY;
    }
  if (segment->estimated_packet_bytes + 16u > policy->max_estimated_bytes)
    {
      return FGFX_COMMAND_LIST_SPLIT_REASON_BYTE_CAPACITY;
    }
  return FGFX_COMMAND_LIST_SPLIT_REASON_NONE;
}

static void fgfx_command_list_split_segment_init(
                              fgfx_command_list_split_segment_t *segment,
                              const fgfx_abstract_command_list_t *source,
                              uint32_t source_list_index,
                              uint32_t first_packet,
                              uint32_t continuation_index,
                              fgfx_command_list_split_reason_t reason)
{
  memset(segment, 0, sizeof(*segment));
  segment->source_list_index = source_list_index;
  segment->island_index = source->island_index;
  segment->graph_pass_index = source->graph_pass_index;
  segment->first_chain = source->first_chain;
  segment->chain_count = source->chain_count;
  segment->first_pass = source->first_pass;
  segment->pass_count = source->pass_count;
  segment->first_op = source->first_op;
  segment->op_count = source->op_count;
  segment->first_packet = first_packet;
  segment->status = FGFX_COMMAND_LIST_SPLIT_BLOCKED;
  segment->split_reason = reason;
  segment->primary_blocker = FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE;
  segment->continuation_index = continuation_index;
  segment->rebind_target_needed =
    continuation_index > 0u && source->bind_target_count > 0u;
  segment->rebind_resources_needed =
    continuation_index > 0u && source->bind_resource_count > 0u;
}

static void fgfx_command_list_split_add_summary(
                              fgfx_command_list_split_plan_t *plan,
                              const fgfx_command_list_split_segment_t
                                *segment)
{
  fgfx_command_list_split_blocker_t blocker;

  switch (segment->status)
    {
      case FGFX_COMMAND_LIST_SPLIT_READY:
        plan->ready_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_BLOCKED:
        plan->blocked_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_SKIPPED:
        plan->skipped_count++;
        break;
    }
  if (segment->ready_for_future_submit)
    {
      plan->ready_for_future_submit_count++;
    }
  if (segment->continuation_index > 0u)
    {
      plan->continuation_count++;
    }
  if (segment->rebind_target_needed)
    {
      plan->rebind_target_count++;
    }
  if (segment->rebind_resources_needed)
    {
      plan->rebind_resources_count++;
    }

  plan->bind_target_count += segment->bind_target_count;
  plan->bind_resource_count += segment->bind_resource_count;
  plan->barrier_count += segment->barrier_count;
  plan->command_count += segment->command_count;
  plan->fallback_surface_count += segment->fallback_surface_count;
  plan->fallback_composite_count += segment->fallback_composite_count;
  plan->readback_blocker_count += segment->readback_blocker_count;
  plan->estimated_packet_count += segment->estimated_packet_count;
  plan->estimated_packet_bytes += segment->estimated_packet_bytes;

  switch (segment->split_reason)
    {
      case FGFX_COMMAND_LIST_SPLIT_REASON_PACKET_CAPACITY:
        plan->split_count++;
        plan->packet_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_COMMAND_CAPACITY:
        plan->split_count++;
        plan->command_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_BARRIER_CAPACITY:
        plan->split_count++;
        plan->barrier_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_BIND_CAPACITY:
        plan->split_count++;
        plan->bind_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_FALLBACK_BRIDGE_CAPACITY:
        plan->split_count++;
        plan->fallback_bridge_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_BYTE_CAPACITY:
        plan->split_count++;
        plan->byte_capacity_split_count++;
        break;
      case FGFX_COMMAND_LIST_SPLIT_REASON_NONE:
      case FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_BLOCKED:
      case FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_SKIPPED:
      case FGFX_COMMAND_LIST_SPLIT_REASON_INVALID_POLICY:
      case FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_OVERFLOW:
      case FGFX_COMMAND_LIST_SPLIT_REASON_SEGMENT_CAPACITY_OVERFLOW:
        break;
    }

  for (blocker = FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_BLOCKED;
       blocker <= FGFX_COMMAND_LIST_SPLIT_BLOCKER_SEGMENT_CAPACITY_OVERFLOW;
       blocker = (fgfx_command_list_split_blocker_t)((uint32_t)blocker + 1u))
    {
      if ((segment->blocker_mask &
           fgfx_command_list_split_blocker_bit(blocker)) == 0u)
        {
          continue;
        }
      switch (blocker)
        {
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_BLOCKED:
            plan->source_blocked_count++;
            break;
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_SKIPPED:
            plan->source_skipped_count++;
            break;
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_INVALID_POLICY:
            plan->invalid_policy_count++;
            break;
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_OVERFLOW:
            plan->source_overflow_count++;
            break;
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SEGMENT_CAPACITY_OVERFLOW:
            plan->segment_capacity_overflow_count++;
            break;
          case FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE:
            break;
        }
    }
}

static bool fgfx_command_list_split_push(
                              fgfx_command_list_split_plan_t *plan,
                              const fgfx_command_list_split_segment_t
                                *segment)
{
  if (plan->segments == NULL || plan->count >= plan->capacity)
    {
      plan->segment_overflow = true;
      plan->segment_capacity_overflow_count++;
      return false;
    }
  plan->segments[plan->count] = *segment;
  fgfx_command_list_split_add_summary(plan, segment);
  plan->count++;
  return true;
}

static bool fgfx_command_list_split_source_overflow(
                              const fgfx_abstract_command_list_manifest_t
                                *manifest)
{
  return manifest->list_overflow || manifest->packet_overflow ||
         manifest->contract_overflow || manifest->dry_run_overflow ||
         manifest->chain_overflow || manifest->source_plan_overflow;
}

static void fgfx_command_list_split_blocked_segment(
                              fgfx_command_list_split_segment_t *segment,
                              const fgfx_abstract_command_list_t *source,
                              uint32_t source_list_index,
                              fgfx_command_list_split_reason_t reason,
                              fgfx_command_list_split_blocker_t blocker)
{
  fgfx_command_list_split_segment_init(segment, source, source_list_index,
                                       source->first_packet, 0u, reason);
  segment->packet_count = source->packet_count;
  segment->estimated_packet_count = source->estimated_packet_count;
  segment->estimated_packet_bytes = source->estimated_packet_bytes;
  segment->bind_target_count = source->bind_target_count;
  segment->bind_resource_count = source->bind_resource_count;
  segment->barrier_count = source->barrier_count;
  segment->command_count = source->command_count;
  segment->fallback_surface_count = source->fallback_surface_count;
  segment->fallback_composite_count = source->fallback_composite_count;
  segment->readback_blocker_count = source->readback_blocker_count;
  segment->status = blocker == FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_SKIPPED ?
                    FGFX_COMMAND_LIST_SPLIT_SKIPPED :
                    FGFX_COMMAND_LIST_SPLIT_BLOCKED;
  fgfx_command_list_split_add_blocker(segment, blocker);
}

fgfx_status_t
fgfx_abstract_command_list_manifest_build_capacity_splits_prepared(
                              fgfx_command_list_split_plan_t *splits,
                              const fgfx_abstract_command_list_manifest_t
                                *manifest,
                              const fgfx_command_list_capacity_policy_t
                                *policy)
{
  bool valid_policy;
  bool source_overflow;
  size_t i;

  if (splits == NULL || manifest == NULL || policy == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_command_list_split_plan_clear(splits);
  splits->source_list_overflow = manifest->list_overflow;
  splits->source_packet_overflow = manifest->packet_overflow;
  splits->source_contract_overflow = manifest->contract_overflow;
  splits->source_dry_run_overflow = manifest->dry_run_overflow;
  splits->source_chain_overflow = manifest->chain_overflow;
  splits->source_plan_overflow = manifest->source_plan_overflow;

  valid_policy = fgfx_command_list_capacity_policy_valid(policy);
  source_overflow = fgfx_command_list_split_source_overflow(manifest);

  /*
   * Capacity splitting is a preview of where a future command buffer would be
   * cut. Packets are only partitioned; they are never duplicated, rewritten, or
   * converted into real backend commands here.
   *
   * capacity split 只预览未来命令缓冲可能被切分的位置。这里仅划分 packet，
   * 不复制、不改写，也不转换成真实后端命令。
   */
  for (i = 0; i < manifest->count; i++)
    {
      const fgfx_abstract_command_list_t *source = &manifest->lists[i];
      size_t packet_start = source->first_packet;
      size_t packet_end = packet_start + source->packet_count;
      fgfx_command_list_split_segment_t segment;

      if (packet_end > manifest->packet_count)
        {
          return FGFX_ERR_INVALID;
        }

      if (!valid_policy)
        {
          fgfx_command_list_split_blocked_segment(
            &segment, source, (uint32_t)i,
            FGFX_COMMAND_LIST_SPLIT_REASON_INVALID_POLICY,
            FGFX_COMMAND_LIST_SPLIT_BLOCKER_INVALID_POLICY);
          if (!fgfx_command_list_split_push(splits, &segment))
            {
              return FGFX_OK;
            }
          continue;
        }

      if (source_overflow)
        {
          fgfx_command_list_split_blocked_segment(
            &segment, source, (uint32_t)i,
            FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_OVERFLOW,
            FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_OVERFLOW);
          if (!fgfx_command_list_split_push(splits, &segment))
            {
              return FGFX_OK;
            }
          continue;
        }

      if (source->status == FGFX_ABSTRACT_COMMAND_LIST_BLOCKED)
        {
          fgfx_command_list_split_blocked_segment(
            &segment, source, (uint32_t)i,
            FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_BLOCKED,
            FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_BLOCKED);
          if (!fgfx_command_list_split_push(splits, &segment))
            {
              return FGFX_OK;
            }
          continue;
        }

      if (source->status == FGFX_ABSTRACT_COMMAND_LIST_SKIPPED)
        {
          fgfx_command_list_split_blocked_segment(
            &segment, source, (uint32_t)i,
            FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_SKIPPED,
            FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_SKIPPED);
          if (!fgfx_command_list_split_push(splits, &segment))
            {
              return FGFX_OK;
            }
          continue;
        }

      {
        uint32_t continuation_index = 0u;
        fgfx_command_list_split_reason_t split_reason =
          FGFX_COMMAND_LIST_SPLIT_REASON_NONE;
        size_t packet_index;

        fgfx_command_list_split_segment_init(
          &segment, source, (uint32_t)i, source->first_packet,
          continuation_index, split_reason);

        for (packet_index = packet_start; packet_index < packet_end;
             packet_index++)
          {
            const fgfx_abstract_command_packet_t *packet =
              &manifest->packets[packet_index];

            if (packet->list_index != i)
              {
                return FGFX_ERR_INVALID;
              }

            if (segment.packet_count > 0u)
              {
                split_reason = fgfx_command_list_split_would_exceed(
                  &segment, packet->kind, policy);
                if (split_reason != FGFX_COMMAND_LIST_SPLIT_REASON_NONE)
                  {
                    segment.status = FGFX_COMMAND_LIST_SPLIT_READY;
                    segment.ready_for_future_submit =
                      source->ready_for_future_submit;
                    if (!fgfx_command_list_split_push(splits, &segment))
                      {
                        return FGFX_OK;
                      }
                    continuation_index++;
                    fgfx_command_list_split_segment_init(
                      &segment, source, (uint32_t)i, (uint32_t)packet_index,
                      continuation_index, split_reason);
                  }
              }

            fgfx_command_list_split_add_packet_summary(&segment,
                                                       packet->kind);
          }

        segment.status = FGFX_COMMAND_LIST_SPLIT_READY;
        segment.ready_for_future_submit = source->ready_for_future_submit;
        if (!fgfx_command_list_split_push(splits, &segment))
          {
            return FGFX_OK;
          }
      }
    }

  return FGFX_OK;
}
