/**
 * @file tilemap.h
 * @brief Dual-architecture tilemap scrolling system with automatic mode selection
 *
 * This module provides transparent support for two distinct scrolling modes:
 * - HORIZONTAL MODE: 42-byte stride, unlimited horizontal scroll, ~48 tile rows vertical
 * - VERTICAL MODE: 80-byte stride, unlimited vertical scroll, ≤20 tiles horizontal
 *
 * The engine automatically selects the optimal mode based on tilemap dimensions
 * and validates compatibility with VGA Mode 0Dh hardware constraints.
 */

#ifndef RETRO_TILEMAP_H
#define RETRO_TILEMAP_H

#include "retro/base_types.h"
#include <stddef.h>  /* for size_t */

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * TYPE DEFINITIONS
 * ========================================================================= */

/**
 * @brief Scrolling mode architecture
 *
 * The engine uses two distinct memory layouts optimized for different
 * scrolling patterns:
 *
 * HORIZONTAL MODE (42-byte stride):
 * - Visible: 320 pixels (bytes 0-39)
 * - Slack: 16 pixels (bytes 40-41) for smooth horizontal scroll
 * - Tile cache: Top of VRAM (0xFC00+)
 * - Vertical capacity: ~48 tile rows (with 1KB cache)
 * - Horizontal capacity: Unlimited (circular buffer)
 * - Best for: Metroid, Castlevania, platformers
 *
 * VERTICAL MODE (80-byte stride):
 * - Visible: 320 pixels (bytes 0-39)
 * - Slack: 64 pixels (bytes 40-47) for horizontal scroll
 * - Tile cache: Right side of screen, doesn't block vertical wrap
 * - Vertical capacity: ~800 pixels, natural 64KB wrap for infinite scrolling
 * - Horizontal capacity: ≤24 tiles (384 pixels), ±32 pixel scroll
 * - Best for: Vertical shoot 'em ups, top-down scrollers
 */
typedef enum {
    RETRO_SCROLL_MODE_HORIZONTAL = 0,  /**< 42-byte stride, horizontal priority */
    RETRO_SCROLL_MODE_VERTICAL = 1     /**< 80-byte stride, vertical priority */
} retro_scroll_mode_t;

/**
 * @brief Error codes for tilemap operations
 */
typedef enum {
    RETRO_TILEMAP_OK = 0,                      /**< Success */
    RETRO_TILEMAP_ERROR_INVALID_PARAMS = -1,   /**< Invalid parameters */
    RETRO_TILEMAP_ERROR_INCOMPATIBLE_DIM = -2, /**< Map dimensions incompatible with architecture */
    RETRO_TILEMAP_ERROR_OUT_OF_MEMORY = -3,    /**< Insufficient VRAM cache */
    RETRO_TILEMAP_ERROR_NOT_INITIALIZED = -4   /**< Tilemap not initialized */
} retro_tilemap_error_t;

/**
 * @brief Tilemap configuration parameters
 */
typedef struct {
    uint16_t map_width;        /**< Map width in tiles (e.g., 64, 128, 256) */
    uint16_t map_height;       /**< Map height in tiles (e.g., 32, 48, 128) */
    uint16_t tile_size;        /**< Tile size in pixels (must be 16) */
    uint16_t tile_cache_size;  /**< Desired tile cache size in tiles (0 = auto) */
    const uint8_t *tile_data;  /**< Pointer to tile graphics data (opaque format) */
    const uint8_t *map_data;   /**< Pointer to map data (tile indices) */
} retro_tilemap_config_t;

/**
 * @brief Tilemap instance (opaque handle)
 */
typedef struct retro_tilemap_s retro_tilemap_t;

/**
 * @brief Viewport mapping for HUD/sprite overlays
 */
typedef struct {
    uint16_t start_addr;   /**< VRAM byte offset for top-left pixel */
    uint16_t stride;       /**< Logical stride in bytes (matches tilemap) */
    uint8_t  pel_pan;      /**< Hardware pel pan (0-7 pixels) */
    uint8_t  fine_x;       /**< Fine scroll within tile (0-15 pixels) */
    uint8_t  fine_y;       /**< Fine vertical scroll within tile (0-15 pixels) */
} retro_tilemap_overlay_view_t;

/**
 * @brief Tilemap validation result with mode recommendation
 */
typedef struct {
    bool is_compatible;                  /**< True if dimensions are compatible */
    retro_scroll_mode_t recommended_mode; /**< Recommended scrolling mode */
    uint16_t max_cache_tiles;            /**< Maximum tile cache capacity */
    uint16_t max_vertical_tiles;         /**< Maximum vertical tile range */
    char error_message[128];             /**< Human-readable error message */
} retro_tilemap_validate_result_t;

/* ============================================================================
 * VALIDATION API
 * ========================================================================= */

/**
 * @brief Validate tilemap dimensions and get mode recommendation
 *
 * Call this before creating a tilemap to check if the dimensions are
 * compatible with VGA Mode 0Dh hardware constraints.
 *
 * @param width Map width in tiles
 * @param height Map height in tiles
 * @param tile_cache_size Desired tile cache size in tiles (0 = auto)
 * @param result Output validation result
 *
 * @return RETRO_TILEMAP_OK if compatible, error code otherwise
 *
 * @note Validation rules:
 *       - Horizontal mode: width unlimited, height ≤ 48-85 tiles (depends on cache)
 *       - Vertical mode: width ≤ 24 tiles, height unlimited
 *       - Both: width ≤ 24 AND height ≤ 48 → either mode works
 *       - Neither: width > 24 AND height > 48 → INCOMPATIBLE
 */
retro_tilemap_error_t retro_tilemap_validate(
    uint16_t width,
    uint16_t height,
    uint16_t tile_cache_size,
    retro_tilemap_validate_result_t *result
);

/**
 * @brief Get human-readable description of a scrolling mode
 *
 * @param mode Scrolling mode
 * @return String description (static, do not free)
 */
const char *retro_tilemap_get_mode_name(retro_scroll_mode_t mode);

/* ============================================================================
 * TILEMAP LIFECYCLE API
 * ========================================================================= */

/**
 * @brief Create and initialize a tilemap with automatic mode selection
 *
 * The engine will:
 * 1. Validate map dimensions
 * 2. Select optimal scrolling mode (horizontal or vertical)
 * 3. Allocate VRAM cache in appropriate location
 * 4. Upload tile graphics to cache
 * 5. Configure CRTC registers for selected stride
 *
 * @param config Tilemap configuration
 * @param out_tilemap Output tilemap handle (must be freed with retro_tilemap_destroy)
 *
 * @return RETRO_TILEMAP_OK on success, error code otherwise
 *
 * @note The tilemap takes ownership of tile data and will copy it to VRAM.
 *       Original buffers can be freed after this call.
 */
retro_tilemap_error_t retro_tilemap_create(
    const retro_tilemap_config_t *config,
    retro_tilemap_t **out_tilemap
);

/**
 * @brief Destroy tilemap and free resources
 *
 * @param tilemap Tilemap handle to destroy
 */
void retro_tilemap_destroy(retro_tilemap_t *tilemap);

/**
 * @brief Get the scrolling mode in use by this tilemap
 *
 * @param tilemap Tilemap handle
 * @return Current scrolling mode
 */
retro_scroll_mode_t retro_tilemap_get_mode(const retro_tilemap_t *tilemap);

/**
 * @brief Get the logical stride (bytes per scanline) for this tilemap
 *
 * @param tilemap Tilemap handle
 * @return Stride in bytes (42 for horizontal, 80 for vertical)
 */
uint16_t retro_tilemap_get_stride(const retro_tilemap_t *tilemap);

/**
 * @brief Get the VRAM cache base offset for this tilemap
 *
 * @param tilemap Tilemap handle
 * @return VRAM offset where tile cache begins
 */
uint16_t retro_tilemap_get_cache_offset(const retro_tilemap_t *tilemap);

/* ============================================================================
 * SCROLLING API
 * ========================================================================= */

/**
 * @brief Set the scroll position (in pixels)
 *
 * @param tilemap Tilemap handle
 * @param scroll_x Horizontal scroll position (pixels)
 * @param scroll_y Vertical scroll position (pixels)
 *
 * @return RETRO_TILEMAP_OK on success, error code otherwise
 *
 * @note Constraints:
 *       - Horizontal mode: scroll_x unlimited, scroll_y limited by map height
 *       - Vertical mode: scroll_x limited to ±32 pixels, scroll_y unlimited
 */
retro_tilemap_error_t retro_tilemap_set_scroll(
    retro_tilemap_t *tilemap,
    int16_t scroll_x,
    int16_t scroll_y
);

/**
 * @brief Get current scroll position
 *
 * @param tilemap Tilemap handle
 * @param out_x Output horizontal scroll (can be NULL)
 * @param out_y Output vertical scroll (can be NULL)
 */
void retro_tilemap_get_scroll(
    const retro_tilemap_t *tilemap,
    int16_t *out_x,
    int16_t *out_y
);

/**
 * @brief Update tilemap (draw new tiles for scrolling)
 *
 * Call this once per frame before vsync. The engine will automatically
 * draw new tile rows/columns as needed based on scroll position changes.
 *
 * @param tilemap Tilemap handle
 *
 * @return RETRO_TILEMAP_OK on success, error code otherwise
 */
retro_tilemap_error_t retro_tilemap_update(retro_tilemap_t *tilemap);

/**
 * @brief Apply scroll position to CRTC (during VBLANK)
 *
 * Call this during VBLANK to update the hardware start address and
 * pel panning registers atomically.
 *
 * @param tilemap Tilemap handle
 */
void retro_tilemap_apply_scroll(retro_tilemap_t *tilemap);

/**
 * @brief Capture current overlay mapping info (start addr, pel pan, fine offsets)
 */
void retro_tilemap_begin_overlay(
    retro_tilemap_t *tilemap,
    retro_tilemap_overlay_view_t *view
);

/**
 * @brief Get the current VRAM start address for rendering overlays
 *
 * Returns the start address that will be/was set by apply_scroll().
 * Use this to calculate correct VRAM offsets for HUD/text overlays.
 *
 * @param tilemap Tilemap handle
 * @return VRAM start address (byte offset from A000:0000)
 */
uint16_t retro_tilemap_get_start_addr(const retro_tilemap_t *tilemap);

/**
 * @brief Get the first visible map tile coordinates
 *
 * Returns the world tile coordinates of the top-left visible tile.
 * Used by dirty tile systems to convert between screen and world coordinates.
 *
 * @param tilemap Tilemap handle
 * @param out_col Output: first visible map column (world tile X)
 * @param out_row Output: first visible map row (world tile Y)
 */
void retro_tilemap_get_first_tile(
    const retro_tilemap_t *tilemap,
    int16_t *out_col,
    int16_t *out_row
);

/**
 * @brief Redraw a tile at a screen tile position
 *
 * Redraws the tile from the map at the given screen position. This is useful
 * for "dirty tile" systems where overlay graphics (sprites, text) need to
 * restore the background.
 *
 * Screen tile coordinates are relative to the visible screen:
 * - (0,0) is the top-left tile
 * - (19,13) is the bottom-right tile (for 320x224 visible area)
 *
 * @param tilemap Tilemap handle
 * @param screen_tx Screen tile X (0-19)
 * @param screen_ty Screen tile Y (0-13)
 */
void retro_tilemap_redraw_tile(
    retro_tilemap_t *tilemap,
    uint8_t screen_tx,
    uint8_t screen_ty
);

/**
 * @brief Draw full visible screen (initial fill only)
 *
 * Call this once after creating the tilemap and uploading tiles to fill
 * the entire visible screen. After this, use retro_tilemap_update() which
 * only draws new tiles as scrolling reveals them.
 *
 * @param tilemap Tilemap handle
 */
void retro_tilemap_draw_full(retro_tilemap_t *tilemap);

/* ============================================================================
 * TILE FORMAT CONVERSION
 * ========================================================================= */

/**
 * @brief Convert a 16×16 chunky tile to planar format
 *
 * Converts from 256-byte chunky format (1 byte per pixel, row-major)
 * to 128-byte planar format (4 planes × 32 bytes) suitable for uploading
 * to the tile cache via retro_tilemap_upload_tile().
 *
 * @param tile Source tile data (16×16 array, 1 byte per pixel, colors 0-15)
 * @param dest Output planar data (128 bytes: plane0[32], plane1[32], ...)
 *
 * @note This is a utility function for tile asset preparation. The tilemap
 *       engine expects tiles in planar format for efficient VRAM operations.
 */
void retro_tilemap_convert_tile(
    const uint8_t tile[16][16],
    uint8_t *dest
);

/* ============================================================================
 * MAP DATA ACCESS API
 * ========================================================================= */

/**
 * @brief Get tile index from map at specified world coordinates
 *
 * Returns the tile index from the map data at the given world tile coordinates.
 * Coordinates are wrapped for infinite scrolling tilemaps.
 *
 * @param tilemap Tilemap handle
 * @param col World tile column (0 to map_width-1, wrapped)
 * @param row World tile row (0 to map_height-1, wrapped)
 * @return Tile index at that map position (0-255)
 */
uint8_t retro_tilemap_get_tile(
    const retro_tilemap_t *tilemap,
    uint16_t col,
    uint16_t row
);

/* ============================================================================
 * TILE CACHE API
 * ========================================================================= */

/**
 * @brief Get VRAM offset for a specific tile in the cache
 *
 * @param tilemap Tilemap handle
 * @param tile_index Tile index (0-255)
 * @return VRAM offset, or 0xFFFF if tile not in cache
 */
uint16_t retro_tilemap_get_tile_offset(
    const retro_tilemap_t *tilemap,
    uint8_t tile_index
);

/**
 * @brief Upload a tile to VRAM cache
 *
 * @param tilemap Tilemap handle
 * @param tile_index Tile index (0-255)
 * @param tile_data Tile graphics data (128 bytes, opaque format)
 *
 * @return RETRO_TILEMAP_OK on success, error code otherwise
 */
retro_tilemap_error_t retro_tilemap_upload_tile(
    retro_tilemap_t *tilemap,
    uint8_t tile_index,
    const uint8_t *tile_data
);

/**
 * @brief Get tile cache capacity (in number of tiles)
 *
 * @param tilemap Tilemap handle
 * @return Number of tiles that can fit in cache
 */
uint16_t retro_tilemap_get_cache_capacity(const retro_tilemap_t *tilemap);

/* ============================================================================
 * DEBUGGING / INFO API
 * ========================================================================= */

/**
 * @brief Get detailed tilemap info for debugging
 *
 * @param tilemap Tilemap handle
 * @param buffer Output buffer for info string
 * @param buffer_size Size of output buffer
 *
 * @return Number of characters written (excluding null terminator)
 *
 * @note Output format example:
 *       "Mode: HORIZONTAL, Stride: 42, Cache: 0xFC00-0xFFFF (32 tiles),
 *        Map: 128x32 tiles, Scroll: (1234, 56), Vertical range: 512 pixels"
 */
int retro_tilemap_get_info(
    const retro_tilemap_t *tilemap,
    char *buffer,
    size_t buffer_size
);

/**
 * @brief Print tilemap validation rules to stdout (for debugging)
 */
void retro_tilemap_print_validation_rules(void);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_TILEMAP_H */
