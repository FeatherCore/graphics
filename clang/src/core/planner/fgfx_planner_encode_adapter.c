/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral planner stage compiled as normal C.
 * 后端无关 planner 阶段，作为普通 C 编译单元构建。
 */

#include "../fgfx_planner_internal.h"

#include <limits.h>
#include <string.h>

static uint32_t fgfx_encode_adapter_blocker_bit(
                              fgfx_encode_adapter_blocker_t blocker)
{
  if (blocker == FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
    {
      return 0u;
    }
  return 1u << (uint32_t)blocker;
}

static void fgfx_encode_adapter_item_add_blocker(
                              fgfx_encode_adapter_item_t *item,
                              fgfx_encode_adapter_blocker_t blocker)
{
  if (item == NULL || blocker == FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
    {
      return;
    }
  if (item->primary_blocker == FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
    {
      item->primary_blocker = blocker;
    }
  item->blocker_mask |= fgfx_encode_adapter_blocker_bit(blocker);
}

static void fgfx_encode_adapter_item_from_segment(
                              fgfx_encode_adapter_item_t *item,
                              const fgfx_command_list_split_segment_t
                                *segment,
                              uint32_t segment_index)
{
  memset(item, 0, sizeof(*item));
  item->source_list_index = segment->source_list_index;
  item->segment_index = segment_index;
  item->island_index = segment->island_index;
  item->graph_pass_index = segment->graph_pass_index;
  item->first_chain = segment->first_chain;
  item->chain_count = segment->chain_count;
  item->first_pass = segment->first_pass;
  item->pass_count = segment->pass_count;
  item->first_op = segment->first_op;
  item->op_count = segment->op_count;
  item->first_packet = segment->first_packet;
  item->packet_count = segment->packet_count;
  item->status = FGFX_ENCODE_ADAPTER_BLOCKED;
  item->primary_blocker = FGFX_ENCODE_ADAPTER_BLOCKER_NONE;
  item->ready_for_future_submit = segment->ready_for_future_submit;
  item->continuation_index = segment->continuation_index;
  item->rebind_target_needed = segment->rebind_target_needed;
  item->rebind_resources_needed = segment->rebind_resources_needed;
  item->bind_target_count = segment->bind_target_count;
  item->bind_resource_count = segment->bind_resource_count;
  item->barrier_count = segment->barrier_count;
  item->command_count = segment->command_count;
  item->fallback_surface_count = segment->fallback_surface_count;
  item->fallback_composite_count = segment->fallback_composite_count;
  item->readback_blocker_count = segment->readback_blocker_count;
  item->estimated_packet_count = segment->estimated_packet_count;
  item->estimated_packet_bytes = segment->estimated_packet_bytes;
}

static void fgfx_encode_adapter_add_summary(
                              fgfx_encode_adapter_report_t *report,
                              const fgfx_encode_adapter_item_t *item)
{
  fgfx_encode_adapter_blocker_t blocker;

  switch (item->status)
    {
      case FGFX_ENCODE_ADAPTER_ACCEPTED:
        report->accepted_count++;
        break;
      case FGFX_ENCODE_ADAPTER_BLOCKED:
        report->blocked_count++;
        break;
      case FGFX_ENCODE_ADAPTER_SKIPPED:
        report->skipped_count++;
        break;
    }
  if (item->status == FGFX_ENCODE_ADAPTER_ACCEPTED &&
      item->ready_for_future_submit)
    {
      report->ready_for_future_submit_count++;
    }
  if (item->continuation_index > 0u)
    {
      report->continuation_count++;
    }
  if (item->rebind_target_needed)
    {
      report->rebind_target_count++;
    }
  if (item->rebind_resources_needed)
    {
      report->rebind_resources_count++;
    }

  report->bind_target_count += item->bind_target_count;
  report->bind_resource_count += item->bind_resource_count;
  report->barrier_count += item->barrier_count;
  report->command_count += item->command_count;
  report->fallback_surface_count += item->fallback_surface_count;
  report->fallback_composite_count += item->fallback_composite_count;
  report->readback_blocker_count += item->readback_blocker_count;
  report->estimated_packet_count += item->estimated_packet_count;
  report->estimated_packet_bytes += item->estimated_packet_bytes;

  for (blocker = FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_BLOCKED;
       blocker <= FGFX_ENCODE_ADAPTER_BLOCKER_REPORT_CAPACITY_OVERFLOW;
       blocker = (fgfx_encode_adapter_blocker_t)((uint32_t)blocker + 1u))
    {
      if ((item->blocker_mask &
           fgfx_encode_adapter_blocker_bit(blocker)) == 0u)
        {
          continue;
        }
      switch (blocker)
        {
          case FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_BLOCKED:
            report->source_blocked_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_SKIPPED:
            report->source_skipped_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_MISSING_CALLBACK:
            report->missing_callback_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_ADAPTER_REJECTED:
            report->adapter_rejected_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_UNSUPPORTED_PACKET:
            report->unsupported_packet_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_COMMAND_LIST_UNAVAILABLE:
            report->command_list_unavailable_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_OVERFLOW:
            report->source_overflow_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_REPORT_CAPACITY_OVERFLOW:
            report->report_capacity_overflow_count++;
            break;
          case FGFX_ENCODE_ADAPTER_BLOCKER_NONE:
            break;
        }
    }
}

static bool fgfx_encode_adapter_push(
                              fgfx_encode_adapter_report_t *report,
                              const fgfx_encode_adapter_item_t *item)
{
  if (report->items == NULL || report->count >= report->capacity)
    {
      report->report_overflow = true;
      report->report_capacity_overflow_count++;
      return false;
    }
  report->items[report->count] = *item;
  fgfx_encode_adapter_add_summary(report, item);
  report->count++;
  return true;
}

static bool fgfx_encode_adapter_source_overflow(
                              const fgfx_command_list_split_plan_t *splits)
{
  return splits->segment_overflow || splits->source_list_overflow ||
         splits->source_packet_overflow || splits->source_contract_overflow ||
         splits->source_dry_run_overflow || splits->source_chain_overflow ||
         splits->source_plan_overflow;
}

static fgfx_encode_adapter_blocker_t fgfx_encode_adapter_result_blocker(
                              fgfx_abstract_encode_result_t result)
{
  switch (result)
    {
      case FGFX_ABSTRACT_ENCODE_CONTINUE:
        return FGFX_ENCODE_ADAPTER_BLOCKER_NONE;
      case FGFX_ABSTRACT_ENCODE_REJECT:
        return FGFX_ENCODE_ADAPTER_BLOCKER_ADAPTER_REJECTED;
      case FGFX_ABSTRACT_ENCODE_UNSUPPORTED:
        return FGFX_ENCODE_ADAPTER_BLOCKER_UNSUPPORTED_PACKET;
    }
  return FGFX_ENCODE_ADAPTER_BLOCKER_ADAPTER_REJECTED;
}

fgfx_status_t fgfx_abstract_command_list_manifest_encode_adapter_prepared(
                              fgfx_encode_adapter_report_t *report,
                              fgfx_abstract_encode_adapter_t *adapter,
                              const fgfx_abstract_command_list_manifest_t
                                *manifest,
                              const fgfx_command_list_split_plan_t *splits)
{
  bool source_overflow;
  size_t i;

  if (report == NULL || manifest == NULL || splits == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_encode_adapter_report_clear(report);
  report->source_list_overflow = splits->source_list_overflow;
  report->source_packet_overflow = splits->source_packet_overflow;
  report->source_contract_overflow = splits->source_contract_overflow;
  report->source_dry_run_overflow = splits->source_dry_run_overflow;
  report->source_chain_overflow = splits->source_chain_overflow;
  report->source_plan_overflow = splits->source_plan_overflow;
  report->source_split_overflow = splits->segment_overflow;

  source_overflow = fgfx_encode_adapter_source_overflow(splits);
  /*
   * The abstract adapter walk is deliberately side-effect free: callbacks see
   * ready split segments in packet order, while blocked/skipped segments become
   * report rows without invoking backend packet handlers.
   *
   * abstract adapter walk 必须无副作用：ready split segment 按 packet 顺序回调，
   * blocked/skipped segment 只生成报告行，不调用后端 packet handler。
   */
  for (i = 0; i < splits->count; i++)
    {
      const fgfx_command_list_split_segment_t *segment =
        &splits->segments[i];
      fgfx_encode_adapter_item_t item;
      size_t packet_start = segment->first_packet;
      size_t packet_end = packet_start + segment->packet_count;
      fgfx_abstract_encode_result_t result;
      fgfx_encode_adapter_blocker_t blocker;
      bool blocked = false;
      size_t packet_index;

      if (segment->source_list_index >= manifest->count)
        {
          return FGFX_ERR_INVALID;
        }
      if (packet_end > manifest->packet_count)
        {
          return FGFX_ERR_INVALID;
        }

      fgfx_encode_adapter_item_from_segment(&item, segment, (uint32_t)i);
      if (source_overflow)
        {
          item.status = FGFX_ENCODE_ADAPTER_BLOCKED;
          fgfx_encode_adapter_item_add_blocker(
            &item, FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_OVERFLOW);
          if (!fgfx_encode_adapter_push(report, &item))
            {
              return FGFX_OK;
            }
          continue;
        }
      if (segment->status == FGFX_COMMAND_LIST_SPLIT_SKIPPED)
        {
          item.status = FGFX_ENCODE_ADAPTER_SKIPPED;
          fgfx_encode_adapter_item_add_blocker(
            &item, FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_SKIPPED);
          if (!fgfx_encode_adapter_push(report, &item))
            {
              return FGFX_OK;
            }
          continue;
        }
      if (segment->status == FGFX_COMMAND_LIST_SPLIT_BLOCKED)
        {
          item.status = FGFX_ENCODE_ADAPTER_BLOCKED;
          fgfx_encode_adapter_item_add_blocker(
            &item, FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_BLOCKED);
          if (!fgfx_encode_adapter_push(report, &item))
            {
              return FGFX_OK;
            }
          continue;
        }
      if (adapter == NULL || !adapter->command_list_available)
        {
          item.status = FGFX_ENCODE_ADAPTER_BLOCKED;
          fgfx_encode_adapter_item_add_blocker(
            &item, FGFX_ENCODE_ADAPTER_BLOCKER_COMMAND_LIST_UNAVAILABLE);
          if (!fgfx_encode_adapter_push(report, &item))
            {
              return FGFX_OK;
            }
          continue;
        }
      if (adapter->segment_begin == NULL || adapter->packet == NULL ||
          adapter->segment_end == NULL)
        {
          item.status = FGFX_ENCODE_ADAPTER_BLOCKED;
          fgfx_encode_adapter_item_add_blocker(
            &item, FGFX_ENCODE_ADAPTER_BLOCKER_MISSING_CALLBACK);
          if (!fgfx_encode_adapter_push(report, &item))
            {
              return FGFX_OK;
            }
          continue;
        }

      result = adapter->segment_begin(adapter, manifest, splits, (uint32_t)i,
                                      segment);
      blocker = fgfx_encode_adapter_result_blocker(result);
      if (blocker != FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
        {
          blocked = true;
          fgfx_encode_adapter_item_add_blocker(&item, blocker);
        }

      for (packet_index = packet_start; !blocked && packet_index < packet_end;
           packet_index++)
        {
          const fgfx_abstract_command_packet_t *packet =
            &manifest->packets[packet_index];
          if (packet->list_index != segment->source_list_index)
            {
              return FGFX_ERR_INVALID;
            }
          result = adapter->packet(adapter, manifest, splits, (uint32_t)i,
                                   segment, (uint32_t)packet_index, packet);
          blocker = fgfx_encode_adapter_result_blocker(result);
          if (blocker != FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
            {
              blocked = true;
              fgfx_encode_adapter_item_add_blocker(&item, blocker);
            }
        }

      if (!blocked)
        {
          result = adapter->segment_end(adapter, manifest, splits,
                                        (uint32_t)i, segment);
          blocker = fgfx_encode_adapter_result_blocker(result);
          if (blocker != FGFX_ENCODE_ADAPTER_BLOCKER_NONE)
            {
              blocked = true;
              fgfx_encode_adapter_item_add_blocker(&item, blocker);
            }
        }

      item.status = blocked ? FGFX_ENCODE_ADAPTER_BLOCKED :
                    FGFX_ENCODE_ADAPTER_ACCEPTED;
      if (!fgfx_encode_adapter_push(report, &item))
        {
          return FGFX_OK;
        }
    }

  return FGFX_OK;
}
