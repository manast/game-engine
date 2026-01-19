/**
 * @file sprite_batch.h
 * @brief Batch sprite renderer for Mode X - minimizes VGA register switches
 * 
 * OVERVIEW
 * ========
 * The batch renderer collects sprite operations and executes them in an
 * optimized order that minimizes expensive VGA port I/O:
 * 
 * Traditional per-sprite approach (10 sprites):
 *   - 10 × (restore + save + draw) = 30+ Write Mode switches
 *   - 10 × 4 planes × 3 ops = 120 Map Mask switches
 * 
 * Batch approach (10 sprites):
 *   - 2 Write Mode switches total (WM1 for save/restore, WM0 for draw)
 *   - 4 Map Mask switches for draw phase (one per plane)
 *   - ~60× fewer register writes!
 * 
 * EXECUTION ORDER
 * ===============
 * Phase 1 - RESTORE (Write Mode 1, all planes):
 *   Copy saved backgrounds back to screen for sprites that moved/exited
 * 
 * Phase 2 - SAVE (Write Mode 1, all planes):
 *   Save new background areas for sprites that moved/entered
 * 
 * Phase 3 - DRAW (Write Mode 0, per-plane):
 *   For each plane 0-3:
 *     Draw all sprites' plane data with masking
 * 
 * USAGE
 * =====
 * @code
 * // Static allocation
 * retro_sprite_batch_entry_t entries[32];
 * retro_sprite_batch_t batch;
 * 
 * retro_sprite_batch_init(&batch, entries, 32, SCREEN_STRIDE);
 * 
 * // Each frame:
 * retro_sprite_batch_clear(&batch);
 * 
 * // Add sprites based on their update action
 * if (player_moved) {
 *     retro_sprite_batch_add(&batch, old_vram, new_vram, scratch, 
 *                            sprite_cache, BATCH_RESTORE | BATCH_SAVE | BATCH_DRAW);
 * }
 * if (enemy_exited) {
 *     retro_sprite_batch_add(&batch, enemy_vram, 0, scratch, 0, BATCH_RESTORE);
 * }
 * 
 * // Execute all operations in optimized order
 * retro_sprite_batch_execute(&batch);
 * @endcode
 * 
 * @note All sprites in a batch must use the same screen stride.
 * @note Sprites are processed in add order within each phase (back-to-front).
 */

#ifndef RETRO_SPRITE_BATCH_H
#define RETRO_SPRITE_BATCH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * BATCH OPERATION FLAGS
 *============================================================================*/

/** Restore old background (sprite moved or exited) */
#define BATCH_RESTORE   0x01

/** Save new background (sprite moved or entered) */
#define BATCH_SAVE      0x02

/** Draw sprite at new position */
#define BATCH_DRAW      0x04

/** Common combinations */
#define BATCH_MOVE      (BATCH_RESTORE | BATCH_SAVE | BATCH_DRAW)
#define BATCH_ENTER     (BATCH_SAVE | BATCH_DRAW)
#define BATCH_EXIT      (BATCH_RESTORE)

/*============================================================================
 * BATCH ENTRY STRUCTURE
 *============================================================================*/

/**
 * Single sprite entry in the batch.
 * 
 * Memory layout optimized for 16-bit DOS (12 bytes per entry):
 * - 32 entries = 384 bytes
 * - 64 entries = 768 bytes
 */
typedef struct {
    uint16_t old_vram;      /**< Previous VRAM position (for restore) */
    uint16_t new_vram;      /**< New VRAM position (for save/draw) */
    uint16_t scratch;       /**< Background save buffer in VRAM */
    uint16_t sprite_cache;  /**< Sprite data in VRAM cache (plane 0) */
    uint8_t flags;          /**< BATCH_RESTORE | BATCH_SAVE | BATCH_DRAW */
    uint8_t sprite_type;    /**< 0=normal, 1=mirrored (flip-H) */
} retro_sprite_batch_entry_t;

/*============================================================================
 * BATCH RENDERER STRUCTURE
 *============================================================================*/

/**
 * Batch sprite renderer state.
 * 
 * The batch collects sprite operations during the frame and executes
 * them all at once in an optimized order during VBLANK.
 */
typedef struct retro_sprite_batch {
    retro_sprite_batch_entry_t *entries;  /**< Array of sprite entries */
    uint16_t count;                        /**< Current number of entries */
    uint16_t capacity;                     /**< Maximum entries */
    uint16_t stride;                       /**< Screen stride (bytes/row) */
} retro_sprite_batch_t;

/*============================================================================
 * SPRITE TYPE CONSTANTS
 *============================================================================*/

/** Normal sprite (no flip) */
#define SPRITE_TYPE_NORMAL   0

/** Horizontally mirrored sprite */
#define SPRITE_TYPE_MIRROR   1

/*============================================================================
 * API FUNCTIONS
 *============================================================================*/

/**
 * Initialize a sprite batch.
 * 
 * @param batch     Batch structure to initialize
 * @param buffer    Pre-allocated entry buffer (static allocation)
 * @param capacity  Maximum number of sprites in batch
 * @param stride    Screen stride in bytes (e.g., 256 for shmup mode)
 */
void retro_sprite_batch_init(retro_sprite_batch_t *batch,
                              retro_sprite_batch_entry_t *buffer,
                              uint16_t capacity,
                              uint16_t stride);

/**
 * Clear the batch for a new frame.
 * Call at the start of each frame before adding sprites.
 * 
 * @param batch     Batch to clear
 */
void retro_sprite_batch_clear(retro_sprite_batch_t *batch);

/**
 * Add a sprite to the batch.
 * 
 * @param batch         Batch to add to
 * @param old_vram      Previous VRAM address (for restore), 0 if none
 * @param new_vram      New VRAM address (for save/draw), 0 if none
 * @param scratch       VRAM address of background save buffer
 * @param sprite_cache  VRAM address of sprite data (in plane 0 cache)
 * @param flags         Operation flags (BATCH_RESTORE | BATCH_SAVE | BATCH_DRAW)
 * @return              1 on success, 0 if batch is full
 */
int retro_sprite_batch_add(retro_sprite_batch_t *batch,
                            uint16_t old_vram,
                            uint16_t new_vram,
                            uint16_t scratch,
                            uint16_t sprite_cache,
                            uint8_t flags);

/**
 * Add a mirrored sprite to the batch.
 * 
 * Same as retro_sprite_batch_add but uses the mirror blitter for drawing.
 * The sprite_cache should point to a VRAM_ASSET_SPRITE_MIRROR asset.
 * 
 * @param batch         Batch to add to
 * @param old_vram      Previous VRAM address (for restore), 0 if none
 * @param new_vram      New VRAM address (for save/draw), 0 if none
 * @param scratch       VRAM address of background save buffer
 * @param sprite_cache  VRAM address of mirrored sprite data
 * @param flags         Operation flags (BATCH_RESTORE | BATCH_SAVE | BATCH_DRAW)
 * @return              1 on success, 0 if batch is full
 */
int retro_sprite_batch_add_mirror(retro_sprite_batch_t *batch,
                                   uint16_t old_vram,
                                   uint16_t new_vram,
                                   uint16_t scratch,
                                   uint16_t sprite_cache,
                                   uint8_t flags);

/**
 * Execute all batched operations in optimized order.
 * 
 * Execution order:
 * 1. Set Write Mode 1, Map Mask 0x0F
 * 2. Restore all backgrounds (entries with BATCH_RESTORE)
 * 3. Save all backgrounds (entries with BATCH_SAVE)
 * 4. Set Write Mode 0
 * 5. For each plane 0-3:
 *    - Set Map Mask for plane
 *    - Draw all sprites (entries with BATCH_DRAW)
 * 
 * @param batch     Batch to execute
 */
void retro_sprite_batch_execute(retro_sprite_batch_t *batch);

/**
 * Get number of sprites currently in batch.
 * 
 * @param batch     Batch to query
 * @return          Number of entries
 */
static inline uint16_t retro_sprite_batch_count(const retro_sprite_batch_t *batch) {
    return batch->count;
}

/**
 * Check if batch is full.
 * 
 * @param batch     Batch to query
 * @return          1 if full, 0 if space available
 */
static inline int retro_sprite_batch_full(const retro_sprite_batch_t *batch) {
    return batch->count >= batch->capacity;
}

/*============================================================================
 * LOW-LEVEL ASM BATCH FUNCTIONS (for advanced usage)
 * 
 * These are the underlying ASM routines used by retro_sprite_batch_execute().
 * They can be called directly for custom batch processing.
 *============================================================================*/

/**
 * Descriptor for batch draw operations.
 * 4 bytes per sprite - minimal size for cache efficiency.
 */
typedef struct {
    uint16_t dest_vram;     /**< Screen destination VRAM offset */
    uint16_t src_vram;      /**< Sprite cache source VRAM offset */
} retro_batch_draw_desc_t;

/**
 * Descriptor for batch save/restore operations.
 */
typedef struct {
    uint16_t screen_vram;   /**< Screen VRAM offset */
    uint16_t scratch_vram;  /**< Scratch buffer VRAM offset */
} retro_batch_bg_desc_t;

/**
 * Draw all sprites for a single plane.
 * Call 4 times (plane 0-3) for complete batch draw.
 * 
 * @param plane         Plane to draw (0-3)
 * @param descriptors   Far pointer to array of draw descriptors
 * @param count         Number of sprites
 * @param dest_stride   Screen stride (bytes per row)
 * @param src_stride    Sprite cache stride (usually same as dest_stride)
 */
void modex_batch_draw_plane(uint8_t plane, 
                            retro_batch_draw_desc_t __far *descriptors,
                            uint16_t count,
                            uint16_t dest_stride,
                            uint16_t src_stride);

/**
 * Save backgrounds for all sprites in batch.
 * Uses Write Mode 1 for fast all-plane latch copy.
 * 
 * @param descriptors   Far pointer to array of bg descriptors
 * @param count         Number of sprites
 * @param screen_stride Screen stride
 * @param scratch_stride Scratch buffer stride
 */
void modex_batch_save_bg(retro_batch_bg_desc_t __far *descriptors,
                         uint16_t count,
                         uint16_t screen_stride,
                         uint16_t scratch_stride);

/**
 * Restore backgrounds for all sprites in batch.
 * Uses Write Mode 1 for fast all-plane latch copy.
 * 
 * @param descriptors   Far pointer to array of bg descriptors  
 * @param count         Number of sprites
 * @param screen_stride Screen stride
 * @param scratch_stride Scratch buffer stride
 */
void modex_batch_restore_bg(retro_batch_bg_desc_t __far *descriptors,
                            uint16_t count,
                            uint16_t screen_stride,
                            uint16_t scratch_stride);

/**
 * Combined restore + save with single Write Mode 1 setup.
 * More efficient than calling restore and save separately.
 * 
 * @param restore_descs   Far pointer to restore descriptors
 * @param restore_count   Number of sprites to restore
 * @param save_descs      Far pointer to save descriptors
 * @param save_count      Number of sprites to save
 * @param screen_stride   Screen stride
 * @param scratch_stride  Scratch buffer stride
 */
void modex_batch_restore_save_bg(retro_batch_bg_desc_t __far *restore_descs,
                                  uint16_t restore_count,
                                  retro_batch_bg_desc_t __far *save_descs,
                                  uint16_t save_count,
                                  uint16_t screen_stride,
                                  uint16_t scratch_stride);

/**
 * Draw all sprites for all 4 planes with minimal Map Mask switches.
 * Only 5 Map Mask writes total (one per plane + restore), vs 8 with
 * separate per-plane calls.
 * 
 * @param descriptors   Far pointer to array of draw descriptors
 * @param count         Number of sprites
 * @param dest_stride   Screen stride
 * @param src_stride    Sprite cache stride
 */
void modex_batch_draw_all_planes(retro_batch_draw_desc_t __far *descriptors,
                                  uint16_t count,
                                  uint16_t dest_stride,
                                  uint16_t src_stride);

/* Watcom pragma aux declarations */
#pragma aux modex_batch_draw_plane parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_draw_all_planes parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_save_bg parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_restore_bg parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_restore_save_bg parm caller [] modify [ax bx cx dx si di es ds]

#ifdef __cplusplus
}
#endif

#endif /* RETRO_SPRITE_BATCH_H */
