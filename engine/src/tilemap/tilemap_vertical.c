/**
 * @file tilemap_vertical.c
 * @brief Vertical scroller mode (80-byte stride, unlimited vertical)
 */

#include <stdlib.h>
#include "tilemap_internal.h"

/* ============================================================================
 * VERTICAL MODE UPDATE LOGIC
 * ========================================================================= */

void tilemap_update_vertical(
    retro_tilemap_t *tilemap,
    int16_t dx,
    int16_t dy)
{
    uint16_t new_first_col;
    uint16_t new_first_row;
    int16_t col_delta;
    int16_t row_delta;
    int16_t i;
    uint16_t map_col;
    uint16_t screen_col;
    int16_t map_col_signed;
    uint16_t map_row;
    uint16_t screen_row;
    
    if (dx == 0 && dy == 0) {
        return;  /* No scroll change */
    }
    
    /* Calculate new first visible tile */
    new_first_col = (uint16_t)(tilemap->scroll_x / 16);
    new_first_row = (uint16_t)(tilemap->scroll_y / 16);
    
    col_delta = (int16_t)(new_first_col - tilemap->first_map_col);
    row_delta = (int16_t)(new_first_row - tilemap->first_map_row);
    
    /* Update first tile indices */
    tilemap->first_map_col = new_first_col;
    tilemap->first_map_row = new_first_row;
    
    /* Handle horizontal scrolling (limited to ±2 tiles from center) */
    if (col_delta != 0) {
        /* Update buffer column (no circular wrap for vertical mode) */
        tilemap->buf_col_0 = new_first_col;
        
        /* Clamp to map width (24 tiles max) */
        if (tilemap->buf_col_0 + tilemap->tiles_x > tilemap->map_width) {
            tilemap->buf_col_0 = tilemap->map_width - tilemap->tiles_x;
        }
        
        /* Draw new columns */
        if (col_delta > 0) {
            /* Scrolling right: draw new columns on right edge */
            for (i = 0; i < col_delta && i < 24; i++) {
                map_col = new_first_col + tilemap->tiles_x - 1 + i;
                screen_col = tilemap->tiles_x - 1 + i;
                
                /* Clamp to map width */
                if (map_col >= tilemap->map_width) {
                    map_col = tilemap->map_width - 1;
                }
                
                tilemap_draw_column(tilemap, screen_col, map_col);
            }
        } else {
            /* Scrolling left: draw new columns on left edge */
            for (i = 0; i < -col_delta && i < 24; i++) {
                map_col_signed = (int16_t)new_first_col - i - 1;
                screen_col = i;
                
                /* Clamp to map */
                if (map_col_signed < 0) {
                    map_col_signed = 0;
                }
                
                tilemap_draw_column(tilemap, screen_col, (uint16_t)map_col_signed);
            }
        }
    }
    
    /* Handle vertical scrolling (unlimited, natural 64KB wrap) */
    if (row_delta != 0) {
        /* Update pixel row (absolute, no manual wrap check) */
        /* The 80-byte stride naturally wraps at 64KB boundary */
        tilemap->buf_pixel_row += (row_delta * 16);
        
        /* Natural wrap: 64KB / 80 = 819 rows, wraps automatically */
        /* No explicit wrap check needed! */
        
        /* Draw new rows */
        if (row_delta > 0) {
            /* Scrolling down: draw new rows at bottom */
            for (i = 0; i < row_delta && i < 13; i++) {
                map_row = new_first_row + tilemap->tiles_y - 1 + i;
                screen_row = (tilemap->buf_pixel_row / 16) + tilemap->tiles_y - 1 + i;
                
                /* Wrap map vertically (circular) */
                map_row = map_row % tilemap->map_height;
                
                tilemap_draw_row(tilemap, screen_row, map_row);
            }
        } else {
            /* Scrolling up: draw new rows at top */
            for (i = 0; i < -row_delta && i < 13; i++) {
                map_row = new_first_row - i - 1;
                screen_row = (tilemap->buf_pixel_row / 16) - i - 1;
                
                /* Wrap map vertically */
                if (map_row >= tilemap->map_height) {
                    map_row = tilemap->map_height - ((-(int16_t)map_row) % tilemap->map_height);
                }
                
                tilemap_draw_row(tilemap, screen_row, map_row);
            }
        }
    }
}
