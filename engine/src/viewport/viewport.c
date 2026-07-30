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

int retro_viewport_intersects(const retro_viewport_t *vp, const retro_rect_t *rect)
{
    /* Check if rectangles do NOT overlap (easier logic), then negate */
    
    /* rect is completely to the left of viewport */
    if (rect->x + rect->width <= vp->x) return 0;
    
    /* rect is completely to the right of viewport */
    if (rect->x >= vp->x + vp->width) return 0;
    
    /* rect is completely above viewport */
    if (rect->y + rect->height <= vp->y) return 0;
    
    /* rect is completely below viewport */
    if (rect->y >= vp->y + vp->height) return 0;
    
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
