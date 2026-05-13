/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#ifndef FGFX_CONTEXT_INTERNAL_H
#define FGFX_CONTEXT_INTERNAL_H

#include "fgfx_internal.h"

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

int fgfx_context_bytes_per_pixel(fgfx_format_t format);
bool fgfx_display_list_has_layer(const fgfx_display_list_t *list);
bool fgfx_context_surface_valid(const fgfx_surface_t *surface);

bool fgfx_cacheable_surface(const fgfx_fallback_surface_t *surface);
fgfx_fallback_cache_entry_t *fgfx_fallback_cache_lookup(
                                      fgfx_fallback_cache_t *cache,
                                      const fgfx_fallback_surface_t *surface);
fgfx_cache_store_result_t fgfx_fallback_cache_store(
                                      fgfx_fallback_cache_t *cache,
                                      const fgfx_fallback_surface_t *surface,
                                      const fgfx_surface_t *temp);

#endif
