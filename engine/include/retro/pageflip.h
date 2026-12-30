/*
 * Page-Flip Rendering System for Mode X
 * 
 * Dual-page architecture for tear-free scrolling games.
 * 
 * ============================================================================
 * OVERVIEW
 * ============================================================================
 *
 * Uses two separate pages in VRAM that alternate each frame:
 * - While one page is displayed, the other is being rendered
 * - Flip happens during vsync for tear-free presentation
 * - Each page has its own sprite state tracking for proper restore
 *
 * VRAM Layout (256-byte stride):
 *   Per scanline: [Page A: 0-87] [Page B: 88-175] [Cache: 176-255]
 *   Each page = 88 bytes = 352 pixels = 22 tiles (20 visible + 2 slack)
 *
 * ============================================================================
 * SPRITE STATE TRACKING
 * ============================================================================
 *
 * Each sprite has per-page state that tracks:
 * - vram_addr: Where sprite was drawn on this page
 * - scratch_addr: VRAM scratch buffer for background save
 * - bg_saved: Whether background needs restore on next visit
 *
 * When returning to a page (2 frames later), the old background is
 * restored before drawing new content.
 *
 * ============================================================================
 * USAGE PATTERN
 * ============================================================================
 *
 *   retro_pageflip_t pf;
 *   retro_pageflip_init(&pf, 256, 256);  // stride=256, rows=256
 *   
 *   // Allocate per-sprite scratch
 *   uint16_t player_scratch[2];
 *   player_scratch[0] = retro_vram_cache_alloc(&cache, 4, 16);
 *   player_scratch[1] = retro_vram_cache_alloc(&cache, 4, 16);
 *   
 *   while (running) {
 *       int page = retro_pageflip_get_draw_page(&pf);
 *       
 *       // Stream tiles (if scroll changed)
 *       // Restore old sprites (reverse order)
 *       // Save new backgrounds
 *       // Draw sprites
 *       
 *       retro_pageflip_flip(&pf, scroll_x, scroll_y);
 *   }
 */

#ifndef RETRO_PAGEFLIP_H
#define RETRO_PAGEFLIP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * PAGE FLIP CONFIGURATION
 *============================================================================*/

/* Default page layout for stride-256 mode */
#define PAGEFLIP_PAGE_A_COL     0       /* Page A starts at column 0 */
#define PAGEFLIP_PAGE_B_COL     88      /* Page B starts at column 88 */
#define PAGEFLIP_PAGE_WIDTH     88      /* 352 pixels = 88 bytes = 22 tiles */
#define PAGEFLIP_CACHE_START    176     /* Cache starts after visible pages */

#define RETRO_PAGEFLIP_VERTICAL_STRIDE       256
#define RETRO_PAGEFLIP_VERTICAL_BUFFER_ROWS  256
#define RETRO_PAGEFLIP_MODEX_PIXELS_PER_BYTE 4
#define RETRO_PAGEFLIP_PAGE_COUNT            2

/*============================================================================
 * VERTICAL ROOM LAYOUT PLANNING
 *============================================================================*/

typedef enum {
    RETRO_PAGEFLIP_LAYOUT_OK = 0,
    RETRO_PAGEFLIP_LAYOUT_INVALID_ARGUMENT,
    RETRO_PAGEFLIP_LAYOUT_ROOM_TOO_WIDE,
    RETRO_PAGEFLIP_LAYOUT_ASSET_TOO_WIDE,
    RETRO_PAGEFLIP_LAYOUT_OUT_OF_VRAM
} retro_pageflip_layout_error_t;

/*
 * Inputs for a stride-256, 256-row, dual-page vertical room.
 *
 * Tile graphics occupy one interleaved rectangle. Each logical scratch slot
 * is allocated once per page, so scratch_slots is multiplied by two.
 */
typedef struct {
    uint16_t room_width_pixels;
    uint16_t viewport_width_pixels;
    uint16_t hud_width_pixels;
    uint16_t hud_height_rows;
    uint16_t tile_count;
    uint16_t scratch_slots;
    uint8_t tile_width_bytes;
    uint8_t tile_height_rows;
    uint8_t scratch_width_bytes;
    uint8_t scratch_height_rows;
} retro_pageflip_vertical_room_config_t;

typedef struct {
    uint16_t page_col[RETRO_PAGEFLIP_PAGE_COUNT];
    uint16_t page_width;
    uint16_t cache_columns;
    uint16_t cache_start_row;
    uint16_t cache_end_row;
    uint16_t max_room_width_pixels;
    uint32_t cache_bytes;
    uint32_t hud_hidden_bytes;
    uint32_t total_cache_bytes;
    uint32_t tile_bytes;
    uint32_t scratch_bytes;
    uint32_t required_bytes;
    uint32_t free_bytes;
} retro_pageflip_vertical_room_layout_t;

/*
 * Calculate page geometry and validate the declared tile/scratch rectangles.
 * cache_bytes is the row-bounded region managed by retro_vram_cache_t.
 * hud_hidden_bytes reports additional physically free columns beside the HUD;
 * those bytes are not included in free_bytes unless separately allocated.
 */
retro_pageflip_layout_error_t retro_pageflip_plan_vertical_room(
    const retro_pageflip_vertical_room_config_t *config,
    retro_pageflip_vertical_room_layout_t *layout);

/*============================================================================
 * SPRITE STATE (per-page tracking)
 *============================================================================*/

/**
 * Per-page sprite state for background save/restore.
 * 
 * Each sprite needs one of these for each page (typically 2 pages).
 * The system tracks where the sprite was drawn so it can restore
 * the background correctly when we return to this page.
 */
typedef struct {
    uint16_t vram_addr;     /* VRAM address where sprite was drawn */
    uint16_t scratch_addr;  /* Scratch buffer for background save */
    uint8_t  bg_saved;      /* Was background saved on this page? */
    uint8_t  x_offset;      /* Sub-pixel X offset (0-3) for auto-dispatch */
} retro_sprite_page_state_t;

/*============================================================================
 * PAGE FLIP CONTEXT
 *============================================================================*/

/**
 * Page-flip rendering context.
 * 
 * Manages dual-page rendering with automatic page swapping.
 */
typedef struct retro_pageflip_s {
    /* Page layout */
    uint16_t page_col[2];       /* Additive address offset; column or linear page base */
    uint16_t page_width;        /* Width of each page in bytes */
    uint16_t screen_stride;     /* VRAM stride (bytes per scanline) */
    uint16_t buffer_rows;       /* Number of rows in circular buffer */
    uint16_t vram_row_offset;   /* First VRAM row of scroll buffer (for split screen HUD) */
    
    /* Current state */
    uint8_t  draw_page;         /* Page currently being rendered (0 or 1) */
    uint8_t  show_page;         /* Page currently displayed (0 or 1) */
    
    /* Scroll tracking per page */
    int16_t  last_scroll_x[2];  /* Last scroll_x when page was drawn */
    int16_t  last_scroll_y[2];  /* Last scroll_y when page was drawn */
} retro_pageflip_t;

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/**
 * Initialize page-flip context with default dual-page layout.
 * 
 * Uses standard layout:
 * - Page A: columns 0-87
 * - Page B: columns 88-175
 * - Cache: columns 176-255
 * 
 * @param pf            Page-flip context to initialize
 * @param screen_stride VRAM stride (typically 256)
 * @param buffer_rows   Number of rows in circular buffer (typically 256)
 */
void retro_pageflip_init(retro_pageflip_t *pf, 
                          uint16_t screen_stride, 
                          uint16_t buffer_rows);

/**
 * Initialize page-flip context with custom page layout.
 * 
 * @param pf            Page-flip context to initialize
 * @param page_a_col    Additive address offset for page A
 * @param page_b_col    Additive address offset for page B
 * @param page_width    Width of each page in bytes
 * @param screen_stride VRAM stride
 * @param buffer_rows   Number of rows in circular buffer
 */
void retro_pageflip_init_custom(retro_pageflip_t *pf,
                                 uint16_t page_a_col,
                                 uint16_t page_b_col,
                                 uint16_t page_width,
                                 uint16_t screen_stride,
                                 uint16_t buffer_rows);

/*============================================================================
 * PAGE MANAGEMENT
 *============================================================================*/

/**
 * Get the page currently being rendered to.
 * 
 * @param pf    Page-flip context
 * @return      0 for page A, 1 for page B
 */
static inline int retro_pageflip_get_draw_page(const retro_pageflip_t *pf) {
    return pf->draw_page;
}

/**
 * Get the page currently being displayed.
 * 
 * @param pf    Page-flip context
 * @return      0 for page A, 1 for page B
 */
static inline int retro_pageflip_get_show_page(const retro_pageflip_t *pf) {
    return pf->show_page;
}

/**
 * Get the additive address offset for a page.
 *
 * The legacy name is retained for API compatibility. Side-by-side layouts use
 * a column offset; stacked layouts use a complete linear page base.
 * 
 * @param pf    Page-flip context
 * @param page  Page index (0 or 1)
 * @return      Additive page offset in bytes
 */
static inline uint16_t retro_pageflip_get_page_col(const retro_pageflip_t *pf, int page) {
    return pf->page_col[page & 1];
}

/*============================================================================
 * VRAM ADDRESS CALCULATION
 *============================================================================*/

/**
 * Calculate VRAM start address for a page at given scroll position.
 * 
 * Used to set CRTC start address for page flip.
 * 
 * @param pf        Page-flip context
 * @param page      Page index (0 or 1)
 * @param scroll_x  Horizontal scroll position (pixels)
 * @param scroll_y  Vertical scroll position (pixels)
 * @return          VRAM address for CRTC start
 */
uint16_t retro_pageflip_calc_start_addr(const retro_pageflip_t *pf,
                                         int page,
                                         int16_t scroll_x,
                                         int16_t scroll_y);

/**
 * Calculate VRAM address for a sprite on a page.
 * 
 * Accounts for page offset, scroll position, and circular buffer wrap.
 * 
 * @param pf        Page-flip context
 * @param page      Page index (0 or 1)
 * @param screen_x  Sprite X position on screen (pixels)
 * @param screen_y  Sprite Y position on screen (pixels)
 * @param scroll_x  Horizontal scroll position (pixels)
 * @param scroll_y  Vertical scroll position (pixels)
 * @return          VRAM address where sprite should be drawn
 */
uint16_t retro_pageflip_calc_sprite_vram(const retro_pageflip_t *pf,
                                          int page,
                                          int16_t screen_x,
                                          int16_t screen_y,
                                          int16_t scroll_x,
                                          int16_t scroll_y);

/**
 * Calculate VRAM address and x_offset for a sprite (for auto-dispatch).
 * 
 * Same as retro_pageflip_calc_sprite_vram but also returns the sub-pixel
 * x_offset. Use this when you want automatic dispatch between fast aligned
 * blitters (x_offset == 0) and slower precise blitters (x_offset != 0).
 * 
 * @param pf         Page-flip context
 * @param page       Page index (0 or 1)
 * @param screen_x   Sprite X position on screen (pixels)
 * @param screen_y   Sprite Y position on screen (pixels)
 * @param scroll_x   Horizontal scroll position (pixels)
 * @param scroll_y   Vertical scroll position (pixels)
 * @param x_offset   Output: sub-pixel X offset (0-3), 0 = aligned (fast path)
 * @return           VRAM address where sprite should be drawn
 */
uint16_t retro_pageflip_calc_sprite_vram_ex(const retro_pageflip_t *pf,
                                             int page,
                                             int16_t screen_x,
                                             int16_t screen_y,
                                             int16_t scroll_x,
                                             int16_t scroll_y,
                                             uint8_t *x_offset);

/*============================================================================
 * PAGE FLIPPING
 *============================================================================*/

/**
 * Flip to show the draw page with given scroll position.
 * 
 * Handles vsync synchronization and CRTC register updates.
 * After this call, draw_page becomes show_page.
 * 
 * @param pf        Page-flip context
 * @param scroll_x  Horizontal scroll position (pixels)
 * @param scroll_y  Vertical scroll position (pixels)
 */
void retro_pageflip_flip(retro_pageflip_t *pf,
                          int16_t scroll_x,
                          int16_t scroll_y);

/**
 * Update scroll tracking for a page.
 * 
 * Call this after streaming tiles to record the scroll position
 * used for tile rendering on this page.
 * 
 * @param pf        Page-flip context
 * @param page      Page index (0 or 1)
 * @param scroll_x  Horizontal scroll position after streaming
 * @param scroll_y  Vertical scroll position after streaming
 */
void retro_pageflip_set_page_scroll(retro_pageflip_t *pf,
                                     int page,
                                     int16_t scroll_x,
                                     int16_t scroll_y);

/**
 * Get the last scroll position used when rendering a page.
 * 
 * Used to detect scroll changes and trigger tile streaming.
 * 
 * @param pf        Page-flip context
 * @param page      Page index (0 or 1)
 * @param scroll_x  Output: last horizontal scroll position
 * @param scroll_y  Output: last vertical scroll position
 */
void retro_pageflip_get_page_scroll(const retro_pageflip_t *pf,
                                     int page,
                                     int16_t *scroll_x,
                                     int16_t *scroll_y);

/*============================================================================
 * SPRITE STATE HELPERS
 *============================================================================*/

/**
 * Initialize sprite page state for a new sprite.
 * 
 * @param state         Array of 2 page states (one per page)
 * @param scratch_page0 Scratch VRAM address for page 0
 * @param scratch_page1 Scratch VRAM address for page 1
 */
void retro_sprite_page_state_init(retro_sprite_page_state_t state[2],
                                   uint16_t scratch_page0,
                                   uint16_t scratch_page1);

/**
 * Save sprite background using Write Mode 1 (fast latch copy).
 * 
 * @param state     Sprite state for current page
 * @param vram_addr New VRAM address where sprite will be drawn
 * @param stride    Screen stride for strided copy
 */
void retro_sprite_save_bg(retro_sprite_page_state_t *state,
                           uint16_t vram_addr,
                           uint16_t stride);

/**
 * Restore sprite background using Write Mode 1 (fast latch copy).
 * 
 * Only restores if background was previously saved.
 * 
 * @param state     Sprite state for current page
 * @param stride    Screen stride for strided copy
 */
void retro_sprite_restore_bg(retro_sprite_page_state_t *state,
                              uint16_t stride);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_PAGEFLIP_H */
