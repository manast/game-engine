/*
 * viewport.c - Viewport implementation
 */

#include "retro/viewport.h"

void retro_viewport_init(retro_viewport_t *vp,
                         int16_t x, int16_t y,
                         uint16_t width, uint16_t height)
{
    vp->x = x;
    vp->y = y;
    vp->width = width;
    vp->height = height;
}

void retro_viewport_set_position(retro_viewport_t *vp, int16_t x, int16_t y)
{
    vp->x = x;
    vp->y = y;
}

int16_t retro_viewport_fit_axis(int16_t desired_origin,
                                uint16_t world_size,
                                uint16_t viewport_size)
{
    int32_t maximum;

    if (world_size <= viewport_size) {
        return -(int16_t)((viewport_size - world_size) / 2u);
    }

    maximum = (int32_t)world_size - viewport_size;
    if (desired_origin < 0) return 0;
    if ((int32_t)desired_origin > maximum) {
        if (maximum > 32767L) return 32767;
        return (int16_t)maximum;
    }
    return desired_origin;
}

void retro_viewport_fit_world(retro_viewport_t *vp,
                              int16_t desired_x, int16_t desired_y,
                              uint16_t world_width,
                              uint16_t world_height)
{
    if (!vp) return;

    vp->x = retro_viewport_fit_axis(desired_x, world_width, vp->width);
    vp->y = retro_viewport_fit_axis(desired_y, world_height, vp->height);
}

int retro_viewport_intersects(const retro_viewport_t *vp, const retro_rect_t *rect)
{
    int32_t viewport_left = vp->x;
    int32_t viewport_top = vp->y;
    int32_t viewport_right = viewport_left + vp->width;
    int32_t viewport_bottom = viewport_top + vp->height;
    int32_t rect_left = rect->x;
    int32_t rect_top = rect->y;
    int32_t rect_right = rect_left + rect->width;
    int32_t rect_bottom = rect_top + rect->height;

    /* Check if rectangles do NOT overlap (easier logic), then negate */
    
    /* rect is completely to the left of viewport */
    if (rect_right <= viewport_left) return 0;
    
    /* rect is completely to the right of viewport */
    if (rect_left >= viewport_right) return 0;
    
    /* rect is completely above viewport */
    if (rect_bottom <= viewport_top) return 0;
    
    /* rect is completely below viewport */
    if (rect_top >= viewport_bottom) return 0;
    
    /* Rectangles overlap */
    return 1;
}

int retro_viewport_world_to_screen(const retro_viewport_t *vp,
                                   int16_t world_x, int16_t world_y,
                                   int16_t *screen_x, int16_t *screen_y)
{
    *screen_x = world_x - vp->x;
    *screen_y = world_y - vp->y;
    
    /* Check if point is on screen */
    return (*screen_x >= 0 && *screen_x < vp->width &&
            *screen_y >= 0 && *screen_y < vp->height);
}

int retro_viewport_is_visible_screen(const retro_viewport_t *vp,
                                     int16_t screen_x, int16_t screen_y,
                                     uint16_t width, uint16_t height)
{
    /* Sprite is visible if any part overlaps the screen (0,0 to width,height) */
    
    /* Fully off left edge */
    if (screen_x + (int16_t)width <= 0) return 0;
    
    /* Fully off right edge */
    if (screen_x >= (int16_t)vp->width) return 0;
    
    /* Fully off top edge */
    if (screen_y + (int16_t)height <= 0) return 0;
    
    /* Fully off bottom edge */
    if (screen_y >= (int16_t)vp->height) return 0;
    
    /* At least partially visible */
    return 1;
}
