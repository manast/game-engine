/*
 * Mode X Hardware Scrolling Implementation
 * 
 * Provides multidirectional tile-based scrolling with:
 * - Circular horizontal buffer with mirroring (for seamless wrap)
 * - On-demand tile streaming (only renders when crossing tile boundaries)
 * - VRAM tile cache with upload support
 * - VGA CRTC scroll register management
 * 
 * Based on working implementation from ruff_scroll demo.
 */
#include <dos.h>
#include <conio.h>
#include <string.h>
#include "retro/modex_scroll.h"
#include "retro/modex_blit.h"

/* ============================================================================
 * VGA REGISTER CONSTANTS
 * ============================================================================ */

#define VGA_SEQ_INDEX       0x3C4
#define VGA_SEQ_DATA        0x3C5
#define VGA_GC_INDEX        0x3CE
#define VGA_GC_DATA         0x3CF
#define VGA_CRTC_INDEX      0x3D4
#define VGA_CRTC_DATA       0x3D5
#define VGA_INPUT_STATUS    0x3DA
#define VGA_AC_INDEX        0x3C0

/* ============================================================================
 * CONSTANTS
 * ============================================================================ */

#define SCREEN_WIDTH        320
#define SCREEN_HEIGHT       200
#define TILE_SIZE           16
#define TILE_BYTES_MODE_X   4       /* 16 pixels / 4 planes */
#define TILE_VRAM_SIZE      64      /* 4 bytes × 16 rows */

/* Horizontal scroller geometry (mirrored buffer) */
#define HORIZ_STRIDE        168     /* 84 primary + 84 mirror */
#define HORIZ_TILES_X       21      /* 20 visible + 1 slack */
#define HORIZ_PRIMARY_BYTES 84      /* 21 tiles × 4 bytes */

#define VISIBLE_TILES_X     20      /* 320 / 16 */
#define VISIBLE_TILES_Y     13      /* ceil(200 / 16) */

/* ============================================================================
 * GLOBAL STATE
 * ============================================================================ */

static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/* ============================================================================
 * INTERNAL HELPERS
 * ============================================================================ */

/*
 * Upload a 16×16 tile to VRAM cache (Mode X planar format).
 * Converts from linear 256-color format to planar.
 */
static void upload_tile_to_vram(uint16_t cache_offset,
                                 const uint8_t tile[16][16])
{
    uint16_t row, col;
    
    for (row = 0; row < 16; row++) {
        for (col = 0; col < 16; col++) {
            uint8_t plane = col & 3;
            uint16_t byte_x = col >> 2;
            uint16_t addr = cache_offset + row * 4 + byte_x;
            
            outp(VGA_SEQ_INDEX, 0x02);
            outp(VGA_SEQ_DATA, 1 << plane);
            
            g_vram[addr] = tile[row][col];
        }
    }
    
    /* Re-enable all planes */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

/*
 * Get tile from map data (inline for speed).
 */
static uint8_t get_map_tile(const retro_modex_scroll_state_t *state,
                            int16_t col, int16_t row)
{
    if (col < 0 || col >= state->map_width ||
        row < 0 || row >= state->map_height) {
        return 0;  /* Out of bounds = tile 0 */
    }
    return state->map_data[(uint32_t)row * state->map_width + col];
}

/* ============================================================================
 * MODE X VGA SETUP
 * ============================================================================ */

static void modex_init_vga(uint16_t stride)
{
    union REGS regs;
    uint16_t i;
    
    /* Start with Mode 13h */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Convert to Mode X (unchained) */
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_DATA, 0x06);
    
    /* Set GC mode for 256-color */
    outp(VGA_GC_INDEX, 0x05);
    outp(VGA_GC_DATA, 0x40);
    
    outp(VGA_GC_INDEX, 0x06);
    outp(VGA_GC_DATA, 0x05);
    
    /* Disable doubleword mode and enable byte mode */
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Set logical width (stride / 2) */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, stride / 2);
    
    /* Clear VRAM */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
    for (i = 0; i < 0x8000; i++) {
        g_vram[i] = 0;
    }
}

/* ============================================================================
 * VSYNC
 * ============================================================================ */

void retro_modex_wait_vblank(void)
{
    /* Wait for end of retrace */
    while (inp(VGA_INPUT_STATUS) & 0x08);
    /* Wait for start of retrace */
    while (!(inp(VGA_INPUT_STATUS) & 0x08));
}

void retro_modex_wait_display(void)
{
    /* Wait for start of retrace */
    while (!(inp(VGA_INPUT_STATUS) & 0x08));
    /* Wait for end of retrace (display begins) */
    while (inp(VGA_INPUT_STATUS) & 0x08);
}

/* ============================================================================
 * SCROLL HARDWARE
 * ============================================================================ */

/*
 * Apply scroll position to VGA hardware registers.
 * Must be called during VBLANK!
 */
static void set_scroll_hardware(uint16_t start_addr, uint8_t pel_pan)
{
    _disable();
    
    /* Set CRTC Start Address (high and low bytes) */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, start_addr >> 8);
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, start_addr & 0xFF);
    
    /* Reset AC flip-flop */
    inp(VGA_INPUT_STATUS);
    
    /* Set Horizontal Pel Panning (index 0x13, keep palette enabled) */
    outp(VGA_AC_INDEX, 0x13 | 0x20);
    outp(VGA_AC_INDEX, (pel_pan & 0x03) << 1);
    
    _enable();
}

/* ============================================================================
 * INITIALIZATION
 * ============================================================================ */

retro_modex_scroll_error_t retro_modex_scroll_init(
    const retro_modex_scroll_config_t *config,
    retro_modex_scroll_layout_t *layout,
    retro_modex_scroll_state_t *state)
{
    uint16_t stride;
    uint16_t cache_base;
    uint16_t buffer_rows;
    
    /* Currently only horizontal mode fully implemented */
    if (config->mode != RETRO_MODEX_SCROLL_HORIZONTAL) {
        return RETRO_MODEX_SCROLL_ERROR_INVALID_MODE;
    }
    
    /* Horizontal mode uses stride 168 (84 primary + 84 mirror) */
    stride = HORIZ_STRIDE;
    cache_base = config->horizontal.cache_size;
    
    /* Calculate buffer capacity */
    buffer_rows = cache_base / stride;
    
    /* Initialize VGA */
    modex_init_vga(stride);
    
    /* Fill in layout */
    if (layout) {
        layout->stride = stride;
        layout->buffer_rows = buffer_rows;
        layout->max_map_height = buffer_rows / TILE_SIZE;
        layout->cache_base = cache_base;
        layout->cache_size = 0x10000 - cache_base;
        layout->cache_tiles = layout->cache_size / TILE_VRAM_SIZE;
        layout->scratch_base = 0;  /* TODO: Calculate scratch area */
        layout->scratch_slots = 0;
        layout->min_scroll_x = 0;
        layout->max_scroll_x = (config->map_width - VISIBLE_TILES_X) * TILE_SIZE;
    }
    
    /* Initialize state */
    memset(state, 0, sizeof(*state));
    state->mode = config->mode;
    state->stride = stride;
    state->map_width = config->map_width;
    state->map_height = config->map_height;
    state->tile_data = config->tile_data;
    state->map_data = config->map_data;
    state->cache_base = cache_base;
    
    return RETRO_MODEX_SCROLL_OK;
}

void retro_modex_scroll_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

/* ============================================================================
 * TILE CACHE
 * ============================================================================ */

uint16_t retro_modex_scroll_cache_tile(retro_modex_scroll_state_t *state,
                                        uint16_t tile_id)
{
    /* Simple direct-mapped cache: tile_id maps directly to cache slot */
    uint16_t cache_offset = state->cache_base + tile_id * TILE_VRAM_SIZE;
    
    /* Check if tile is already loaded (bitmap tracking) */
    uint8_t byte_idx = tile_id >> 3;
    uint8_t bit_mask = 1 << (tile_id & 7);
    
    if (!(state->tile_cache_loaded[byte_idx] & bit_mask)) {
        /* Upload tile from RAM to VRAM */
        const uint8_t *tile_src = state->tile_data + (uint32_t)tile_id * 256;
        upload_tile_to_vram(cache_offset, (const uint8_t (*)[16])tile_src);
        
        /* Mark as loaded */
        state->tile_cache_loaded[byte_idx] |= bit_mask;
    }
    
    return cache_offset;
}

void retro_modex_scroll_clear_cache(retro_modex_scroll_state_t *state)
{
    memset(state->tile_cache_loaded, 0, sizeof(state->tile_cache_loaded));
}

/* ============================================================================
 * TILE DRAWING
 * ============================================================================ */

/* Temporary arrays for batch blitting */
static uint16_t g_col_tile_offsets[VISIBLE_TILES_Y + 2];
static uint16_t g_row_tile_offsets[HORIZ_TILES_X + 2];

/*
 * Draw a vertical column of tiles to the circular buffer.
 * Draws to both primary and mirror regions for seamless horizontal wrap.
 */
void retro_modex_scroll_draw_column(retro_modex_scroll_state_t *state,
                                     int16_t map_col, int16_t buf_col,
                                     int16_t scroll_y)
{
    int y;
    int16_t top_tile, bottom_tile, num_tiles;
    uint16_t dest_primary, dest_mirror;
    
    /* Calculate visible tile range */
    top_tile = scroll_y >> 4;
    bottom_tile = (scroll_y + SCREEN_HEIGHT) >> 4;
    
    /* Clamp to map bounds */
    if (bottom_tile >= state->map_height) {
        bottom_tile = state->map_height - 1;
    }
    num_tiles = bottom_tile - top_tile + 1;
    
    /* Build tile offset array */
    for (y = 0; y < num_tiles; y++) {
        uint8_t tile_idx = get_map_tile(state, map_col, top_tile + y);
        g_col_tile_offsets[y] = retro_modex_scroll_cache_tile(state, tile_idx);
    }
    
    /* Draw to primary region */
    dest_primary = buf_col * TILE_BYTES_MODE_X + 
                   (top_tile * TILE_SIZE * state->stride);
    modex_blit_column(dest_primary, g_col_tile_offsets, num_tiles, state->stride);
    
    /* Draw to mirror region (for seamless horizontal wrap) */
    dest_mirror = dest_primary + HORIZ_PRIMARY_BYTES;
    modex_blit_column(dest_mirror, g_col_tile_offsets, num_tiles, state->stride);
}

/*
 * Draw a horizontal row of tiles to the circular buffer.
 * Draws to both primary and mirror regions.
 */
void retro_modex_scroll_draw_row(retro_modex_scroll_state_t *state,
                                  int16_t map_row, int16_t scroll_x)
{
    int x;
    int16_t left_tile, right_tile, num_tiles;
    int16_t buf_col;
    uint16_t dest_primary, dest_mirror;
    
    /* Calculate visible tile range */
    left_tile = scroll_x >> 4;
    right_tile = (scroll_x + SCREEN_WIDTH) >> 4;
    
    /* Clamp to map bounds */
    if (right_tile >= state->map_width) {
        right_tile = state->map_width - 1;
    }
    num_tiles = right_tile - left_tile + 1;
    
    /* Build tile offset array */
    for (x = 0; x < num_tiles; x++) {
        uint8_t tile_idx = get_map_tile(state, left_tile + x, map_row);
        g_row_tile_offsets[x] = retro_modex_scroll_cache_tile(state, tile_idx);
    }
    
    /* Calculate buffer column (circular) */
    buf_col = left_tile % HORIZ_TILES_X;
    
    /* Draw to primary region */
    dest_primary = buf_col * TILE_BYTES_MODE_X + 
                   (map_row * TILE_SIZE * state->stride);
    modex_blit_row(dest_primary, g_row_tile_offsets, num_tiles, state->stride);
    
    /* Draw to mirror region */
    dest_mirror = dest_primary + HORIZ_PRIMARY_BYTES;
    modex_blit_row(dest_mirror, g_row_tile_offsets, num_tiles, state->stride);
}

/* ============================================================================
 * SCROLLING
 * ============================================================================ */

void retro_modex_scroll_set(retro_modex_scroll_state_t *state,
                            int16_t x, int16_t y)
{
    /* Clamp to valid range */
    int16_t max_x = (state->map_width - VISIBLE_TILES_X) * TILE_SIZE;
    int16_t max_y = (state->map_height * TILE_SIZE) - SCREEN_HEIGHT;
    
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > max_x) x = max_x;
    if (y > max_y) y = max_y;
    
    state->scroll_x = x;
    state->scroll_y = y;
}

void retro_modex_scroll_update(retro_modex_scroll_state_t *state)
{
    int16_t tile_x, tile_y;
    int16_t right_tile, bottom_tile;
    int16_t prev_tile_x, prev_right_tile;
    int16_t prev_tile_y, prev_bottom_tile;
    
    /* Current tile boundaries */
    tile_x = state->scroll_x >> 4;
    tile_y = state->scroll_y >> 4;
    right_tile = (state->scroll_x + SCREEN_WIDTH) >> 4;
    bottom_tile = (state->scroll_y + SCREEN_HEIGHT) >> 4;
    
    /* Previous tile boundaries */
    prev_tile_x = state->prev_scroll_x >> 4;
    prev_tile_y = state->prev_scroll_y >> 4;
    prev_right_tile = (state->prev_scroll_x + SCREEN_WIDTH) >> 4;
    prev_bottom_tile = (state->prev_scroll_y + SCREEN_HEIGHT) >> 4;
    
    /* Horizontal streaming - track both edges */
    /* Scrolling right - new columns appear on right */
    while (prev_right_tile < right_tile) {
        prev_right_tile++;
        if (prev_right_tile < state->map_width) {
            int16_t buf_col = prev_right_tile % HORIZ_TILES_X;
            retro_modex_scroll_draw_column(state, prev_right_tile, buf_col, 
                                            state->scroll_y);
        }
    }
    
    /* Scrolling left - new columns appear on left */
    while (prev_tile_x > tile_x) {
        prev_tile_x--;
        if (prev_tile_x >= 0) {
            int16_t buf_col = prev_tile_x % HORIZ_TILES_X;
            retro_modex_scroll_draw_column(state, prev_tile_x, buf_col,
                                            state->scroll_y);
        }
    }
    
    /* Vertical streaming - track both edges */
    /* Scrolling down - new rows appear at bottom */
    while (prev_bottom_tile < bottom_tile) {
        prev_bottom_tile++;
        if (prev_bottom_tile < state->map_height) {
            retro_modex_scroll_draw_row(state, prev_bottom_tile, state->scroll_x);
        }
    }
    
    /* Scrolling up - new rows appear at top */
    while (prev_tile_y > tile_y) {
        prev_tile_y--;
        if (prev_tile_y >= 0) {
            retro_modex_scroll_draw_row(state, prev_tile_y, state->scroll_x);
        }
    }
    
    /* Store current position as previous for next frame */
    state->prev_scroll_x = state->scroll_x;
    state->prev_scroll_y = state->scroll_y;
}

void retro_modex_scroll_apply(retro_modex_scroll_state_t *state)
{
    /* Calculate buffer position */
    int16_t buf_pixel_x = state->scroll_x % (HORIZ_TILES_X * TILE_SIZE);
    uint16_t byte_x = buf_pixel_x >> 2;
    uint8_t pel_pan = buf_pixel_x & 3;
    
    /* Vertical scroll: each pixel row = stride bytes */
    uint16_t start_addr = (state->scroll_y * state->stride) + byte_x;
    
    set_scroll_hardware(start_addr, pel_pan);
}

/* ============================================================================
 * BUFFER FILL (Initial Display)
 * ============================================================================ */

void retro_modex_scroll_fill_buffer(retro_modex_scroll_state_t *state)
{
    int16_t top_tile = state->scroll_y >> 4;
    int16_t bottom_tile = (state->scroll_y + SCREEN_HEIGHT) >> 4;
    int16_t row;
    
    if (bottom_tile >= state->map_height) {
        bottom_tile = state->map_height - 1;
    }
    
    /* Draw all visible rows */
    for (row = top_tile; row <= bottom_tile; row++) {
        retro_modex_scroll_draw_row(state, row, state->scroll_x);
    }
    
    /* Initialize previous position tracking */
    state->prev_scroll_x = state->scroll_x;
    state->prev_scroll_y = state->scroll_y;
}

/* ============================================================================
 * UTILITY
 * ============================================================================ */

void retro_modex_scroll_world_to_screen(const retro_modex_scroll_state_t *state,
                                         int16_t world_x, int16_t world_y,
                                         int16_t *screen_x, int16_t *screen_y)
{
    *screen_x = world_x - state->scroll_x;
    *screen_y = world_y - state->scroll_y;
}

void retro_modex_scroll_get_visible(const retro_modex_scroll_state_t *state,
                                     int16_t *out_col, int16_t *out_row,
                                     uint16_t *out_width, uint16_t *out_height)
{
    *out_col = state->scroll_x >> 4;
    *out_row = state->scroll_y >> 4;
    *out_width = VISIBLE_TILES_X + 1;
    *out_height = VISIBLE_TILES_Y + 1;
}

retro_modex_scroll_error_t retro_modex_scroll_query_layout(
    const retro_modex_scroll_config_t *config,
    retro_modex_scroll_layout_t *layout)
{
    uint16_t stride;
    uint16_t cache_base;
    uint16_t buffer_rows;
    
    if (config->mode != RETRO_MODEX_SCROLL_HORIZONTAL) {
        return RETRO_MODEX_SCROLL_ERROR_INVALID_MODE;
    }
    
    stride = HORIZ_STRIDE;
    cache_base = config->horizontal.cache_size;
    buffer_rows = cache_base / stride;
    
    layout->stride = stride;
    layout->buffer_rows = buffer_rows;
    layout->max_map_height = buffer_rows / TILE_SIZE;
    layout->cache_base = cache_base;
    layout->cache_size = 0x10000 - cache_base;
    layout->cache_tiles = layout->cache_size / TILE_VRAM_SIZE;
    layout->scratch_base = 0;
    layout->scratch_slots = 0;
    layout->min_scroll_x = 0;
    layout->max_scroll_x = (config->map_width - VISIBLE_TILES_X) * TILE_SIZE;
    
    return RETRO_MODEX_SCROLL_OK;
}
