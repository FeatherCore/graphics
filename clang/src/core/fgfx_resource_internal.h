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
