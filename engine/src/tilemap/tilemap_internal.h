/**
 * @file tilemap_internal.h
 * @brief Internal data structures and helpers for tilemap system
 * 
 * Based on working tile_demo implementation with stride 84 mirroring.
 */

#ifndef RETRO_TILEMAP_INTERNAL_H
#define RETRO_TILEMAP_INTERNAL_H

#include "retro/base_types.h"
#include "retro/tilemap.h"
#include <dos.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * CONSTANTS (from working tile_demo)
 * ========================================================================= */

/* Horizontal mode constants (stride 84 with mirroring) */
#define TILEMAP_STRIDE_HORIZONTAL   84    /* 42 tiles × 2 bytes for mirroring */
#define TILEMAP_TILES_X             21    /* 20 visible + 1 slack */
#define TILEMAP_TILES_Y             14    /* 13 visible + 1 slack */
#define TILEMAP_VISIBLE_TILES_X     20
#define TILEMAP_VISIBLE_TILES_Y     13
#define TILEMAP_TILE_SIZE           16
#define TILEMAP_TILE_DATA_SIZE      32    /* 2 bytes/row × 16 rows per plane */

/* Buffer geometry */
#define TILEMAP_BUFFER_ROWS         731   /* 0xF000 / 84 = max pixel rows */
#define TILEMAP_BUFFER_TILE_ROWS    45    /* 731 / 16 = tile rows before cache */

/* Tile cache location */
#define TILEMAP_CACHE_BASE          0xF000
#define TILEMAP_MAX_TILES           128   /* (0x10000 - 0xF000) / 32 */

/* ============================================================================
 * INTERNAL DATA STRUCTURES
 * ========================================================================= */

/**
 * @brief Internal tilemap state
 */
struct retro_tilemap_s {
    /* Mode configuration */
    retro_scroll_mode_t mode;
    uint16_t stride;                  /* 84 for horizontal, 80 for vertical */
    
    /* Map dimensions */
    uint16_t map_width;               /* tiles */
    uint16_t map_height;              /* tiles */
    uint16_t tile_size;               /* pixels (always 16) */
    
    /* Scroll state (world coordinates in pixels) */
    int16_t scroll_x;
    int16_t scroll_y;
    int16_t last_scroll_x;
    int16_t last_scroll_y;
    uint8_t tile_scroll_x;           /* 0-15 pixel offset within leftmost tile */
    uint8_t tile_scroll_y;           /* 0-15 pixel offset within top tile */
    
    /* Buffer tracking (horizontal mode) */
    int16_t first_map_col;            /* World tile column at buf_col_0 */
    int16_t first_map_row;            /* World tile row at buf_pixel_row */
    uint8_t buf_col_0;                /* Circular column index (0 to TILES_X-1) */
    uint16_t buf_pixel_row;           /* VRAM pixel row for first_map_row */
    
    /* Cache management */
    uint16_t cache_offset;            /* VRAM offset where cache begins */
    uint16_t cache_size;              /* tiles */
    uint16_t tile_offsets[256];       /* VRAM offset for each tile */
    
    /* Pre-converted tile planes for cache upload */
    uint8_t tile_planes[4][32];       /* Temporary buffer for conversion */
    
    /* Map data */
    const uint8_t *map_data;          /* Tile indices */
    
    /* Visible tile dimensions */
    uint16_t tiles_x;                 /* TILEMAP_TILES_X */
    uint16_t tiles_y;                 /* TILEMAP_TILES_Y */
};

/* ============================================================================
 * INTERNAL HELPER FUNCTIONS
 * ========================================================================= */

/**
 * @brief Calculate stride and cache location for a given mode
 */
void tilemap_calculate_layout(
    retro_scroll_mode_t mode,
    uint16_t *out_stride,
    uint16_t *out_cache_offset,
    uint16_t *out_cache_capacity
);

/**
 * @brief Configure VGA CRTC stride register
 */
void tilemap_configure_crtc_stride(uint16_t stride);

/**
 * @brief Convert chunky 16×16 tile to planar format
 * 
 * @param tile Source tile data (256 bytes, 16×16 pixels, 1 byte per pixel)
 * @param planes Output planar data (4 planes × 32 bytes each)
 */
void tilemap_convert_to_planar(
    const uint8_t tile[16][16],
    uint8_t planes[4][32]
);

/**
 * @brief Upload pre-converted planar tile to VRAM cache
 * 
 * @param offset VRAM offset in cache
 * @param planes Planar tile data (4 planes × 32 bytes)
 */
void tilemap_upload_tile_to_cache(
    uint16_t offset,
    uint8_t planes[4][32]
);

/**
 * @brief Get map tile index at position (with wrapping)
 */
uint8_t tilemap_get_map_tile(
    const retro_tilemap_t *tilemap,
    int16_t col,
    int16_t row
);

/* ============================================================================
 * MIRRORING FUNCTIONS (stride 84 horizontal mode)
 * ========================================================================= */

/**
 * @brief Mirror full row (42 bytes) - used during initial fill
 * NOTE: Caller must have Write Mode 1 already enabled!
 */
void tilemap_mirror_full_row(uint16_t vram_row);

/**
 * @brief Mirror one column across all visible pixel rows
 * Called after drawing a tile column during horizontal scroll.
 * Optimized: single loop with pointer arithmetic, no per-row overhead.
 */
void tilemap_mirror_column(uint8_t buf_col, uint16_t start_vram_row);

/**
 * @brief Mirror one column across one tile height (16 pixel rows)
 * Called after drawing a single tile row during vertical scroll.
 */
void tilemap_mirror_column_tile_row(uint8_t buf_col, uint16_t start_vram_row);

/* ============================================================================
 * TILE DRAWING FUNCTIONS
 * ========================================================================= */

/**
 * @brief Draw a full column of tiles at buf_col for world column
 */
void tilemap_draw_column(
    retro_tilemap_t *tilemap,
    int16_t world_col,
    uint8_t buf_col
);

/**
 * @brief Draw a row of tiles at vram_row for world row
 */
void tilemap_draw_row_at_vram(
    retro_tilemap_t *tilemap,
    int16_t world_row,
    uint16_t vram_row
);

/**
 * @brief Fill entire visible buffer with initial tiles
 */
void tilemap_fill_buffer(
    retro_tilemap_t *tilemap,
    int16_t start_col,
    int16_t start_row
);

/* ============================================================================
 * SCROLL FUNCTIONS
 * ========================================================================= */

/**
 * @brief Update scroll state and draw new tiles as needed
 */
void tilemap_update_scroll(retro_tilemap_t *tilemap);

/**
 * @brief Calculate VGA start address from current scroll state
 */
uint16_t tilemap_get_start_addr(const retro_tilemap_t *tilemap);

/**
 * @brief Calculate pel pan value from current scroll state
 */
uint8_t tilemap_get_pel_pan(const retro_tilemap_t *tilemap);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_TILEMAP_INTERNAL_H */
