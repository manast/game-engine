/*
 * Mode X Frame Management Subsystem
 * 
 * Coordinates the timing-critical operations during VBLANK:
 * - Scroll register updates
 * - Sprite background save/restore
 * - Sprite rendering
 * - Tile streaming
 * 
 * The frame manager ensures operations happen in the correct order
 * to avoid visual artifacts (tearing, flicker).
 * 
 * Usage:
 *   retro_modex_frame_init(&frame, &scroll_state);
 *   
 *   while (running) {
 *       // Game logic - update positions, handle input
 *       update_game();
 *       
 *       // Submit sprites for this frame
 *       retro_modex_frame_add_sprite(&frame, sprite_id, x, y);
 *       
 *       // Execute frame (handles all timing-critical operations)
 *       retro_modex_frame_execute(&frame);
 *   }
 */
#ifndef RETRO_MODEX_FRAME_H
#define RETRO_MODEX_FRAME_H

#include <stdint.h>
#include "retro/modex_scroll.h"
#include "retro/modex_blit.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * CONSTANTS
 * ============================================================================ */

#define MODEX_MAX_SPRITES       64      /* Max sprites per frame */
#define MODEX_MAX_SPRITE_DEFS   128     /* Max sprite definitions in cache */

/* ============================================================================
 * SPRITE STRUCTURES
 * ============================================================================ */

/**
 * Sprite definition (cached in VRAM).
 */
typedef struct {
    uint16_t cache_offset;      /* VRAM offset of sprite data */
    uint8_t width;              /* Width in pixels (multiple of 4) */
    uint8_t height;             /* Height in pixels */
    uint8_t flags;              /* MODEX_SPRITE_* flags */
    uint8_t reserved;
} retro_modex_sprite_def_t;

/**
 * Sprite instance for current frame.
 */
typedef struct {
    int16_t x;                  /* Screen X position */
    int16_t y;                  /* Screen Y position */
    uint16_t sprite_id;         /* Index into sprite definitions */
    uint8_t flags;              /* Per-instance flags (flip, etc.) */
    uint8_t reserved;
} retro_modex_sprite_instance_t;

/**
 * Sprite background save slot.
 */
typedef struct {
    uint16_t screen_offset;     /* Where on screen the sprite was drawn */
    uint16_t scratch_offset;    /* Where in scratch VRAM the background is saved */
    uint8_t width;              /* Width in bytes */
    uint8_t height;             /* Height in pixels */
    uint8_t active;             /* 1 if this slot has saved data */
    uint8_t reserved;
} retro_modex_bg_slot_t;

/* Sprite flags */
#define MODEX_SPRITE_MASKED     0x01    /* Use transparency (color 0) */
#define MODEX_SPRITE_FLIP_H     0x02    /* Horizontal flip */
#define MODEX_SPRITE_FLIP_V     0x04    /* Vertical flip */

/* ============================================================================
 * FRAME STATE
 * ============================================================================ */

/**
 * Frame manager state.
 * 
 * Holds all state needed to coordinate a single frame's rendering.
 */
typedef struct {
    /* Scroll subsystem */
    retro_modex_scroll_state_t *scroll;
    
    /* Sprite definitions (uploaded to VRAM cache) */
    retro_modex_sprite_def_t sprite_defs[MODEX_MAX_SPRITE_DEFS];
    uint16_t sprite_def_count;
    
    /* Sprites for current frame (sorted by Y before rendering) */
    retro_modex_sprite_instance_t sprites[MODEX_MAX_SPRITES];
    uint16_t sprite_count;
    
    /* Background save slots (for sprite restore) */
    retro_modex_bg_slot_t bg_slots[MODEX_MAX_SPRITES];
    uint16_t bg_slot_count;
    
    /* VRAM layout */
    uint16_t sprite_cache_base;     /* Where sprite data is cached */
    uint16_t sprite_cache_size;     /* Available cache size */
    uint16_t sprite_cache_used;     /* Currently used */
    uint16_t scratch_base;          /* Where backgrounds are saved */
    uint16_t scratch_size;          /* Available scratch size */
    
    /* Frame timing stats (optional) */
    uint16_t last_vblank_ticks;     /* Ticks spent in VBLANK operations */
    uint16_t last_stream_ticks;     /* Ticks spent streaming tiles */
} retro_modex_frame_state_t;

/* ============================================================================
 * INITIALIZATION
 * ============================================================================ */

/**
 * Initialize frame manager.
 * 
 * @param frame     Frame state to initialize
 * @param scroll    Initialized scroll subsystem (or NULL if no scrolling)
 * @return          0 on success
 */
int retro_modex_frame_init(retro_modex_frame_state_t *frame,
                           retro_modex_scroll_state_t *scroll);

/**
 * Shutdown frame manager.
 */
void retro_modex_frame_shutdown(retro_modex_frame_state_t *frame);

/* ============================================================================
 * SPRITE MANAGEMENT
 * ============================================================================ */

/**
 * Register a sprite definition (upload to VRAM cache).
 * 
 * @param frame         Frame state
 * @param width         Sprite width (must be multiple of 4)
 * @param height        Sprite height
 * @param pixel_data    Linear pixel data (width × height bytes)
 * @param flags         MODEX_SPRITE_* flags
 * @return              Sprite ID (or -1 on error)
 */
int16_t retro_modex_frame_register_sprite(
    retro_modex_frame_state_t *frame,
    uint8_t width,
    uint8_t height,
    const uint8_t __far *pixel_data,
    uint8_t flags
);

/**
 * Add sprite to current frame's render list.
 * 
 * Call this during game logic phase, before retro_modex_frame_execute().
 * Sprites are automatically sorted by Y coordinate before rendering.
 * 
 * @param frame         Frame state
 * @param sprite_id     Sprite definition ID
 * @param x             Screen X position
 * @param y             Screen Y position
 * @param flags         Per-instance flags (flip, etc.)
 */
void retro_modex_frame_add_sprite(
    retro_modex_frame_state_t *frame,
    uint16_t sprite_id,
    int16_t x,
    int16_t y,
    uint8_t flags
);

/**
 * Clear sprite list for next frame.
 * 
 * Called automatically by retro_modex_frame_execute(), but can be
 * called manually if needed.
 */
void retro_modex_frame_clear_sprites(retro_modex_frame_state_t *frame);

/* ============================================================================
 * FRAME EXECUTION
 * ============================================================================ */

/**
 * Execute frame rendering.
 * 
 * This is the main entry point called once per frame after game logic.
 * It performs all timing-critical operations in the correct order:
 * 
 * 1. Wait for VBLANK
 * 2. Apply scroll registers
 * 3. Restore previous frame's sprite backgrounds
 * 4. Save new sprite backgrounds
 * 5. Draw sprites (sorted by Y)
 * 6. Stream tiles (if scroll position changed)
 * 7. Clear sprite list for next frame
 * 
 * @param frame     Frame state
 */
void retro_modex_frame_execute(retro_modex_frame_state_t *frame);

/**
 * Execute frame with custom hooks.
 * 
 * Like retro_modex_frame_execute(), but calls user functions at key points.
 * Useful for custom effects or debugging.
 * 
 * @param frame             Frame state
 * @param pre_vblank        Called just before waiting for VBLANK (or NULL)
 * @param during_vblank     Called during VBLANK after sprites drawn (or NULL)
 * @param post_vblank       Called after tile streaming complete (or NULL)
 */
void retro_modex_frame_execute_ex(
    retro_modex_frame_state_t *frame,
    void (*pre_vblank)(void *ctx),
    void (*during_vblank)(void *ctx),
    void (*post_vblank)(void *ctx),
    void *ctx
);

/* ============================================================================
 * SCROLL INTEGRATION
 * ============================================================================ */

/**
 * Set scroll position for next frame.
 * 
 * Convenience wrapper that calls retro_modex_scroll_set() if scroll
 * subsystem is attached.
 * 
 * @param frame     Frame state
 * @param x         World X coordinate
 * @param y         World Y coordinate
 */
void retro_modex_frame_set_scroll(retro_modex_frame_state_t *frame,
                                   int16_t x, int16_t y);

/**
 * Convert world coordinates to screen coordinates.
 * 
 * @param frame     Frame state
 * @param world_x   World X
 * @param world_y   World Y
 * @param screen_x  Output screen X
 * @param screen_y  Output screen Y
 */
void retro_modex_frame_world_to_screen(
    const retro_modex_frame_state_t *frame,
    int16_t world_x, int16_t world_y,
    int16_t *screen_x, int16_t *screen_y
);

/* ============================================================================
 * UTILITY
 * ============================================================================ */

/**
 * Get frame timing statistics.
 * 
 * @param frame             Frame state
 * @param vblank_ticks      Output: ticks in VBLANK operations (or NULL)
 * @param stream_ticks      Output: ticks in tile streaming (or NULL)
 */
void retro_modex_frame_get_stats(const retro_modex_frame_state_t *frame,
                                  uint16_t *vblank_ticks,
                                  uint16_t *stream_ticks);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_MODEX_FRAME_H */
