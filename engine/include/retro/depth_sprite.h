/*
 * depth_sprite.h - Page-flipped Mode X adapter for 2.5D depth scenes
 *
 * Every depth item submitted here represents one 16x16 RAM COLOR0 render
 * part. Larger actors and scenery use multiple items sharing one ground
 * depth through their anchor_y values. Keeping one sprite path preserves
 * global painter order through the plane-major batch renderer.
 */

#ifndef RETRO_DEPTH_SPRITE_H
#define RETRO_DEPTH_SPRITE_H

#include "retro/depth_scene.h"
#include "retro/modex_tilemap.h"
#include "retro/pageflip.h"
#include "retro/pageflip_sprite.h"
#include "retro/sprite_batch.h"

#ifdef __cplusplus
extern "C" {
#endif


typedef struct {
    retro_pageflip_sprite_t page_state;
    uint8_t RETRO_FAR *pixels;
    uint8_t enabled;
} retro_depth_sprite_t;

typedef struct {
    uint8_t submitted;
    uint8_t restored;
    uint8_t culled;
    uint8_t dropped;
} retro_depth_batch_stats_t;

void retro_depth_sprite_init_vram(retro_depth_sprite_t *sprite,
                                  uint8_t RETRO_FAR *pixels,
                                  uint16_t background_page0,
                                  uint16_t background_page1);

void retro_depth_sprite_init_ram(retro_depth_sprite_t *sprite,
                                 uint8_t RETRO_FAR *pixels,
                                 uint8_t RETRO_FAR *background_page0,
                                 uint8_t RETRO_FAR *background_page1);

void retro_depth_sprite_set_pixels(retro_depth_sprite_t *sprite,
                                   uint8_t RETRO_FAR *pixels);

void retro_depth_sprite_set_enabled(retro_depth_sprite_t *sprite,
                                    uint8_t enabled);

void retro_depth_sprite_invalidate(retro_depth_sprite_t *sprite);

/*
 * Build one ordered world batch for the hidden page. The scene's coordinates
 * and camera coordinates must use the same room-local world space.
 */
void retro_depth_scene_build_sprite_batch(
    const retro_depth_scene_t *scene,
    retro_sprite_batch_t *batch,
    const retro_pageflip_t *pageflip,
    uint8_t page,
    int16_t camera_x,
    int16_t camera_y,
    int16_t view_width,
    int16_t view_height,
    retro_depth_batch_stats_t *stats);

/*
 * Build an ordered batch for a fixed page-local tile window. Camera position
 * controls culling while buffer_scroll selects the fine camera position plus
 * any protective page margin.
 */
void retro_depth_scene_build_page_window_batch(
    const retro_depth_scene_t *scene,
    retro_sprite_batch_t *batch,
    const retro_pageflip_t *pageflip,
    uint8_t page,
    int16_t camera_x,
    int16_t camera_y,
    int16_t buffer_scroll_x,
    int16_t buffer_scroll_y,
    int16_t view_width,
    int16_t view_height,
    retro_depth_batch_stats_t *stats);

/* Build an ordered batch for a single-page mirrored tilemap. */
void retro_depth_scene_build_tilemap_batch(
    const retro_depth_scene_t *scene,
    retro_sprite_batch_t *batch,
    const retro_modex_tilemap_t *tilemap,
    int16_t camera_x,
    int16_t camera_y,
    int16_t view_width,
    int16_t view_height,
    retro_depth_batch_stats_t *stats);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_DEPTH_SPRITE_H */
