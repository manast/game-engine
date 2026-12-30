/*
 * viewport.h - Viewport abstraction for scroll engine
 * 
 * The viewport represents the visible window into the world.
 * It has a position (scroll_x, scroll_y) and fixed dimensions.
 */

#ifndef RETRO_VIEWPORT_H
#define RETRO_VIEWPORT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Viewport structure - represents the visible window
 */
typedef struct {
    int16_t x;          /* World X coordinate of viewport left edge */
    int16_t y;          /* World Y coordinate of viewport top edge */
    uint16_t width;     /* Viewport width in pixels (typically 320) */
    uint16_t height;    /* Viewport height in pixels (typically 200) */
} retro_viewport_t;

/*
 * Rectangle for intersection tests
 */
typedef struct {
    int16_t x;
    int16_t y;
    uint16_t width;
    uint16_t height;
} retro_rect_t;

/*
 * Initialize viewport with position and dimensions
 */
void retro_viewport_init(retro_viewport_t *vp, 
                         int16_t x, int16_t y,
                         uint16_t width, uint16_t height);

/*
 * Set viewport position (scroll)
 */
void retro_viewport_set_position(retro_viewport_t *vp, int16_t x, int16_t y);

/*
 * Fit one desired viewport origin to a world axis. If the world is smaller
 * than the viewport, the returned origin is negative so the world is centered.
 * Otherwise the origin is clamped to the scrollable world range.
 */
int16_t retro_viewport_fit_axis(int16_t desired_origin,
                                uint16_t world_size,
                                uint16_t viewport_size);

/* Fit both viewport axes independently to the supplied world dimensions. */
void retro_viewport_fit_world(retro_viewport_t *vp,
                              int16_t desired_x, int16_t desired_y,
                              uint16_t world_width,
                              uint16_t world_height);

/*
 * Check if a rectangle intersects the viewport
 * Returns 1 if any part of rect is visible, 0 otherwise
 */
int retro_viewport_intersects(const retro_viewport_t *vp, const retro_rect_t *rect);

/*
 * Convert world coordinates to screen coordinates
 * Returns 1 if the point is on screen, 0 otherwise
 */
int retro_viewport_world_to_screen(const retro_viewport_t *vp,
                                   int16_t world_x, int16_t world_y,
                                   int16_t *screen_x, int16_t *screen_y);

/*
 * Check if a sprite at screen coordinates is visible (any part on screen).
 * This is for sprites that are already in screen-space (not world coordinates).
 * 
 * @param vp        Viewport (uses width/height for screen bounds)
 * @param screen_x  Screen X coordinate of sprite
 * @param screen_y  Screen Y coordinate of sprite
 * @param width     Sprite width in pixels
 * @param height    Sprite height in pixels
 * @return          1 if any part visible, 0 if fully off-screen
 */
int retro_viewport_is_visible_screen(const retro_viewport_t *vp,
                                     int16_t screen_x, int16_t screen_y,
                                     uint16_t width, uint16_t height);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_VIEWPORT_H */
