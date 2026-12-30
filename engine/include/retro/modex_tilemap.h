/*
 * modex_tilemap.h - Mode X tilemap with hardware scrolling
 * 
 * Provides a scrollable tilemap for Mode X (320x200x256) with:
 * - Circular tile buffer (21 tiles wide for seamless horizontal wrap)
 * - Hardware scroll via CRTC Start Address and Pel Pan
 * - Tile streaming (load tiles on-demand as player scrolls)
 * - Mirror region for glitch-free wrapping
 * - Page-flip support (dual-page tile streaming)
 */

#ifndef RETRO_MODEX_TILEMAP_H
#define RETRO_MODEX_TILEMAP_H

#include <stdint.h>

/* Forward declaration - avoids circular include with pageflip.h */
struct retro_pageflip_s;

#define RETRO_MODEX_MAX_TILE_ANIMATIONS 16
#define RETRO_MODEX_TILE_SOURCE_INVALID 0xFFFFu

typedef struct {
    uint16_t strip_base;
    uint16_t frame_stride;
    uint8_t tile_index;
    uint8_t frame_count;
    uint8_t current_frame;
    uint8_t ticks_per_frame;
    uint8_t tick;
    int8_t frame_step;
} retro_modex_tile_animation_t;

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
    const uint16_t *tile_offsets; /* Optional logical tile -> VRAM source table */
    
    /* Buffer geometry */
    uint8_t buffer_tiles_x;     /* Tiles in horizontal buffer (21 for mirrored) */
    uint16_t primary_bytes;     /* Bytes in primary region (84 for 21 tiles, 256 for wide stride) */
    uint16_t buffer_pixel_rows; /* Pixel rows in vertical buffer (232 for vertical mode) */
    uint16_t vram_row_offset;   /* First VRAM row of scroll buffer (for split screen HUD) */
    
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
    const uint16_t *tile_offsets;
    uint8_t buffer_tiles_x;
    uint16_t primary_bytes;
    uint16_t buffer_pixel_rows;  /* Pixel rows in vertical buffer */
    uint16_t vram_row_offset;    /* First VRAM row of scroll buffer (for split screen HUD) */
    const uint8_t *map_data;
    uint8_t padding_tile;
    
    /* Current scroll position (world coordinates) */
    int16_t scroll_x;
    int16_t scroll_y;
    
    /* Previous frame scroll (for sprite redraw detection) */
    int16_t prev_scroll_x;
    int16_t prev_scroll_y;
    
    /* Tile streaming trackers (single-page mode) */
    int16_t prev_tile_x;        /* Left edge tile index */
    int16_t prev_right_tile;    /* Right edge tile index */
    int16_t prev_tile_y;        /* Top edge tile index */
    int16_t prev_bottom_tile;   /* Bottom edge tile index */
    
    /* Per-page tile streaming trackers (pageflip mode) */
    int16_t prev_tile_x_page[2];
    int16_t prev_right_tile_page[2];
    int16_t prev_tile_y_page[2];
    int16_t prev_bottom_tile_page[2];
    
    /* Per-page scroll tracking (pageflip mode) */
    int16_t prev_scroll_x_page[2];
    int16_t prev_scroll_y_page[2];
    
    /* Per-page tiles_streamed flag */
    uint8_t tiles_streamed_page[2];
    
    /* Maximum scroll values */
    int16_t max_scroll_x;
    int16_t max_scroll_y;
    
    /* Pre-computed hardware scroll values (set during update) */
    uint16_t hw_start_addr;
    uint8_t hw_pel_pan;

    /* Sprite sub-scroll (for fractional vertical scroll stability) */
    int8_t sprite_subscroll_y;
    
    /* Flag: were tiles streamed this frame? */
    uint8_t tiles_streamed;

    /* VRAM-resident animated tile strips */
    retro_modex_tile_animation_t
        tile_animations[RETRO_MODEX_MAX_TILE_ANIMATIONS];
    uint8_t tile_animation_lookup[256]; /* 0=static, otherwise slot+1 */
    uint8_t tile_animation_count;
    uint16_t animation_generation;
    uint16_t animation_page_generation[2];
    uint16_t animation_dirty_page[2];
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
 * Upload an opaque tile whose indices belong to a custom palette bank.
 * palette_offset is added to every pixel, including index 0.
 */
void retro_modex_tilemap_upload_tile_palette(retro_modex_tilemap_t *tm,
                                              uint8_t tile_index,
                                              const uint8_t tile_data[16][16],
                                              uint8_t palette_offset);

/*
 * Upload a tile to an explicit allocator-provided VRAM offset.
 * These variants are useful for non-contiguous tilesets and animation strips.
 */
void retro_modex_tilemap_upload_tile_vram(retro_modex_tilemap_t *tm,
                                           uint16_t vram_offset,
                                           const uint8_t tile_data[16][16]);

void retro_modex_tilemap_upload_tile_vram_palette(
    retro_modex_tilemap_t *tm,
    uint16_t vram_offset,
    const uint8_t tile_data[16][16],
    uint8_t palette_offset);

/*
 * Register one-scanline phases for a logical tile. Consecutive phases begin
 * one screen stride apart. A vertically duplicated 16x16 tile therefore
 * provides 16 one-pixel scrolling phases in 32 rows.
 */
int16_t retro_modex_tilemap_add_tile_animation(
    retro_modex_tilemap_t *tm,
    uint8_t tile_index,
    uint16_t strip_base,
    uint8_t frame_count,
    uint8_t ticks_per_frame,
    uint8_t initial_frame,
    int8_t frame_step);

/*
 * Register arbitrary full-tile frames in an allocator-owned VRAM strip.
 * frame_stride is the byte distance between frame starts. For interleaved
 * 16x16 frames, use 4 for side-by-side frames or 16 * screen_stride for
 * vertically stacked frames. Returns the animation slot, or -1 if invalid.
 */
int16_t retro_modex_tilemap_add_tile_animation_strided(
    retro_modex_tilemap_t *tm,
    uint8_t tile_index,
    uint16_t strip_base,
    uint8_t frame_count,
    uint16_t frame_stride,
    uint8_t ticks_per_frame,
    uint8_t initial_frame,
    int8_t frame_step);

/* Return the active frame's VRAM source, or TILE_SOURCE_INVALID if static. */
uint16_t retro_modex_tilemap_get_tile_animation_source(
    const retro_modex_tilemap_t *tm,
    uint8_t tile_index);

/* Advance all tile animations once per game frame. */
void retro_modex_tilemap_update_animations(retro_modex_tilemap_t *tm);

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
 * Set the logical origin used by retro_modex_tilemap_draw_window_page().
 * A page-local room window may use negative origins to center map axes that
 * are smaller than the viewport.
 */
void retro_modex_tilemap_set_window_origin(retro_modex_tilemap_t *tm,
                                            int16_t origin_x,
                                            int16_t origin_y);

/* Select the tile drawn outside page-window map bounds (default: tile 0). */
void retro_modex_tilemap_set_padding_tile(retro_modex_tilemap_t *tm,
                                           uint8_t tile_index);

/*
 * Set scroll position in 8.8 fixed point (fractional scroll support)
 * Also updates sprite sub-scroll phase for stable sprite rendering.
 */
void retro_modex_tilemap_set_scroll_fixed(retro_modex_tilemap_t *tm,
                                           int32_t scroll_x_fp, int32_t scroll_y_fp);

/*
 * Set sprite sub-scroll offset (pixels)
 * Use for fractional vertical scroll (e.g. 0.5 px/frame) to keep sprites stable.
 */
void retro_modex_tilemap_set_sprite_subscroll(retro_modex_tilemap_t *tm,
                                               int8_t subscroll_y);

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
 * Calculate VRAM addresses for a 32x32 sprite composed of four 16x16 quads.
 * Uses world coordinates and returns per-quad x offsets for unaligned blitters.
 */
void retro_modex_tilemap_calc_sprite_vram_quads(const retro_modex_tilemap_t *tm,
                                                int16_t world_x, int16_t world_y,
                                                uint16_t vram_out[4],
                                                uint8_t x_offset_out[4]);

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

/*============================================================================
 * PAGE-FLIP AWARE API
 * 
 * These functions handle dual-page tile streaming for page-flip rendering.
 * Each page maintains independent tile edge trackers, so tiles are correctly
 * streamed to whichever page is being rendered.
 * 
 * Usage pattern:
 *   int page = retro_pageflip_get_draw_page(&pf);
 *   retro_modex_tilemap_set_scroll(tm, scroll_x, scroll_y);
 *   retro_modex_tilemap_stream_tiles_page(tm, page, &pf);
 *   // ... render sprites ...
 *   retro_pageflip_flip(&pf, scroll_x, scroll_y);
 *   retro_modex_tilemap_commit_frame_page(tm, page);
 *============================================================================*/

/*
 * Draw the initial visible area on a specific page.
 * 
 * Call once per page during setup to fill both pages with tile data.
 * The page column offset is obtained from the pageflip context.
 * 
 * @param tm        Tilemap state
 * @param page      Page index (0 or 1)
 * @param pf        Pageflip context (provides page column offset)
 */
void retro_modex_tilemap_draw_initial_page(retro_modex_tilemap_t *tm,
                                            int page,
                                            const struct retro_pageflip_s *pf);

/*
 * Draw a tile-aligned viewport window into one page.
 *
 * Unlike the circular page API, this stores the current coarse tile window at
 * a fixed page-local inset. The caller presents it with only the fine 0-15
 * pixel camera offsets. This is intended for multidirectional page-flipped
 * rooms whose complete world cannot reside twice in VRAM.
 *
 * The current implementation requires 16x16 tiles and packed tile cache
 * storage (screen_stride < 256). Returns 1 on success, 0 if the window does
 * not fit the page or the layout is unsupported.
 */
uint8_t retro_modex_tilemap_draw_window_page(
    retro_modex_tilemap_t *tm,
    int page,
    const struct retro_pageflip_s *pf,
    uint16_t inset_x_bytes,
    uint16_t inset_y_rows);

/*
 * Draw a world-tile region at an explicit page-local destination.
 *
 * This is the edge-streaming companion to draw_window_page(). A one-column
 * region uses the ASM column blitter and a one-row region uses the ASM row
 * blitter, allowing a rolling page window to update only newly exposed tiles.
 * It supports packed and stride-256 interleaved tile caches. When the tilemap
 * has a primary region smaller than its stride, writes are duplicated into the
 * horizontal mirror. Map coordinates outside the room use the padding tile.
 */
uint8_t retro_modex_tilemap_draw_window_region_page(
    retro_modex_tilemap_t *tm,
    int page,
    const struct retro_pageflip_s *pf,
    int16_t map_tile_x,
    int16_t map_tile_y,
    uint16_t dest_x_bytes,
    uint16_t dest_y_rows,
    uint8_t tile_columns,
    uint8_t tile_rows);

/*
 * Stream new tiles for a specific page based on scroll position change.
 * 
 * Uses per-page tile edge trackers to detect which tiles need drawing.
 * Tiles are written to the correct page column offset.
 * 
 * @param tm        Tilemap state
 * @param page      Page index (0 or 1) 
 * @param pf        Pageflip context (provides page column and scroll tracking)
 */
void retro_modex_tilemap_stream_tiles_page(retro_modex_tilemap_t *tm,
                                            int page,
                                            struct retro_pageflip_s *pf);

/*
 * No-mode page streaming for a frame-level Write Mode 1 session.
 * PRE-CONDITION: Write Mode 1 and all four planes are already enabled.
 * Intended for wide-stride interleaved tile caches.
 */
void retro_modex_tilemap_stream_tiles_page_no_mode(
    retro_modex_tilemap_t *tm,
    int page,
    struct retro_pageflip_s *pf);

/*
 * Redraw visible animated cells changed since this page was last rendered.
 * PRE-CONDITION: Write Mode 1 and all four planes are already enabled.
 * Returns the number of copied tiles.
 */
uint16_t retro_modex_tilemap_redraw_animated_page_no_mode(
    retro_modex_tilemap_t *tm,
    int page,
    const struct retro_pageflip_s *pf);

/*
 * Commit per-page frame state.
 * 
 * Call at end of frame to save current scroll for this page's
 * next tile streaming pass (2 frames later).
 * 
 * @param tm        Tilemap state
 * @param page      Page index (0 or 1)
 */
void retro_modex_tilemap_commit_frame_page(retro_modex_tilemap_t *tm,
                                            int page);

/*
 * Check if tiles were streamed this frame on a specific page.
 * 
 * @param tm        Tilemap state
 * @param page      Page index (0 or 1)
 * @return          1 if tiles were streamed, 0 otherwise
 */
uint8_t retro_modex_tilemap_tiles_streamed_page(const retro_modex_tilemap_t *tm,
                                                 int page);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_MODEX_TILEMAP_H */
