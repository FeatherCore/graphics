/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#ifndef FGFX_RESOURCE_INTERNAL_H
#define FGFX_RESOURCE_INTERNAL_H

#include <fgfx/fgfx.h>

size_t fgfx_resource_bytes_per_pixel(fgfx_format_t format);
bool fgfx_surface_has_valid_pixels(const fgfx_surface_t *surface);
fgfx_color_t fgfx_resource_read_pixel(const fgfx_surface_t *surface,
                                      uint32_t x, uint32_t y);
void fgfx_resource_write_pixel(fgfx_surface_t *surface, uint32_t x,
                               uint32_t y, fgfx_color_t color);

#endif
