/*
 * Retro Game Engine - High-Level Initialization API
 * 
 * This module provides a unified entry point for game initialization,
 * abstracting the VGA setup, scroll mode configuration, and subsystem init.
 * 
 * This wrapper configures common single-page static, horizontal, and vertical
 * layouts. Full page-flipped and hybrid split-screen games initialize their
 * owning Mode X, page, tilemap, split, and cache APIs explicitly.
 * 
 * Usage:
 *   retro_game_config_t config = {
 *       .scroll_mode = RETRO_GAME_SCROLL_VERTICAL,
 *       .screen_width = 320,
 *       .screen_height = 200
 *   };
 *   retro_game_state_t state;
 *   retro_game_init(&config, &state);
 *   
 *   // Use state.stride, state.cache_base, etc. for asset loading
 *   
 *   // Game loop...
 *   
 *   retro_game_shutdown();
 */
#ifndef RETRO_GAME_H
#define RETRO_GAME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * ERROR CODES
 *============================================================================*/
typedef enum {
    RETRO_GAME_OK = 0,
    RETRO_GAME_ERROR_INVALID_CONFIG,
    RETRO_GAME_ERROR_VGA_INIT_FAILED,
    RETRO_GAME_ERROR_INVALID_MODE
} retro_game_error_t;

/*============================================================================
 * SCROLL MODE SELECTION
 * 
 * The scroll mode determines the VRAM layout, stride, and cache organization.
 *============================================================================*/
typedef enum {
    /*
     * HORIZONTAL scroll mode (platformers, metroidvania)
     * - Stride 168 bytes (84 primary + 84 mirror)
     * - Unlimited horizontal scrolling
     * - Limited vertical height (22-47 tile rows based on cache)
     * - Tile cache at top of VRAM
     */
    RETRO_GAME_SCROLL_HORIZONTAL,
    
    /*
     * VERTICAL scroll mode (shmups, vertical shooters)
     * - Stride 256 bytes (wide stride for interleaved cache)
     * - Unlimited vertical scrolling (64KB wrap)
     * - Limited horizontal scrolling (±32 pixels)
     * - Cache interleaved in right side of each scanline
     */
    RETRO_GAME_SCROLL_VERTICAL,
    
    /*
     * STATIC mode (single-screen games, no scrolling)
     * - Stride 80 bytes (standard Mode X)
     * - No scrolling, single visible page
     * - Maximum cache space available
    * - Rendering order is owned by the game
     */
    RETRO_GAME_SCROLL_STATIC
} retro_game_scroll_mode_t;

/*============================================================================
 * CONFIGURATION STRUCTURE
 *============================================================================*/
typedef struct {
    /* Required: Scroll mode selection */
    retro_game_scroll_mode_t scroll_mode;
    
    /* Screen dimensions (typically 320x200) */
    uint16_t screen_width;
    uint16_t screen_height;
    
    /* Map dimensions in tiles (for scroll modes) */
    uint16_t map_width;
    uint16_t map_height;
    
    /* Tile size in pixels (typically 16) */
    uint8_t tile_size;
    
    /* Horizontal mode options */
    struct {
        /*
         * Cache size selection (affects vertical capacity)
         * Larger cache = fewer vertical tile rows
         * Default: 4KB (32 tiles, 44 tile rows max)
         */
        uint16_t cache_kb;  /* 1, 2, 4, 8, 16, or 32 */
    } horizontal;
    
    /* Vertical mode options */
    struct {
        /*
         * Horizontal slack in tiles (affects dodge room)
         * More slack = wider scroll area but less cache
         * Default: 2 tiles (±32 pixels)
         */
        uint8_t h_slack_tiles;  /* 2, 3, 4, 5, 6, or 10 */
    } vertical;
    
} retro_game_config_t;

/*============================================================================
 * COMPUTED LAYOUT STATE (returned by init)
 *============================================================================*/
typedef struct {
    /* Screen parameters */
    uint16_t screen_width;
    uint16_t screen_height;
    uint16_t stride;            /* Bytes per scanline */
    
    /* Buffer geometry */
    uint16_t buffer_pixel_rows; /* Pixel rows in scroll buffer */
    uint8_t buffer_tiles_x;     /* Tile columns in buffer */
    uint16_t visible_bytes;     /* Bytes of visible area per row */
    uint16_t primary_bytes;     /* Bytes in primary region (for mirroring) */
    
    /* Cache locations */
    uint16_t tile_cache;        /* VRAM address for tile cache */
    uint16_t sprite_cache;      /* VRAM address for sprite cache */
    uint16_t scratch_base;      /* VRAM address for background saves */
    
    /* Cache capacities */
    uint16_t tile_cache_cols;   /* Columns available for tiles */
    uint16_t sprite_cache_cols; /* Columns available for sprites */
    uint16_t scratch_cols;      /* Columns available for scratch */
    
    /* Scroll limits */
    int16_t max_scroll_x;
    int16_t max_scroll_y;
    
    /* Mode flags */
    uint8_t is_interleaved;     /* 1 if cache is interleaved (vertical mode) */
    uint8_t uses_mirroring;     /* 1 if using horizontal mirroring */
    
} retro_game_state_t;

/*============================================================================
 * INITIALIZATION FUNCTIONS
 *============================================================================*/

/**
 * Initialize the game engine with the specified configuration.
 * 
 * This function:
 * 1. Sets up Mode X VGA with appropriate parameters
 * 2. Configures CRTC stride based on scroll mode
 * 3. Clears VRAM
 * 4. Calculates VRAM layout (cache regions, scratch areas)
 * 5. Initializes keyboard handler
 * 
 * @param config    Game configuration
 * @param state     Output: computed layout information
 * @return          Error code
 */
retro_game_error_t retro_game_init(const retro_game_config_t *config,
                                    retro_game_state_t *state);

/**
 * Initialize with default configuration for a scroll mode.
 * 
 * Shorthand for common setups:
 * - VERTICAL: 320x200, stride 256, 22-tile wide map
 * - HORIZONTAL: 320x200, stride 168, 4KB cache
 * - STATIC: 320x200, stride 80, single visible page
 * 
 * @param mode      Scroll mode
 * @param state     Output: computed layout information
 * @return          Error code
 */
retro_game_error_t retro_game_init_default(retro_game_scroll_mode_t mode,
                                            retro_game_state_t *state);

/**
 * Shutdown the game engine.
 * 
 * Restores text mode and cleans up keyboard handler.
 */
void retro_game_shutdown(void);

/**
 * Get the current game state.
 * 
 * @return  Pointer to current state (valid after init)
 */
const retro_game_state_t *retro_game_get_state(void);

/*============================================================================
 * UTILITY FUNCTIONS
 *============================================================================*/

/**
 * Wait for vertical blanking period.
 * 
 * Call this before applying hardware scroll to prevent tearing.
 */
void retro_game_wait_vblank(void);

/**
 * Load a palette from file.
 * 
 * @param filename  Path to .PAL file (768 bytes, RGB triplets)
 * @return          Error code (0 = success)
 */
retro_game_error_t retro_game_load_palette(const char *filename);

/**
 * Set palette from memory buffer.
 * 
 * @param palette   768-byte array of RGB values (0-63 each)
 */
void retro_game_set_palette(const uint8_t *palette);

/*============================================================================
 * STRIDE CONSTANTS FOR MANUAL CONFIGURATION
 *============================================================================*/

/* Horizontal mode strides (with mirroring) */
#define RETRO_GAME_STRIDE_H_MIRROR  168   /* 84 primary + 84 mirror */

/* Vertical mode strides (wide stride, interleaved cache) */
#define RETRO_GAME_STRIDE_V_256     256   /* Standard vertical mode */

/* Static mode stride */
#define RETRO_GAME_STRIDE_STATIC    80    /* Standard Mode X */

/*============================================================================
 * VRAM LAYOUT CONSTANTS
 *============================================================================*/

/* Vertical mode (stride 256) */
#define RETRO_VRAM_V_VISIBLE_COLS   96    /* 384 pixels / 4 planes */
#define RETRO_VRAM_V_TILE_COL       96    /* Tile cache starts here (= VRAM offset) */
#define RETRO_VRAM_V_SPRITE_COL     136   /* Sprite cache starts here */
#define RETRO_VRAM_V_SCRATCH_COL    200   /* Scratch starts here */
#define RETRO_VRAM_V_BUFFER_ROWS    256   /* 16 tile rows = 64KB wrap */

/* Horizontal mode (stride 168) */
#define RETRO_VRAM_H_PRIMARY_COLS   84    /* Primary region */
#define RETRO_VRAM_H_MIRROR_COLS    84    /* Mirror region */
#define RETRO_VRAM_H_BUFFER_TILES   21    /* 336 pixels */

#ifdef __cplusplus
}
#endif

#endif /* RETRO_GAME_H */
