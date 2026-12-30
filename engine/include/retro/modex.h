/*
 * Mode X VGA Graphics Engine
 * 
 * 320x200 or 320x240, 256 colors, planar mode with:
 * - Double buffering (page flip)
 * - Pixel-perfect sprite positioning (no bit shifting!)
 * - VRAM sprite cache
 * - Batch rendering with optimized plane switching
 */
#ifndef RETRO_MODEX_H
#define RETRO_MODEX_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * ERROR CODES
 * ============================================================================ */

typedef enum {
    RETRO_MODEX_OK = 0,
    RETRO_MODEX_ERROR_INVALID_HEIGHT,
    RETRO_MODEX_ERROR_INVALID_SPRITE_SIZE,
    RETRO_MODEX_ERROR_CACHE_FULL,
    RETRO_MODEX_ERROR_SPRITE_NOT_FOUND
} retro_modex_error_t;

/* ============================================================================
 * CONSTANTS
 * ============================================================================ */

#define MODEX_WIDTH             320
#define MODEX_HEIGHT_200        200
#define MODEX_HEIGHT_240        240
#define MODEX_STRIDE            80      /* 320 / 4 planes */

/* Page offsets for 320x200 */
#define MODEX_PAGE0_200         0x0000
#define MODEX_PAGE1_200         0x3E80  /* 16000 bytes */
#define MODEX_CACHE_200         0x7D00  /* ~33KB available */

/* Page offsets for 320x240 */
#define MODEX_PAGE0_240         0x0000
#define MODEX_PAGE1_240         0x4B00  /* 19200 bytes */
#define MODEX_CACHE_240         0x9600  /* ~27KB available */

/* Sprite flags */
#define MODEX_FLIP_H            0x01    /* Horizontal flip */
#define MODEX_FLIP_V            0x02    /* Vertical flip */
#define MODEX_TRANSPARENT       0x04    /* Use color 0 as transparent */

/* ============================================================================
 * DATA STRUCTURES
 * ============================================================================ */

/*
 * Sprite definition in VRAM cache
 */
typedef struct {
    uint16_t cache_offset;      /* Offset in VRAM cache */
    uint8_t width;              /* Width in pixels (must be multiple of 4) */
    uint8_t height;             /* Height in pixels */
    uint8_t width_bytes;        /* Width in bytes per plane (width / 4) */
    uint8_t plane_size;         /* Bytes per plane (width_bytes * height) */
} retro_modex_sprite_def_t;

/*
 * Sprite instance for batch rendering
 */
typedef struct {
    int16_t x;                  /* Screen X position (any value 0-319) */
    int16_t y;                  /* Screen Y position (any value 0-199/239) */
    uint16_t sprite_id;         /* Sprite definition ID */
    uint8_t flags;              /* MODEX_FLIP_H, MODEX_FLIP_V, MODEX_TRANSPARENT */
    uint8_t reserved;           /* Padding for alignment */
} retro_modex_sprite_t;

/*
 * Engine state (returned by init)
 */
typedef struct {
    uint16_t height;            /* 200 or 240 */
    uint16_t page_size;         /* Bytes per page (per plane) */
    uint16_t visible_page;      /* Current visible page offset */
    uint16_t draw_page;         /* Current draw page offset */
    uint16_t cache_base;        /* Start of sprite cache */
    uint16_t cache_size;        /* Available cache bytes */
    uint16_t cache_used;        /* Currently used cache bytes */
    uint16_t sprite_count;      /* Number of sprites registered */
} retro_modex_state_t;

/* ============================================================================
 * INITIALIZATION
 * ============================================================================ */

/*
 * Initialize Mode X with specified height
 * 
 * @param height    200 or 240
 * @param state     Output: engine state information
 * @return          Error code
 */
retro_modex_error_t retro_modex_init(uint16_t height, retro_modex_state_t *state);

/*
 * Initialize Mode X with custom stride (extended version)
 * 
 * Use this for wide-stride scrolling modes (e.g., stride 256 for vertical shooters
 * with dual pages and interleaved cache).
 * 
 * @param height    200 or 240
 * @param stride    VRAM stride in bytes (80, 128, 256, etc.)
 *                  CRTC will be set to stride/2.
 * @param state     Output: engine state information (optional, can be NULL)
 * @return          Error code
 */
retro_modex_error_t retro_modex_init_ex(uint16_t height, uint16_t stride, retro_modex_state_t *state);

/* Change the active CRTC scanline stride without resetting Mode X. */
void retro_modex_set_stride(uint16_t stride);

/* Blank or restore display output without resetting Mode X state. */
void retro_modex_set_display_enabled(uint8_t enabled);

/* Fill the complete 64KB address aperture on all four planes. */
void retro_modex_clear_vram(uint8_t color);

/*
 * Shutdown Mode X and return to text mode
 */
void retro_modex_shutdown(void);

/*
 * Get current engine state
 */
const retro_modex_state_t *retro_modex_get_state(void);

/* ============================================================================
 * PAGE MANAGEMENT
 * ============================================================================ */

/*
 * Get current draw page offset
 */
uint16_t retro_modex_get_draw_page(void);

/*
 * Get current visible page offset
 */
uint16_t retro_modex_get_visible_page(void);

/*
 * Flip pages (swap visible and draw)
 * Waits for VBLANK before flipping
 */
void retro_modex_flip(void);

/*
 * Flip pages without waiting for VBLANK
 * Use when you've already synced
 */
void retro_modex_flip_nosync(void);

/*
 * Wait for vertical blank
 */
void retro_modex_wait_vblank(void);

/*
 * Clear current draw page to specified color
 */
void retro_modex_clear(uint8_t color);

/* ============================================================================
 * SPRITE MANAGEMENT
 * ============================================================================ */

/*
 * Upload a sprite to VRAM cache
 * 
 * Converts linear pixel data to Mode X planar format.
 * Width must be a multiple of 4.
 * 
 * @param sprite_id     ID to assign (0-65535)
 * @param linear_data   Linear pixel data (width * height bytes)
 * @param width         Sprite width (must be multiple of 4)
 * @param height        Sprite height
 * @return              Error code
 */
retro_modex_error_t retro_modex_sprite_upload(
    uint16_t sprite_id,
    const uint8_t *linear_data,
    uint8_t width,
    uint8_t height
);

/*
 * Upload pre-converted planar sprite data
 * 
 * Data must already be in Mode X planar format:
 * [plane0 data][plane1 data][plane2 data][plane3 data]
 * 
 * @param sprite_id     ID to assign
 * @param planar_data   Planar pixel data
 * @param width         Sprite width (must be multiple of 4)
 * @param height        Sprite height
 * @return              Error code
 */
retro_modex_error_t retro_modex_sprite_upload_planar(
    uint16_t sprite_id,
    const uint8_t *planar_data,
    uint8_t width,
    uint8_t height
);

/*
 * Get sprite definition by ID
 */
const retro_modex_sprite_def_t *retro_modex_sprite_get(uint16_t sprite_id);

/*
 * Free all sprites and reset cache
 */
void retro_modex_sprite_clear_cache(void);

/* ============================================================================
 * SPRITE RENDERING
 * ============================================================================ */

/*
 * Draw a single sprite (opaque - no transparency)
 * 
 * @param x             Screen X position (0-319)
 * @param y             Screen Y position (0-199/239)
 * @param sprite_id     Sprite to draw
 * @param flags         MODEX_FLIP_H, MODEX_FLIP_V
 */
void retro_modex_sprite_blit(
    int16_t x, int16_t y,
    uint16_t sprite_id,
    uint8_t flags
);

/*
 * Draw a single sprite with transparency (color 0 = transparent)
 * 
 * @param x             Screen X position
 * @param y             Screen Y position
 * @param sprite_id     Sprite to draw
 * @param flags         MODEX_FLIP_H, MODEX_FLIP_V
 */
void retro_modex_sprite_blit_masked(
    int16_t x, int16_t y,
    uint16_t sprite_id,
    uint8_t flags
);

/*
 * Draw multiple sprites in a batch
 * 
 * Optimizes plane switching by grouping operations.
 * Sprites are drawn in array order (last on top).
 * 
 * @param sprites       Array of sprite instances
 * @param count         Number of sprites
 */
void retro_modex_sprite_batch(
    const retro_modex_sprite_t *sprites,
    uint16_t count
);

/* ============================================================================
 * DRAWING PRIMITIVES
 * ============================================================================ */

/*
 * Set a single pixel
 */
void retro_modex_pixel(int16_t x, int16_t y, uint8_t color);

/*
 * Get a single pixel
 */
uint8_t retro_modex_get_pixel(int16_t x, int16_t y);

/*
 * Draw a horizontal line (optimized)
 */
void retro_modex_hline(int16_t x1, int16_t x2, int16_t y, uint8_t color);

/*
 * Draw a vertical line
 */
void retro_modex_vline(int16_t x, int16_t y1, int16_t y2, uint8_t color);

/*
 * Fill a rectangle
 */
void retro_modex_fill_rect(int16_t x, int16_t y, 
                            int16_t width, int16_t height,
                            uint8_t color);

/* ============================================================================
 * PALETTE
 * ============================================================================ */

/*
 * Set a single palette entry
 */
void retro_modex_palette_set(uint8_t index, uint8_t r, uint8_t g, uint8_t b);

/*
 * Set multiple palette entries
 */
void retro_modex_palette_set_range(uint8_t start, uint8_t count,
                                    const uint8_t *rgb_data);

/*
 * Load a 256-color palette (768 bytes: 256 × RGB)
 */
void retro_modex_palette_load(const uint8_t *palette);

/*
 * Fade palette to black (blocking)
 */
void retro_modex_palette_fade_out(uint8_t steps, uint8_t delay_ms);

/*
 * Fade palette from black (blocking)
 */
void retro_modex_palette_fade_in(const uint8_t *target_palette,
                                  uint8_t steps, uint8_t delay_ms);

/* ============================================================================
 * VRAM DIRECT ACCESS
 * ============================================================================ */

/*
 * Copy data to VRAM (handles plane selection)
 * 
 * @param dest_offset   VRAM offset (single plane address space)
 * @param plane_mask    Which planes to write (0x01-0x0F)
 * @param data          Source data
 * @param count         Bytes to write
 */
void retro_modex_vram_write(uint16_t dest_offset, uint8_t plane_mask,
                             const uint8_t *data, uint16_t count);

/* Upload plane-major RAM with configurable row and plane strides. */
void retro_modex_vram_write_rect_planar(uint16_t dest_offset,
                                         const uint8_t *plane_major_data,
                                         uint16_t width_bytes,
                                         uint16_t height_rows,
                                         uint16_t dest_stride,
                                         uint16_t source_stride,
                                         uint16_t source_plane_stride);

/*
 * Copy data from VRAM
 * 
 * @param src_offset    VRAM offset
 * @param plane         Which plane to read (0-3)
 * @param data          Destination buffer
 * @param count         Bytes to read
 */
void retro_modex_vram_read(uint16_t src_offset, uint8_t plane,
                            uint8_t *data, uint16_t count);

/*
 * Copy within VRAM (fast, uses VGA latches)
 * 
 * @param dest_offset   Destination VRAM offset
 * @param src_offset    Source VRAM offset
 * @param count         Bytes to copy (all planes)
 */
void retro_modex_vram_copy(uint16_t dest_offset, uint16_t src_offset,
                            uint16_t count);

/* Copy a strided rectangle within Mode X VRAM using Write Mode 1. */
void retro_modex_vram_copy_rect(uint16_t dest_offset,
                                uint16_t src_offset,
                                uint16_t width_bytes,
                                uint16_t height_rows,
                                uint16_t dest_stride,
                                uint16_t src_stride);

/* Copy the visible pixels of a panned source into a zero-pan rectangle. */
void retro_modex_vram_copy_rect_unpanned(uint16_t dest_offset,
                                         uint16_t src_offset,
                                         uint16_t width_bytes,
                                         uint16_t height_rows,
                                         uint16_t dest_stride,
                                         uint16_t src_stride,
                                         uint8_t pel_pan);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_MODEX_H */
