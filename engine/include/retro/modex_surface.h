#ifndef RETRO_MODEX_SURFACE_H
#define RETRO_MODEX_SURFACE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


#define RETRO_MODEX_SURFACE_TILE_SIZE 16
#define RETRO_MODEX_SURFACE_PACKED_TILE_STRIDE 4

typedef struct {
    uint16_t base;
    uint16_t stride;
    uint16_t width;
    uint16_t height;
} retro_modex_surface_t;

void retro_modex_surface_init(retro_modex_surface_t *surface,
                              uint16_t base, uint16_t stride,
                              uint16_t width, uint16_t height);

void retro_modex_surface_fill_rect(const retro_modex_surface_t *surface,
                                   int16_t x, int16_t y,
                                   int16_t width, int16_t height,
                                   uint8_t color);

/*
 * Copy one aligned 16x16 tile from VRAM to the surface.
 * source_stride must be 4 for a packed tile or match surface->stride for an
 * interleaved tile. The function returns zero when the tile would be clipped,
 * is not four-pixel aligned, or uses an unsupported source stride.
 *
 * This is an immediate primitive. Retained HUD code should call it only when
 * the corresponding tile slot changes.
 */
int retro_modex_surface_draw_tile(const retro_modex_surface_t *surface,
                                  int16_t x, int16_t y,
                                  uint16_t source_vram,
                                  uint16_t source_stride);

#ifdef __cplusplus
}
#endif

#endif
