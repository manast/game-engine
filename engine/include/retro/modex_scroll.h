/*
 * Mode X Hardware Scrolling API
 * 
 * Provides hardware-accelerated scrolling similar to Mode 0Dh tilemap engine.
 * Supports both horizontal scrollers (platformers) and vertical scrollers (shmups).
 * 
 * Key differences from Mode 0Dh:
 * - 256 colors instead of 16
 * - 80 bytes/row instead of 40 (half the vertical capacity)
 * - Pel panning range 0-3 instead of 0-7
 * - Coarse scroll unit is 4 pixels instead of 8
 */
#ifndef RETRO_MODEX_SCROLL_H
#define RETRO_MODEX_SCROLL_H

#include <stdint.h>

/* ============================================================================
 * SCROLL MODE CONFIGURATION
 * ============================================================================ */

/**
 * Scroll mode determines memory layout and capabilities.
 */
typedef enum {
    RETRO_MODEX_SCROLL_HORIZONTAL,  /* Unlimited horiz, limited vert (platformers) */
    RETRO_MODEX_SCROLL_VERTICAL     /* Unlimited vert, limited horiz (shmups) */
} retro_modex_scroll_mode_t;

/**
 * Horizontal mode: Cache size affects vertical scroll capacity.
 * Values are VRAM offsets where cache begins.
 * 
 * VRAM is a CACHE - tiles/sprites are streamed from RAM as needed!
 * These limits are concurrent capacity, not total game content.
 */
typedef enum {
    RETRO_MODEX_HCACHE_512B  = 0xFE00,  /* 2 tiles,   max 24 tile rows (minimalist) */
    RETRO_MODEX_HCACHE_1KB   = 0xFC00,  /* 4 tiles,   max 24 tile rows */
    RETRO_MODEX_HCACHE_2KB   = 0xF800,  /* 8 tiles,   max 24 tile rows */
    RETRO_MODEX_HCACHE_4KB   = 0xF000,  /* 16 tiles,  max 23 tile rows (recommended) */
    RETRO_MODEX_HCACHE_8KB   = 0xE000,  /* 32 tiles,  max 21 tile rows */
    RETRO_MODEX_HCACHE_16KB  = 0xC000,  /* 64 tiles,  max 18 tile rows (boss rooms) */
    RETRO_MODEX_HCACHE_32KB  = 0x8000   /* 128 tiles, max 11 tile rows (special) */
} retro_modex_hcache_t;

/**
 * Vertical mode: Stride affects horizontal slack (dodging room).
 * Values are bytes per scanline.
 */
typedef enum {
    RETRO_MODEX_VSLACK_0_TILES  = 80,   /* No horizontal scroll, max vertical */
    RETRO_MODEX_VSLACK_1_TILE   = 88,   /* ±16 pixels horizontal */
    RETRO_MODEX_VSLACK_2_TILES  = 96,   /* ±32 pixels horizontal */
    RETRO_MODEX_VSLACK_3_TILES  = 104,  /* ±48 pixels horizontal */
    RETRO_MODEX_VSLACK_4_TILES  = 112,  /* ±64 pixels horizontal */
    RETRO_MODEX_VSLACK_5_TILES  = 120   /* ±80 pixels horizontal */
} retro_modex_vslack_t;

/* ============================================================================
 * CONFIGURATION STRUCTURES
 * ============================================================================ */

/**
 * Scroll system configuration.
 */
typedef struct {
    retro_modex_scroll_mode_t mode;
    
    union {
        /* For RETRO_MODEX_SCROLL_HORIZONTAL */
        struct {
            retro_modex_hcache_t cache_size;
        } horizontal;
        
        /* For RETRO_MODEX_SCROLL_VERTICAL */
        struct {
            retro_modex_vslack_t stride;
            uint16_t cache_base;    /* VRAM offset for tile cache (top of VRAM) */
        } vertical;
    };
    
    /* Map dimensions in tiles */
    uint16_t map_width;
    uint16_t map_height;
    
    /* Tile data source (in RAM - will be cached to VRAM as needed) */
    const uint8_t __far *tile_data;     /* Linear tile data, 256 bytes per tile */
    uint16_t tile_count;                /* Number of tiles in tileset */
    
    /* Map data source */
    const uint8_t __far *map_data;      /* Map tile indices (1 byte per tile) */
} retro_modex_scroll_config_t;

/**
 * Computed layout information (returned after init).
 */
typedef struct {
    uint16_t stride;            /* Bytes per scanline */
    uint16_t buffer_rows;       /* Total pixel rows in scroll buffer */
    uint16_t max_map_height;    /* Maximum map height in tiles */
    uint16_t cache_base;        /* VRAM offset where tile cache starts */
    uint16_t cache_size;        /* Bytes available for tile cache */
    uint16_t cache_tiles;       /* Number of 16×16 tiles that fit */
    uint16_t scratch_base;      /* VRAM offset for sprite background saves */
    uint16_t scratch_slots;     /* Number of 16×16 background save slots */
    int16_t min_scroll_x;       /* Minimum X scroll (pixels) */
    int16_t max_scroll_x;       /* Maximum X scroll (pixels) */
} retro_modex_scroll_layout_t;

/**
 * Runtime scroll state.
 */
typedef struct {
    /* Configuration */
    retro_modex_scroll_mode_t mode;
    uint16_t stride;
    uint16_t map_width;
    uint16_t map_height;
    
    /* Tile data pointers */
    const uint8_t __far *tile_data;
    const uint8_t __far *map_data;
    
    /* VRAM layout */
    uint16_t cache_base;
    uint16_t scratch_base;
    
    /* Circular buffer tracking */
    uint16_t buf_pixel_row;     /* VRAM row of top-left visible pixel */
    uint8_t buf_col_0;          /* Buffer column index of leftmost visible tile */
    int16_t first_map_col;      /* Map tile X at buffer column 0 */
    int16_t first_map_row;      /* Map tile Y at buffer row 0 (vertical mode) */
    
    /* Current scroll position (world coordinates) */
    int16_t scroll_x;
    int16_t scroll_y;
    
    /* Previous scroll position (for delta detection) */
    int16_t prev_scroll_x;
    int16_t prev_scroll_y;
    
    /* Tile cache management */
    uint16_t tile_cache_lru[256];   /* LRU tracking for tile eviction */
    uint8_t tile_cache_loaded[32];  /* Bitmap: which tiles are in VRAM */
} retro_modex_scroll_state_t;

/* ============================================================================
 * ERROR CODES
 * ============================================================================ */

typedef enum {
    RETRO_MODEX_SCROLL_OK = 0,
    RETRO_MODEX_SCROLL_ERROR_INVALID_MODE,
    RETRO_MODEX_SCROLL_ERROR_MAP_TOO_LARGE,
    RETRO_MODEX_SCROLL_ERROR_INCOMPATIBLE_DIM,
    RETRO_MODEX_SCROLL_ERROR_OUT_OF_VRAM,
    RETRO_MODEX_SCROLL_ERROR_NOT_INITIALIZED
} retro_modex_scroll_error_t;

/* ============================================================================
 * INITIALIZATION
 * ============================================================================ */

/**
 * Initialize Mode X scroll system with given configuration.
 * 
 * - Sets VGA to Mode X (320×200, unchained)
 * - Configures CRTC stride register
 * - Allocates VRAM regions (buffer, cache, scratch)
 * - Validates dimensions against hardware constraints
 * 
 * @param config    User configuration
 * @param layout    Output: computed VRAM layout
 * @param state     Output: initialized state
 * @return          Error code (0 = success)
 */
retro_modex_scroll_error_t retro_modex_scroll_init(
    const retro_modex_scroll_config_t *config,
    retro_modex_scroll_layout_t *layout,
    retro_modex_scroll_state_t *state
);

/**
 * Query layout for given configuration without initializing.
 * Useful for checking constraints before committing.
 */
retro_modex_scroll_error_t retro_modex_scroll_query_layout(
    const retro_modex_scroll_config_t *config,
    retro_modex_scroll_layout_t *layout
);

/**
 * Shutdown scroll system and restore text mode.
 */
void retro_modex_scroll_shutdown(void);

/* ============================================================================
 * SCROLLING
 * ============================================================================ */

/**
 * Set scroll position in world coordinates.
 * 
 * Does NOT update hardware - call retro_modex_scroll_update() after.
 * 
 * @param state     Scroll state
 * @param x         World X position (left edge of view)
 * @param y         World Y position (top edge of view)
 */
void retro_modex_scroll_set(retro_modex_scroll_state_t *state,
                            int16_t x, int16_t y);

/**
 * Update scroll buffer based on position change.
 * 
 * - Detects which tile columns/rows need to be drawn
 * - Loads tiles from RAM to VRAM cache if needed
 * - Draws new tile columns/rows to scroll buffer
 * - For horizontal mode: updates mirror region
 * 
 * Call this BEFORE retro_modex_scroll_apply().
 * 
 * @param state     Scroll state
 */
void retro_modex_scroll_update(retro_modex_scroll_state_t *state);

/**
 * Apply scroll position to VGA hardware.
 * 
 * Sets CRTC Start Address and Pel Panning registers.
 * Call during VBLANK for tear-free scrolling!
 * 
 * @param state     Scroll state
 */
void retro_modex_scroll_apply(retro_modex_scroll_state_t *state);

/* ============================================================================
 * TILE CACHE MANAGEMENT
 * ============================================================================ */

/**
 * Ensure a tile is loaded in VRAM cache.
 * 
 * If tile is already cached, returns immediately.
 * If not, loads from RAM and may evict LRU tile.
 * 
 * @param state     Scroll state
 * @param tile_id   Tile index in tileset
 * @return          VRAM offset of tile in cache
 */
uint16_t retro_modex_scroll_cache_tile(retro_modex_scroll_state_t *state,
                                        uint16_t tile_id);

/**
 * Pre-load tiles for a region (warm cache before scrolling there).
 * 
 * @param state     Scroll state
 * @param start_col Map column to start loading from
 * @param start_row Map row to start loading from
 * @param cols      Number of columns to load
 * @param rows      Number of rows to load
 */
void retro_modex_scroll_preload(retro_modex_scroll_state_t *state,
                                 int16_t start_col, int16_t start_row,
                                 uint16_t cols, uint16_t rows);

/**
 * Clear tile cache (e.g., on level change).
 */
void retro_modex_scroll_clear_cache(retro_modex_scroll_state_t *state);

/* ============================================================================
 * UTILITY
 * ============================================================================ */

/**
 * Fill entire visible buffer with tiles.
 * Call after init for initial display.
 */
void retro_modex_scroll_fill_buffer(retro_modex_scroll_state_t *state);

/**
 * Convert world coordinates to screen coordinates.
 */
void retro_modex_scroll_world_to_screen(const retro_modex_scroll_state_t *state,
                                         int16_t world_x, int16_t world_y,
                                         int16_t *screen_x, int16_t *screen_y);

/**
 * Get current visible map region (for culling).
 */
void retro_modex_scroll_get_visible(const retro_modex_scroll_state_t *state,
                                     int16_t *out_col, int16_t *out_row,
                                     uint16_t *out_width, uint16_t *out_height);

/* ============================================================================
 * VSYNC AND TIMING
 * ============================================================================ */

/**
 * Wait for vertical blank start.
 * Call before retro_modex_scroll_apply() for tear-free updates.
 */
void retro_modex_wait_vblank(void);

/**
 * Wait for display period (end of vblank).
 * Useful for timing sprite operations.
 */
void retro_modex_wait_display(void);

#endif /* RETRO_MODEX_SCROLL_H */
