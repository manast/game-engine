/**
 * @file pageflip_sprite.h
 * @brief Page-flip aware sprite state tracking for batch rendering
 *
 * OVERVIEW
 * ========
 * Manages per-page render state (VRAM position, RAM background, clip values)
 * for individual sprites in a page-flipped environment. Each sprite needs
 * independent state for both pages because we return to each page every
 * other frame, restoring from its own saved background.
 *
 * This module eliminates the repetitive pattern of manually tracking
 * {vram[page], background[page], was_visible[page], clip_top[page], clip_bottom[page]}
 * for every sprite, plus the ~15-line batch-add boilerplate (flag calculation,
 * clip-split detection, batch add call, state update).
 *
 * USAGE
 * =====
 * @code
 * // Declaration (static allocation)
 * retro_pageflip_sprite_t player[4];  // 4 quadrants
 *
 * // Init: assign plane-major RAM background buffers
 * for (i = 0; i < 4; i++) {
 *     retro_pageflip_sprite_init(&player[i],
 *         alloc_background(), alloc_background());
 * }
 *
 * // Game loop:
 * vram = retro_pageflip_calc_sprite_vram_ex(&pageflip, page, ...);
 * retro_pageflip_sprite_add(&player[q], &batch, page,
 *     vram, sprite_ram, x_offset, 0, 0);
 *
 * // For despawned/invisible sprites:
 * retro_pageflip_sprite_restore(&player[q], &batch, page);
 * @endcode
 *
 * CLIP-SPLIT LOGIC
 * ================
 * When a sprite moves between clipped and non-clipped positions (or between
 * different clip amounts), the restore must use the OLD clip values (to
 * restore exactly what was saved) while save/draw use NEW clip values.
 * This is handled automatically by add_to_batch().
 */

#ifndef RETRO_PAGEFLIP_SPRITE_H
#define RETRO_PAGEFLIP_SPRITE_H

#include <stdint.h>

/* Handle __far pointer for non-DOS compilers */
#ifndef RETRO_FAR
#ifdef __WATCOMC__
#define RETRO_FAR __far
#else
#define RETRO_FAR
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Forward declarations */
struct retro_sprite_batch;

/*============================================================================
 * PAGEFLIP SPRITE STATE
 *============================================================================*/

/**
 * Per-page render state for a single sprite.
 *
 * Tracks everything needed to correctly restore/save/draw a sprite
 * on each page of a double-buffered (page-flipped) display.
 *
 * Size: 24 packed bytes per sprite in the DOS 16-bit large memory model.
 */
typedef struct {
    uint16_t vram_addr[2];     /**< [page] Last rendered VRAM position */
    uint8_t RETRO_FAR *background_ram[2]; /**< [page] Background buffer in RAM */
     uint16_t background_vram[2]; /**< [page] Background buffer in VRAM */
    uint8_t  was_visible[2];   /**< [page] Was background saved on this page? */
    uint8_t  clip_top[2];      /**< [page] Top clip rows when bg was saved */
    uint8_t  clip_bottom[2];   /**< [page] Bottom clip rows when bg was saved */
    uint8_t  x_offset[2];      /**< [page] X offset when bg was saved */
} retro_pageflip_sprite_t;

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/**
 * Initialize sprite state with system-RAM background buffers.
 *
 * Zeros all per-page state (vram, visibility, clip) and assigns
 * the plane-major buffers used for background save/restore.
 *
 * @param s             Sprite state to initialize
 * @param background_page0 320-byte RAM background buffer for page 0
 * @param background_page1 320-byte RAM background buffer for page 1
 */
void retro_pageflip_sprite_init(retro_pageflip_sprite_t *s,
                                 uint8_t RETRO_FAR *background_page0,
                                 uint8_t RETRO_FAR *background_page1);

/** Initialize sprite state with per-page strided VRAM background slots. */
void retro_pageflip_sprite_init_vram(retro_pageflip_sprite_t *s,
                                      uint16_t background_page0,
                                      uint16_t background_page1);

/*============================================================================
 * BATCH OPERATIONS
 *============================================================================*/

/**
 * Add sprite to batch with automatic per-page state management.
 *
 * Handles the full batch-add pattern:
 * 1. Sets BATCH_SAVE | BATCH_DRAW flags
 * 2. Adds BATCH_RESTORE if was_visible on this page
 * 3. Detects clip state change → splits restore from save/draw
 * 4. Calls add_ram or add_ram_clipped as appropriate
 * 5. Updates all per-page state (vram, was_visible, clip)
 *
 * For non-clipped sprites, pass clip_top=0, clip_bottom=0.
 *
 * @param s           Sprite state
 * @param batch       Sprite batch to add to
 * @param page        Current render page (0 or 1)
 * @param new_vram    New VRAM address (from calc_sprite_vram_ex)
 * @param sprite_ram  Far pointer to sprite data in RAM
 * @param x_offset    Sub-pixel X offset (0-3)
 * @param clip_top    Rows to skip at top (0 = no top clipping)
 * @param clip_bottom Rows to skip at bottom (0 = no bottom clipping)
 */
void retro_pageflip_sprite_add(retro_pageflip_sprite_t *s,
                                struct retro_sprite_batch *batch,
                                uint8_t page,
                                uint16_t new_vram,
                                uint8_t RETRO_FAR *sprite_ram,
                                uint8_t x_offset,
                                uint8_t clip_top,
                                uint8_t clip_bottom);

/**
 * Restore background only (sprite becoming invisible).
 *
 * Use when a sprite despawns, goes off-screen, or becomes inactive.
 * Adds a BATCH_RESTORE entry if the sprite was visible on this page,
 * using the correct clip values from when the background was saved.
 * Clears was_visible state after restoring.
 *
 * Safe to call even if sprite wasn't visible (no-op).
 *
 * @param s           Sprite state
 * @param batch       Sprite batch to add to
 * @param page        Current render page (0 or 1)
 */
void retro_pageflip_sprite_restore(retro_pageflip_sprite_t *s,
                                    struct retro_sprite_batch *batch,
                                    uint8_t page);

/**
 * Invalidate saved background on a specific page.
 *
 * Call when tilemap streaming overwrites the area where the sprite's
 * background was saved (e.g., after tile streaming on this page).
 * Prevents stale background restore on the next frame for this page.
 *
 * @param s           Sprite state
 * @param page        Which page to invalidate (0 or 1)
 */
void retro_pageflip_sprite_invalidate(retro_pageflip_sprite_t *s,
                                       uint8_t page);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_PAGEFLIP_SPRITE_H */
