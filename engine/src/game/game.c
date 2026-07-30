/*
 * Retro Game Engine - High-Level Initialization Implementation
 */

#include "retro/game.h"
#include "retro/keyboard.h"
#include "retro/file_loader.h"

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>

/*============================================================================
 * VGA REGISTER DEFINITIONS
 *============================================================================*/
#define VGA_SEQ_INDEX    0x3C4
#define VGA_SEQ_DATA     0x3C5
#define VGA_CRTC_INDEX   0x3D4
#define VGA_CRTC_DATA    0x3D5
#define VGA_GRAPH_INDEX  0x3CE
#define VGA_GRAPH_DATA   0x3CF
#define VGA_INPUT_STATUS 0x3DA

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/* Current state */
static retro_game_state_t g_state;
static uint8_t g_initialized = 0;

/*============================================================================
 * VGA INITIALIZATION - Core Mode X Setup
 *============================================================================*/
static void vga_set_modex(void)
{
    union REGS regs;
    
    /* Set Mode 13h first via BIOS */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Disable Chain-4 (enable planar mode) */
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_DATA, 0x06);
    
    /* Set 256-color shift mode in GC Mode register */
    outp(VGA_GRAPH_INDEX, 0x05);
    outp(VGA_GRAPH_DATA, 0x40);
    
    /* Disable odd/even mode in GC Misc register */
    outp(VGA_GRAPH_INDEX, 0x06);
    outp(VGA_GRAPH_DATA, 0x05);
    
    /* Clear all VRAM */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);  /* All planes */
    _fmemset(g_vram, 0, 0xFFFF);
    
    /* Disable doubleword mode */
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    
    /* Enable byte mode */
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
}

static void vga_set_stride(uint16_t stride)
{
    /* CRTC Offset register stores stride/2 */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, stride / 2);
}

static void vga_set_text_mode(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

/*============================================================================
 * LAYOUT CALCULATION
 *============================================================================*/
static void calc_vertical_layout(const retro_game_config_t *config,
                                  retro_game_state_t *state)
{
    /* Vertical mode uses stride 256 for exact 64KB wrap */
    state->stride = RETRO_GAME_STRIDE_V_256;
    state->buffer_pixel_rows = RETRO_VRAM_V_BUFFER_ROWS;
    state->visible_bytes = RETRO_VRAM_V_VISIBLE_COLS;
    state->primary_bytes = RETRO_GAME_STRIDE_V_256;  /* No mirroring */
    
    /* Calculate buffer tile columns based on visible area */
    state->buffer_tiles_x = (RETRO_VRAM_V_VISIBLE_COLS * 4) / config->tile_size;
    
    /* Cache locations (interleaved in each scanline)
     * For row 0: col 96 = VRAM offset 96
     */
    state->tile_cache = RETRO_VRAM_V_TILE_COL;
    state->sprite_cache = RETRO_VRAM_V_SPRITE_COL;
    state->scratch_base = RETRO_VRAM_V_SCRATCH_COL;
    
    /* Cache column allocation */
    state->tile_cache_cols = RETRO_VRAM_V_SPRITE_COL - RETRO_VRAM_V_TILE_COL;  /* 40 cols */
    state->sprite_cache_cols = RETRO_VRAM_V_SCRATCH_COL - RETRO_VRAM_V_SPRITE_COL;  /* 64 cols */
    state->scratch_cols = RETRO_GAME_STRIDE_V_256 - RETRO_VRAM_V_SCRATCH_COL;  /* 56 cols */
    
    /* Scroll limits */
    state->max_scroll_x = (config->horizontal.cache_kb > 2) ? 
                          (config->horizontal.cache_kb * 8) : 32;  /* ±32 default */
    state->max_scroll_y = (config->map_height * config->tile_size) - config->screen_height;
    if (state->max_scroll_y < 0) state->max_scroll_y = 0;
    
    /* Mode flags */
    state->is_interleaved = 1;
    state->uses_mirroring = 0;
}

static void calc_horizontal_layout(const retro_game_config_t *config,
                                    retro_game_state_t *state)
{
    uint16_t cache_kb = config->horizontal.cache_kb;
    uint16_t cache_base;
    
    /* Default to 4KB if not specified */
    if (cache_kb == 0) cache_kb = 4;
    
    /* Horizontal mode uses stride 168 with mirroring */
    state->stride = RETRO_GAME_STRIDE_H_MIRROR;
    state->primary_bytes = RETRO_VRAM_H_PRIMARY_COLS;
    state->visible_bytes = 40;  /* 320 pixels / 4 planes / 2 */
    state->buffer_tiles_x = RETRO_VRAM_H_BUFFER_TILES;
    
    /* Calculate cache base and buffer rows based on cache size */
    switch (cache_kb) {
        case 1:  cache_base = 0xFC00; break;
        case 2:  cache_base = 0xF800; break;
        case 4:  cache_base = 0xF000; break;
        case 8:  cache_base = 0xE000; break;
        case 16: cache_base = 0xC000; break;
        case 32: cache_base = 0x8000; break;
        default: cache_base = 0xF000; break;  /* Default 4KB */
    }
    
    /* Calculate buffer rows from available space */
    state->buffer_pixel_rows = cache_base / state->stride;
    
    /* Cache locations (at top of VRAM) */
    state->tile_cache = cache_base;
    state->sprite_cache = cache_base + (cache_kb * 512);  /* Half for tiles */
    state->scratch_base = state->sprite_cache + (cache_kb * 256);  /* Quarter for sprites */
    
    /* Approximate column allocation (not really column-based in horizontal mode) */
    state->tile_cache_cols = cache_kb * 4;  /* ~4 tiles per KB */
    state->sprite_cache_cols = cache_kb * 2;
    state->scratch_cols = cache_kb;
    
    /* Scroll limits */
    state->max_scroll_x = (config->map_width * config->tile_size) - config->screen_width;
    if (state->max_scroll_x < 0) state->max_scroll_x = 0;
    
    /* Vertical limit depends on buffer size */
    {
        uint16_t max_tile_rows = (state->buffer_pixel_rows / config->tile_size) - 
                                 (config->screen_height / config->tile_size) - 1;
        state->max_scroll_y = max_tile_rows * config->tile_size;
    }
    
    /* Mode flags */
    state->is_interleaved = 0;
    state->uses_mirroring = 1;
}

static void calc_static_layout(const retro_game_config_t *config,
                                retro_game_state_t *state)
{
    /* Static mode uses standard Mode X stride, single buffer (no page flip) */
    state->stride = RETRO_GAME_STRIDE_STATIC;
    state->buffer_pixel_rows = 200;
    state->visible_bytes = 80;
    state->primary_bytes = 80;
    state->buffer_tiles_x = 20;
    
    /* Cache starts right after visible screen (16000 bytes = 0x3E80) */
    /* No second page needed - we use raster-racing, not page flipping */
    state->tile_cache = 0x3E80;
    state->sprite_cache = 0x5000;
    state->scratch_base = 0x8000;
    
    /* Large cache available in static mode (no scroll buffer overhead) */
    state->tile_cache_cols = 80;
    state->sprite_cache_cols = 120;
    state->scratch_cols = 60;
    
    /* No scrolling in static mode */
    state->max_scroll_x = 0;
    state->max_scroll_y = 0;
    
    /* Mode flags */
    state->is_interleaved = 0;
    state->uses_mirroring = 0;
}

/*============================================================================
 * PUBLIC API
 *============================================================================*/

retro_game_error_t retro_game_init(const retro_game_config_t *config,
                                    retro_game_state_t *state)
{
    if (!config || !state) {
        return RETRO_GAME_ERROR_INVALID_CONFIG;
    }
    
    /* Validate configuration */
    if (config->screen_width == 0) {
        return RETRO_GAME_ERROR_INVALID_CONFIG;
    }
    
    /* Store common parameters */
    state->screen_width = config->screen_width ? config->screen_width : 320;
    state->screen_height = config->screen_height ? config->screen_height : 200;
    
    /* Calculate layout based on scroll mode */
    switch (config->scroll_mode) {
        case RETRO_GAME_SCROLL_VERTICAL:
            calc_vertical_layout(config, state);
            break;
            
        case RETRO_GAME_SCROLL_HORIZONTAL:
            calc_horizontal_layout(config, state);
            break;
            
        case RETRO_GAME_SCROLL_STATIC:
            calc_static_layout(config, state);
            break;
            
        default:
            return RETRO_GAME_ERROR_INVALID_MODE;
    }
    
    /* Initialize VGA Mode X */
    vga_set_modex();
    
    /* Set stride for scroll mode */
    vga_set_stride(state->stride);
    
    /* Initialize keyboard handler */
    retro_keyboard_init();
    
    /* Store state and mark as initialized */
    g_state = *state;
    g_initialized = 1;
    
    return RETRO_GAME_OK;
}

retro_game_error_t retro_game_init_default(retro_game_scroll_mode_t mode,
                                            retro_game_state_t *state)
{
    retro_game_config_t config;
    
    memset(&config, 0, sizeof(config));
    config.scroll_mode = mode;
    config.screen_width = 320;
    config.screen_height = 200;
    config.tile_size = 16;
    
    switch (mode) {
        case RETRO_GAME_SCROLL_VERTICAL:
            config.map_width = 22;
            config.map_height = 100;
            config.vertical.h_slack_tiles = 2;
            break;
            
        case RETRO_GAME_SCROLL_HORIZONTAL:
            config.map_width = 100;
            config.map_height = 32;
            config.horizontal.cache_kb = 4;
            break;
            
        case RETRO_GAME_SCROLL_STATIC:
            config.map_width = 20;
            config.map_height = 12;
            break;
            
        default:
            return RETRO_GAME_ERROR_INVALID_MODE;
    }
    
    return retro_game_init(&config, state);
}

void retro_game_shutdown(void)
{
    if (g_initialized) {
        retro_keyboard_shutdown();
        vga_set_text_mode();
        g_initialized = 0;
    }
}

const retro_game_state_t *retro_game_get_state(void)
{
    return g_initialized ? &g_state : NULL;
}

void retro_game_wait_vblank(void)
{
    /* Wait for end of current retrace */
    while (inp(VGA_INPUT_STATUS) & 0x08);
    /* Wait for start of new retrace */
    while (!(inp(VGA_INPUT_STATUS) & 0x08));
}

retro_game_error_t retro_game_load_palette(const char *filename)
{
    file_load_error_t err;
    
    err = file_load_palette(filename, 0, 256);
    if (err != FILE_LOAD_OK) {
        return RETRO_GAME_ERROR_INVALID_CONFIG;
    }
    
    return RETRO_GAME_OK;
}

void retro_game_set_palette(const uint8_t *palette)
{
    uint16_t i;
    
    outp(0x3C8, 0);  /* Start at color 0 */
    for (i = 0; i < 768; i++) {
        outp(0x3C9, palette[i]);
    }
}
