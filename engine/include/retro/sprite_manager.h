/*
 * sprite_manager.h - Generic sprite manager for Mode X
 * 
 * Handles batched sprite rendering with phased updates:
 *   Phase 1: RESTORE all old backgrounds
 *   Phase 2: SAVE all new backgrounds
 *   Phase 3: BLIT all sprites
 * 
 * Supports two rendering modes:
 *   - Precise: Any X position (per-plane processing)
 *   - Aligned: X snapped to 4-pixel boundary (fast Write Mode 1 latch copy)
 * 
 * Usage:
 *   1. Call retro_sprite_mgr_init() at startup
 *   2. Each frame:
 *      - retro_sprite_mgr_begin_frame()
 *      - For each actor needing rendering, call retro_sprite_mgr_queue_*()
 *      - retro_sprite_mgr_execute()
 */

#ifndef RETRO_SPRITE_MANAGER_H
#define RETRO_SPRITE_MANAGER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Maximum number of sprites that can be queued per frame
 */
#define RETRO_SPRITE_MGR_MAX_SPRITES 16

/*
 * Scratch buffer sizes for background saves (bytes per sprite)
 * Aligned mode: 4 bytes × 16 rows = 64 bytes (all planes at once)
 * Precise mode: 5 bytes × 16 rows × 4 planes = 320 bytes
 */
#define RETRO_SPRITE_MGR_SCRATCH_ALIGNED  64
#define RETRO_SPRITE_MGR_SCRATCH_PRECISE  320

/*
 * Sprite update entry - describes one sprite's rendering needs
 */
typedef struct {
    uint16_t old_screen;        /* VRAM address of previous position (for restore) */
    uint16_t new_screen;        /* VRAM address of new position */
    uint16_t scratch;           /* VRAM address of background scratch area */
    uint16_t sprite_src;        /* VRAM address of sprite data in cache */
    uint8_t  new_x_offset;      /* Sub-pixel X offset (0-3) for precise mode */
    uint8_t  has_old;           /* Non-zero if old_screen is valid (needs restore) */
    uint8_t  needs_restore_only;/* Non-zero if only restoring (sprite leaving viewport) */
    uint8_t  flip_h;            /* Non-zero to draw sprite horizontally mirrored */
} retro_sprite_update_t;

/*
 * Sprite manager state
 */
typedef struct {
    retro_sprite_update_t updates[RETRO_SPRITE_MGR_MAX_SPRITES];
    uint8_t num_pending;
    uint16_t screen_stride;     /* Bytes per scanline (e.g., 168 for Mode X with mirroring) */
    uint16_t scratch_base;      /* VRAM base address for scratch storage */
    uint16_t src_stride;        /* Source sprite stride (for strided storage mode) */
    uint8_t aligned_mode;       /* Non-zero for 4-pixel aligned mode */
    uint8_t strided_mode;       /* Non-zero for strided storage (vertical scroll) */
} retro_sprite_mgr_t;

/*
 * Initialize the sprite manager
 * 
 * @param mgr           Pointer to sprite manager instance
 * @param screen_stride Bytes per scanline in VRAM
 * @param scratch_base  VRAM address where scratch storage begins
 * @param aligned_mode  Non-zero to use 4-pixel aligned mode (faster)
 */
void retro_sprite_mgr_init(retro_sprite_mgr_t *mgr,
                           uint16_t screen_stride,
                           uint16_t scratch_base,
                           uint8_t aligned_mode);

/*
 * Configure strided storage mode (for vertical scroll architectures).
 * In strided mode, sprite rows in cache are stored at stride intervals,
 * not packed consecutively. This matches the wide-stride VRAM layout.
 * 
 * @param mgr         Sprite manager
 * @param strided     Non-zero to enable strided mode
 * @param src_stride  Source sprite stride (usually same as screen_stride)
 */
void retro_sprite_mgr_set_strided(retro_sprite_mgr_t *mgr, 
                                   uint8_t strided, 
                                   uint16_t src_stride);

/*
 * Set rendering mode (can be changed at runtime)
 */
void retro_sprite_mgr_set_aligned(retro_sprite_mgr_t *mgr, uint8_t aligned);

/*
 * Begin a new frame - clears the pending queue
 */
void retro_sprite_mgr_begin_frame(retro_sprite_mgr_t *mgr);

/*
 * Queue a sprite that just entered the viewport (needs save + draw)
 * 
 * @param mgr           Sprite manager
 * @param new_screen    VRAM address to draw at
 * @param sprite_src    VRAM address of sprite data in cache
 * @param sprite_index  Index for scratch allocation (0 to MAX_SPRITES-1)
 * @param x_offset      Sub-pixel X offset (0-3), ignored in aligned mode
 * @param flip_h        Non-zero to draw sprite horizontally mirrored
 */
void retro_sprite_mgr_queue_enter(retro_sprite_mgr_t *mgr,
                                  uint16_t new_screen,
                                  uint16_t sprite_src,
                                  uint8_t sprite_index,
                                  uint8_t x_offset,
                                  uint8_t flip_h);

/*
 * Queue a sprite that moved within the viewport (needs restore + save + draw)
 * 
 * @param mgr           Sprite manager
 * @param old_screen    Previous VRAM address (to restore)
 * @param new_screen    New VRAM address to draw at
 * @param sprite_src    VRAM address of sprite data in cache
 * @param sprite_index  Index for scratch allocation
 * @param x_offset      Sub-pixel X offset (0-3)
 * @param flip_h        Non-zero to draw sprite horizontally mirrored
 */
void retro_sprite_mgr_queue_move(retro_sprite_mgr_t *mgr,
                                 uint16_t old_screen,
                                 uint16_t new_screen,
                                 uint16_t sprite_src,
                                 uint8_t sprite_index,
                                 uint8_t x_offset,
                                 uint8_t flip_h);

/*
 * Queue a sprite that's exiting the viewport (needs restore only)
 * 
 * @param mgr           Sprite manager
 * @param old_screen    VRAM address to restore
 * @param sprite_index  Index for scratch allocation
 */
void retro_sprite_mgr_queue_exit(retro_sprite_mgr_t *mgr,
                                 uint16_t old_screen,
                                 uint8_t sprite_index);

/*
 * Execute all queued sprite updates in optimal order:
 *   Phase 1: Restore all old backgrounds
 *   Phase 2: Save all new backgrounds
 *   Phase 3: Blit all sprites
 */
void retro_sprite_mgr_execute(retro_sprite_mgr_t *mgr);

/*
 * Get the scratch buffer address for a given sprite index
 */
uint16_t retro_sprite_mgr_get_scratch(const retro_sprite_mgr_t *mgr, uint8_t sprite_index);

/*
 * Get number of pending updates (for debugging)
 */
uint8_t retro_sprite_mgr_get_pending_count(const retro_sprite_mgr_t *mgr);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_SPRITE_MANAGER_H */
