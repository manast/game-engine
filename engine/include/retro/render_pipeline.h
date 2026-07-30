/*
 * Render Pipeline - Generic page-flip sprite rendering system
 * 
 * This module provides a reusable render pipeline for page-flipped games
 * with tile streaming. It handles the critical render order:
 * 
 *   1. RESTORE backgrounds (erase sprites from 2 frames ago)
 *   2. STREAM tiles if scroll changed (draw new tiles)
 *   3. SAVE new backgrounds (capture fresh tile data)
 *   4. DRAW sprites (on top of everything)
 * 
 * The pipeline manages sprite slots with per-page state tracking and
 * supports layered rendering (sprites drawn in layer order).
 * 
 * USAGE:
 * 
 *   // Initialization (once)
 *   retro_render_pipeline_t pipeline;
 *   retro_render_pipeline_init(&pipeline, &pageflip, SCREEN_STRIDE);
 *   
 *   // Register sprites (returns slot handle)
 *   int player_slot = retro_render_pipeline_alloc_sprite(&pipeline, 
 *                         scratch0, scratch1, LAYER_PLAYER);
 *   int bullet_slot = retro_render_pipeline_alloc_sprite(&pipeline,
 *                         scratch0_b, scratch1_b, LAYER_BULLETS);
 *   
 *   // Set tile streaming callback
 *   retro_render_pipeline_set_tile_streamer(&pipeline, my_stream_fn, NULL);
 *   
 *   // Each frame:
 *   retro_render_pipeline_begin_frame(&pipeline, scroll_x, scroll_y);
 *   
 *   // Queue sprites for drawing (calculates VRAM, queues save/draw)
 *   retro_render_pipeline_queue_sprite(&pipeline, player_slot, 
 *                                       screen_x, screen_y, draw_player, NULL);
 *   retro_render_pipeline_queue_sprite(&pipeline, bullet_slot,
 *                                       bx, by, draw_bullet, &bullet_data);
 *   
 *   // Execute pipeline (restore, stream, save, draw) and flip
 *   retro_render_pipeline_end_frame(&pipeline);
 */

#ifndef RETRO_RENDER_PIPELINE_H
#define RETRO_RENDER_PIPELINE_H

#include "retro/pageflip.h"
#include <stdint.h>

/* Forward declaration for projectile pool integration */
struct retro_projectile_pool;

/*============================================================================
 * CONFIGURATION
 *============================================================================*/

/* Maximum sprites per pipeline (can be overridden before including) */
#ifndef RENDER_PIPELINE_MAX_SPRITES
#define RENDER_PIPELINE_MAX_SPRITES 64
#endif

/* Maximum draw commands per frame */
#ifndef RENDER_PIPELINE_MAX_DRAWS
#define RENDER_PIPELINE_MAX_DRAWS 64
#endif

/*============================================================================
 * TYPES
 *============================================================================*/

/* Forward declaration */
typedef struct retro_render_pipeline_s retro_render_pipeline_t;

/**
 * Sprite draw callback function.
 * Called during the DRAW phase to render the sprite.
 * 
 * @param vram_addr   VRAM address where sprite should be drawn
 * @param user_data   User-provided context (sprite data, frame index, etc.)
 */
typedef void (*retro_sprite_draw_fn)(uint16_t vram_addr, void *user_data);

/**
 * Extended sprite draw callback with x_offset for auto-dispatch.
 * Called during the DRAW phase with sub-pixel offset for aligned/precise selection.
 * 
 * @param vram_addr   VRAM address where sprite should be drawn
 * @param x_offset    Sub-pixel X offset (0-3), 0 = aligned (fast path)
 * @param user_data   User-provided context (sprite data, frame index, etc.)
 */
typedef void (*retro_sprite_draw_ex_fn)(uint16_t vram_addr, uint8_t x_offset, void *user_data);

/**
 * Tile streaming callback function.
 * Called when scroll changes to stream new tiles into the buffer.
 * 
 * @param page        Page being rendered (0 or 1)
 * @param old_scroll_x Previous scroll X for this page
 * @param old_scroll_y Previous scroll Y for this page
 * @param new_scroll_x New scroll X
 * @param new_scroll_y New scroll Y
 * @param user_data   User-provided context
 */
typedef void (*retro_tile_stream_fn)(int page,
                                      int16_t old_scroll_x, int16_t old_scroll_y,
                                      int16_t new_scroll_x, int16_t new_scroll_y,
                                      void *user_data);

/**
 * Managed sprite slot.
 * Tracks per-page state for background save/restore.
 */
typedef struct {
    retro_sprite_page_state_t page_state[2];  /* Per-page tracking */
    uint8_t layer;                             /* Draw order (0=bottom, 255=top) */
    uint8_t active;                            /* Slot in use? */
    uint8_t pending_cleanup;                   /* Frames of cleanup remaining (0-2) */
} retro_render_sprite_t;

/**
 * Draw command queued for current frame.
 */
typedef struct {
    uint16_t sprite_idx;      /* Index into sprite array */
    uint16_t vram_addr;       /* Calculated VRAM address */
    uint8_t  x_offset;        /* Sub-pixel X offset (0-3), 0 = aligned */
    uint8_t  use_ex_cb;       /* Non-zero to use draw_ex_fn instead of draw_fn */
    uint8_t  restore_only;    /* Non-zero to only restore, no save/draw (deactivation) */
    retro_sprite_draw_fn draw_fn;     /* Standard draw callback */
    retro_sprite_draw_ex_fn draw_ex_fn; /* Extended draw callback with x_offset */
    void *user_data;          /* User context for draw callback */
} retro_render_draw_cmd_t;

/**
 * Render pipeline context.
 */
struct retro_render_pipeline_s {
    /* Page flip system */
    retro_pageflip_t *pageflip;
    uint16_t screen_stride;
    
    /* Sprite pool */
    retro_render_sprite_t sprites[RENDER_PIPELINE_MAX_SPRITES];
    uint16_t sprite_count;
    
    /* Per-frame draw queue */
    retro_render_draw_cmd_t draw_queue[RENDER_PIPELINE_MAX_DRAWS];
    uint16_t draw_count;
    
    /* Tile streaming */
    retro_tile_stream_fn tile_stream_fn;
    void *tile_stream_user_data;
    
    /* Current frame state */
    int16_t scroll_x;
    int16_t scroll_y;
    int16_t cam_x;            /* Camera X for projectile world-to-screen */
    int16_t cam_y;            /* Camera Y for projectile world-to-screen */
    int render_page;          /* Page being rendered this frame */
    
    /* Projectile pool integration (optional) */
    struct retro_projectile_pool *projectile_pool;
    uint16_t projectile_sprite_cache;    /* VRAM offset for projectile sprites */
    uint16_t projectile_sprite_stride;   /* Bytes between sprite types */
    retro_sprite_draw_ex_fn projectile_draw_fn;  /* Extended draw callback with x_offset */
    void *projectile_draw_user_data;     /* User context for draw callback */
    uint8_t projectile_layer;            /* Draw layer for projectiles */
    uint16_t projectile_max_count;       /* Max projectiles (slots reserved) */
    int projectile_base_slot;            /* First slot reserved for projectiles */
};

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/**
 * Initialize the render pipeline.
 * 
 * @param rp            Pipeline context to initialize
 * @param pageflip      Initialized pageflip context
 * @param screen_stride VRAM stride (e.g., 256)
 */
void retro_render_pipeline_init(retro_render_pipeline_t *rp,
                                 retro_pageflip_t *pageflip,
                                 uint16_t screen_stride);

/*============================================================================
 * SPRITE MANAGEMENT
 *============================================================================*/

/**
 * Allocate a sprite slot in the pipeline.
 * 
 * @param rp            Pipeline context
 * @param scratch_page0 Scratch buffer address for page 0
 * @param scratch_page1 Scratch buffer address for page 1
 * @param layer         Draw layer (0=bottom, higher=on top)
 * @return              Sprite slot index, or -1 if pool full
 */
int retro_render_pipeline_alloc_sprite(retro_render_pipeline_t *rp,
                                        uint16_t scratch_page0,
                                        uint16_t scratch_page1,
                                        uint8_t layer);

/**
 * Free a sprite slot.
 * 
 * @param rp            Pipeline context
 * @param slot          Slot index to free
 */
void retro_render_pipeline_free_sprite(retro_render_pipeline_t *rp, int slot);

/**
 * Get direct access to a sprite's page state.
 * Useful for advanced usage or debugging.
 * 
 * @param rp            Pipeline context
 * @param slot          Sprite slot index
 * @return              Pointer to sprite data, or NULL if invalid slot
 */
retro_render_sprite_t *retro_render_pipeline_get_sprite(retro_render_pipeline_t *rp,
                                                         int slot);

/*============================================================================
 * TILE STREAMING
 *============================================================================*/

/**
 * Set the tile streaming callback.
 * Called automatically when scroll changes during end_frame.
 * 
 * @param rp            Pipeline context
 * @param fn            Tile streaming function
 * @param user_data     User context passed to callback
 */
void retro_render_pipeline_set_tile_streamer(retro_render_pipeline_t *rp,
                                              retro_tile_stream_fn fn,
                                              void *user_data);

/*============================================================================
 * FRAME RENDERING
 *============================================================================*/

/**
 * Begin a new frame.
 * Call this first each frame before queuing sprites.
 * 
 * @param rp            Pipeline context
 * @param scroll_x      Current scroll X position
 * @param scroll_y      Current scroll Y position (page-adjusted)
 */
void retro_render_pipeline_begin_frame(retro_render_pipeline_t *rp,
                                        int16_t scroll_x,
                                        int16_t scroll_y);

/**
 * Queue a sprite for drawing this frame.
 * The pipeline will calculate the VRAM address and handle save/restore.
 * 
 * @param rp            Pipeline context
 * @param slot          Sprite slot (from alloc_sprite)
 * @param screen_x      Screen X position (0 = left edge)
 * @param screen_y      Screen Y position (0 = top edge)
 * @param draw_fn       Function to draw the sprite
 * @param user_data     User context passed to draw_fn
 * @return              0 on success, -1 if queue full
 */
int retro_render_pipeline_queue_sprite(retro_render_pipeline_t *rp,
                                        int slot,
                                        int16_t screen_x,
                                        int16_t screen_y,
                                        retro_sprite_draw_fn draw_fn,
                                        void *user_data);

/**
 * Queue a sprite at a specific VRAM address (advanced).
 * Use this when you've pre-calculated the VRAM address.
 * Assumes aligned (x_offset=0) for backwards compatibility.
 * 
 * @param rp            Pipeline context
 * @param slot          Sprite slot
 * @param vram_addr     Pre-calculated VRAM address
 * @param draw_fn       Function to draw the sprite
 * @param user_data     User context passed to draw_fn
 * @return              0 on success, -1 if queue full
 */
int retro_render_pipeline_queue_sprite_at(retro_render_pipeline_t *rp,
                                           int slot,
                                           uint16_t vram_addr,
                                           retro_sprite_draw_fn draw_fn,
                                           void *user_data);

/**
 * Queue a sprite with explicit VRAM address and x_offset (advanced).
 * Use this when you need precise (sub-pixel) positioning with auto-dispatch.
 * 
 * When x_offset == 0, the pipeline uses fast aligned blitters for save/restore.
 * When x_offset != 0, slower precise blitters are used.
 * 
 * Tip: If your sprites always move in 4-pixel increments (x_offset always 0),
 * you automatically get maximum performance without any code changes.
 * 
 * @param rp            Pipeline context
 * @param slot          Sprite slot
 * @param vram_addr     Pre-calculated VRAM address
 * @param x_offset      Sub-pixel X offset (0-3), 0 = aligned (fast path)
 * @param draw_fn       Function to draw the sprite
 * @param user_data     User context passed to draw_fn
 * @return              0 on success, -1 if queue full
 */
int retro_render_pipeline_queue_sprite_ex(retro_render_pipeline_t *rp,
                                           int slot,
                                           uint16_t vram_addr,
                                           uint8_t x_offset,
                                           retro_sprite_draw_fn draw_fn,
                                           void *user_data);

/**
 * Queue a sprite with screen coordinates and extended callback.
 * The extended callback receives x_offset for auto-dispatch between
 * aligned (fast) and precise (sub-pixel) blitters.
 * 
 * Use this when your draw callback needs to handle sub-pixel positioning,
 * such as sprites that must track another sprite's precise position.
 * 
 * @param rp            Pipeline context
 * @param slot          Sprite slot
 * @param screen_x      Screen X coordinate (relative to scroll)
 * @param screen_y      Screen Y coordinate (relative to scroll)
 * @param draw_ex_fn    Extended draw callback with x_offset parameter
 * @param user_data     User context passed to draw callback
 * @return              0 on success, -1 if queue full
 */
int retro_render_pipeline_queue_sprite_ext(retro_render_pipeline_t *rp,
                                            int slot,
                                            int16_t screen_x,
                                            int16_t screen_y,
                                            retro_sprite_draw_ex_fn draw_ex_fn,
                                            void *user_data);

/**
 * Queue a sprite for restore-only (deactivation cleanup).
 * 
 * When a sprite becomes inactive (e.g., explosion finishes, enemy destroyed),
 * call this to ensure its background is restored on BOTH pages. Without this,
 * the alternate page may retain sprite fragments until it's drawn again.
 * 
 * This function queues all quadrants of a multi-part sprite for cleanup.
 * Call this ONCE when the sprite becomes inactive, passing any of its slots.
 * 
 * @param rp            Pipeline context
 * @param slot          Any sprite slot (for single sprites) or first slot of composite
 * @param num_slots     Number of consecutive slots (1 for 16x16, 4 for 32x32)
 */
void retro_render_pipeline_queue_restore(retro_render_pipeline_t *rp,
                                          int slot, int num_slots);

/**
 * End frame and execute the render pipeline.
 * 
 * This performs the full render sequence:
 * 1. RESTORE: Restore all sprite backgrounds (order doesn't matter)
 * 2. STREAM: Call tile streamer if scroll changed
 * 3. SAVE: Save ALL backgrounds first (before any drawing!)
 * 4. DRAW: Draw all sprites in layer order (lower layers first)
 * 5. FLIP: Flip to the rendered page
 * 
 * Note: Steps 3 and 4 are separate passes to handle overlapping sprites
 * correctly. If we save-then-draw per sprite, overlapping sprites would
 * capture each other in their background saves.
 * 
 * @param rp            Pipeline context
 */
void retro_render_pipeline_end_frame(retro_render_pipeline_t *rp);

/*============================================================================
 * MANUAL CONTROL (for advanced usage)
 *============================================================================*/

/**
 * Restore all sprite backgrounds without drawing.
 * Use this for manual pipeline control.
 * 
 * @param rp            Pipeline context
 */
void retro_render_pipeline_restore_all(retro_render_pipeline_t *rp);

/**
 * Stream tiles if scroll changed.
 * Use this for manual pipeline control.
 * 
 * @param rp            Pipeline context
 */
void retro_render_pipeline_stream_tiles(retro_render_pipeline_t *rp);

/**
 * Save and draw all queued sprites.
 * Use this for manual pipeline control.
 * 
 * @param rp            Pipeline context
 */
void retro_render_pipeline_save_and_draw_all(retro_render_pipeline_t *rp);

/**
 * Flip pages without automatic pipeline execution.
 * Use this for manual pipeline control.
 * 
 * @param rp            Pipeline context
 */
void retro_render_pipeline_flip(retro_render_pipeline_t *rp);

/*============================================================================
 * UTILITIES
 *============================================================================*/

/**
 * Get the current render page (0 or 1).
 * 
 * @param rp            Pipeline context
 * @return              Current render page
 */
int retro_render_pipeline_get_render_page(const retro_render_pipeline_t *rp);

/**
 * Calculate VRAM address for a screen position.
 * 
 * @param rp            Pipeline context
 * @param screen_x      Screen X position
 * @param screen_y      Screen Y position
 * @return              VRAM address
 */
uint16_t retro_render_pipeline_calc_vram(const retro_render_pipeline_t *rp,
                                          int16_t screen_x,
                                          int16_t screen_y);

/*============================================================================
 * PROJECTILE POOL INTEGRATION
 * 
 * Attach a projectile pool to the render pipeline for automatic batching.
 * This eliminates the need to manually iterate and queue projectiles -
 * they're automatically added to the draw queue during end_frame.
 * 
 * Benefits:
 * - All sprites (player, enemies, projectiles) batched together
 * - Minimal VGA plane switches (one pass for restore, one for save, one for draw)
 * - Automatic slot management and visibility handling
 * - Consistent layering with other sprites
 *============================================================================*/

/**
 * Projectile pool configuration for render pipeline attachment.
 */
typedef struct {
    struct retro_projectile_pool *pool;   /* Projectile pool to attach */
    uint16_t sprite_cache;                /* VRAM offset for projectile sprites (if VRAM-based) */
    uint16_t sprite_stride;               /* Bytes between sprite types in cache */
    retro_sprite_draw_ex_fn draw_fn;      /* Extended draw callback with x_offset (for auto-dispatch) */
    void *draw_user_data;                 /* User context passed to draw callback */
    uint8_t layer;                        /* Draw layer (e.g., 200 = on top of most things) */
    uint16_t max_projectiles;             /* Max projectiles to reserve slots for */
    const uint16_t *scratch_page0;        /* Array of scratch addresses for page 0 (one per projectile) */
    const uint16_t *scratch_page1;        /* Array of scratch addresses for page 1 (one per projectile) */
} retro_projectile_attach_config_t;

/**
 * Attach a projectile pool to the render pipeline.
 * 
 * This reserves sprite slots for projectiles and sets up automatic
 * queuing during end_frame. Projectiles will be batched with all
 * other sprites, minimizing plane switches.
 * 
 * The draw callback receives:
 * - vram_addr: Where to draw the projectile
 * - user_data: Pointer to the retro_projectile_t being drawn
 * 
 * @param rp            Pipeline context
 * @param config        Projectile attachment configuration
 * @return              0 on success, -1 if not enough sprite slots
 */
int retro_render_pipeline_attach_projectiles(retro_render_pipeline_t *rp,
                                              const retro_projectile_attach_config_t *config);

/**
 * Detach the projectile pool from the pipeline.
 * Frees the reserved sprite slots.
 * 
 * @param rp            Pipeline context
 */
void retro_render_pipeline_detach_projectiles(retro_render_pipeline_t *rp);

/**
 * Set camera offset for projectile world-to-screen conversion.
 * Call this each frame in begin_frame, or use the _ex version.
 * 
 * Note: If not set, projectiles assume world coords == screen coords.
 * 
 * @param rp            Pipeline context
 * @param cam_x         Camera/scroll X offset
 * @param cam_y         Camera/scroll Y offset
 */
void retro_render_pipeline_set_camera(retro_render_pipeline_t *rp,
                                       int16_t cam_x, int16_t cam_y);

/**
 * Begin frame with camera offset for projectiles.
 * Convenience function that combines begin_frame + set_camera.
 * 
 * @param rp            Pipeline context
 * @param scroll_x      Scroll X for tile/sprite positioning
 * @param scroll_y      Scroll Y for tile/sprite positioning  
 * @param cam_x         Camera X for projectile world-to-screen
 * @param cam_y         Camera Y for projectile world-to-screen
 */
void retro_render_pipeline_begin_frame_ex(retro_render_pipeline_t *rp,
                                           int16_t scroll_x,
                                           int16_t scroll_y,
                                           int16_t cam_x,
                                           int16_t cam_y);

#endif /* RETRO_RENDER_PIPELINE_H */
