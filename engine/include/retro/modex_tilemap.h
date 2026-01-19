/*
 * modex_tilemap.h - Mode X tilemap with hardware scrolling
 * 
 * Provides a scrollable tilemap for Mode X (320x200x256) with:
 * - Circular tile buffer (21 tiles wide for seamless horizontal wrap)
 * - Hardware scroll via CRTC Start Address and Pel Pan
 * - Tile streaming (load tiles on-demand as player scrolls)
 * - Mirror region for glitch-free wrapping
 */

#ifndef RETRO_MODEX_TILEMAP_H
#define RETRO_MODEX_TILEMAP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Tilemap configuration
 */
typedef struct {
    /* Map dimensions in tiles */
    uint16_t map_width;
    uint16_t map_height;
    
    /* Tile size (typically 16x16) */
    uint8_t tile_size;
    
    /* Screen parameters */
    uint16_t screen_width;
    uint16_t screen_height;
    uint16_t screen_stride;     /* Bytes per scanline (168 for mirrored) */
    
    /* VRAM locations */
    uint16_t tile_cache_addr;   /* Where tiles are cached in VRAM */
    uint16_t tile_stride;       /* Bytes per cached tile (64 for 16x16) */
    
    /* Buffer geometry */
    uint8_t buffer_tiles_x;     /* Tiles in horizontal buffer (21 for mirrored) */
    uint16_t primary_bytes;     /* Bytes in primary region (84 for 21 tiles, 256 for wide stride) */
    uint16_t buffer_pixel_rows; /* Pixel rows in vertical buffer (232 for vertical mode) */
    
    /* Map data pointer */
    const uint8_t *map_data;    /* 2D array: map_data[row * map_width + col] */
} retro_modex_tilemap_config_t;

/*
 * Tilemap state
 */
typedef struct {
    /* Configuration (copied from init) */
    uint16_t map_width;
    uint16_t map_height;
    uint8_t tile_size;
    uint16_t screen_width;
    uint16_t screen_height;
    uint16_t screen_stride;
    uint16_t tile_cache_addr;
    uint16_t tile_stride;
    uint8_t buffer_tiles_x;
    uint16_t primary_bytes;
    uint16_t buffer_pixel_rows;  /* Pixel rows in vertical buffer */
    const uint8_t *map_data;
    
    /* Current scroll position (world coordinates) */
    int16_t scroll_x;
    int16_t scroll_y;
    
    /* Previous frame scroll (for sprite redraw detection) */
    int16_t prev_scroll_x;
    int16_t prev_scroll_y;
    
    /* Tile streaming trackers */
    int16_t prev_tile_x;        /* Left edge tile index */
    int16_t prev_right_tile;    /* Right edge tile index */
    int16_t prev_tile_y;        /* Top edge tile index */
    int16_t prev_bottom_tile;   /* Bottom edge tile index */
    
    /* Maximum scroll values */
    int16_t max_scroll_x;
    int16_t max_scroll_y;
    
    /* Pre-computed hardware scroll values (set during update) */
    uint16_t hw_start_addr;
    uint8_t hw_pel_pan;
    
    /* Flag: were tiles streamed this frame? */
    uint8_t tiles_streamed;
} retro_modex_tilemap_t;

/*
 * Initialize tilemap with configuration
 */
void retro_modex_tilemap_init(retro_modex_tilemap_t *tm,
                               const retro_modex_tilemap_config_t *config);

/*
 * Upload a tile to the VRAM cache
 * tile_index: Index in tile cache (0, 1, 2, ...)
 * tile_data: 16x16 array of palette indices
 */
void retro_modex_tilemap_upload_tile(retro_modex_tilemap_t *tm,
                                      uint8_t tile_index,
                                      const uint8_t tile_data[16][16]);

/*
 * Draw the initial visible area
 * Call this once after uploading tiles, before starting the game loop
 */
void retro_modex_tilemap_draw_initial(retro_modex_tilemap_t *tm);

/*
 * Set scroll position (in pixels)
 * Clamps to valid range automatically
 */
void retro_modex_tilemap_set_scroll(retro_modex_tilemap_t *tm,
                                     int16_t scroll_x, int16_t scroll_y);

/*
 * Get current scroll position
 */
void retro_modex_tilemap_get_scroll(const retro_modex_tilemap_t *tm,
                                     int16_t *scroll_x, int16_t *scroll_y);

/*
 * Get maximum scroll values
 */
void retro_modex_tilemap_get_max_scroll(const retro_modex_tilemap_t *tm,
                                         int16_t *max_x, int16_t *max_y);

/*
 * Apply hardware scroll to VGA registers
 * Call this during VBLANK!
 */
void retro_modex_tilemap_apply_scroll(const retro_modex_tilemap_t *tm);

/*
 * Stream new tiles as needed based on scroll position change
 * Call this AFTER applying scroll (tiles are off-screen until next frame)
 */
void retro_modex_tilemap_stream_tiles(retro_modex_tilemap_t *tm);

/*
 * Combined update: set scroll, compute hardware values
 * Does NOT apply to VGA or stream tiles - do those separately
 */
void retro_modex_tilemap_update(retro_modex_tilemap_t *tm,
                                 int16_t scroll_x, int16_t scroll_y);

/*
 * Get tile index at map position
 */
uint8_t retro_modex_tilemap_get_tile(const retro_modex_tilemap_t *tm,
                                      uint16_t tile_x, uint16_t tile_y);

/*
 * Set tile at map position (for dynamic maps)
 * NOTE: Does not immediately update screen - call draw functions
 */
void retro_modex_tilemap_set_tile(retro_modex_tilemap_t *tm,
                                   uint16_t tile_x, uint16_t tile_y,
                                   uint8_t tile_index);

/*
 * Calculate VRAM address for a sprite at WORLD position.
 * 
 * The sprite's screen position = world_pos - scroll_pos.
 * Use this for: platformers, adventure games where sprites exist in the world.
 * 
 * Parameters:
 *   tm:          The tilemap (provides scroll position and buffer geometry)
 *   world_x:     Sprite X position in world coordinates
 *   world_y:     Sprite Y position in world coordinates
 *   x_offset:    Output: sub-pixel offset 0-3 for precise positioning
 * 
 * Returns: VRAM address where sprite should be drawn
 */
uint16_t retro_modex_tilemap_calc_sprite_vram(const retro_modex_tilemap_t *tm,
                                               int16_t world_x, int16_t world_y,
                                               uint8_t *x_offset);

/*
 * Calculate VRAM address for a sprite at SCREEN position.
 * 
 * The sprite stays at the same screen position regardless of scroll.
 * Use this for: shmups, UI elements, HUD, screen-relative sprites.
 * 
 * This is the correct function for vertical scrollers where the player
 * ship stays at a fixed screen position while the world scrolls.
 * 
 * Parameters:
 *   tm:          The tilemap (provides scroll position and buffer geometry)
 *   screen_x:    Sprite X position on screen (0 = left edge)
 *   screen_y:    Sprite Y position on screen (0 = top edge)
 *   x_offset:    Output: sub-pixel offset 0-3 for precise positioning
 * 
 * Returns: VRAM address where sprite should be drawn
 */
uint16_t retro_modex_tilemap_calc_sprite_vram_screen(const retro_modex_tilemap_t *tm,
                                                      int16_t screen_x, int16_t screen_y,
                                                      uint8_t *x_offset);

/*
 * Check if tiles were streamed this frame.
 * 
 * When tiles are streamed, sprites may need to be redrawn even if they
 * haven't moved, because tile streaming can overwrite sprite pixels.
 * 
 * Call this after stream_tiles() to determine if sprite redraw is needed.
 * 
 * Returns: 1 if tiles were streamed, 0 otherwise
 */
uint8_t retro_modex_tilemap_tiles_streamed(const retro_modex_tilemap_t *tm);

/*
 * Commit tilemap frame state.
 * 
 * Call this at the end of each frame to save current scroll position
 * for next frame's tile streaming detection. This enables accurate
 * detection of when sprites need redrawing due to tile updates.
 */
void retro_modex_tilemap_commit_frame(retro_modex_tilemap_t *tm);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_MODEX_TILEMAP_H */
