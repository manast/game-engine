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
 * retro_sprite_batch_init(&batch, entries, 32, SCREEN_STRIDE, 4);  // scratch_stride=4 for packed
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

/* Host compilers have no __far. It is a keyword in Watcom, not a macro, so
 * testing only #ifndef __far would erase it and push far data into DGROUP. */
#if !defined(__WATCOMC__) && !defined(__far)
#define __far
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * BATCH LIMIT
 *
 * One batch executes at most this many VRAM sprites and this many RAM
 * sprites. The init calls clamp larger capacities, so an add past the limit
 * returns 0 instead of the sprite disappearing during execution.
 *============================================================================*/
#define RETRO_SPRITE_BATCH_MAX 96

/*============================================================================
 * BATCH OPERATION FLAGS
 *============================================================================*/

/** Restore old background (sprite moved or exited) */
#define BATCH_RESTORE   0x01

/** Save new background (sprite moved or entered) */
#define BATCH_SAVE      0x02

/** Draw sprite at new position */
#define BATCH_DRAW      0x04

/** RAM draw format: copy every pixel, including color index zero */
#define BATCH_OPAQUE    0x08

/** Common combinations */
#define BATCH_MOVE      (BATCH_RESTORE | BATCH_SAVE | BATCH_DRAW)
#define BATCH_ENTER     (BATCH_SAVE | BATCH_DRAW)
#define BATCH_EXIT      (BATCH_RESTORE)

/*============================================================================
 * BATCH ENTRY STRUCTURE
 *============================================================================*/

/**
 * Single sprite entry in the batch (VRAM-based sprites).
 *
 * Memory layout optimized for 16-bit DOS (11 packed bytes per entry):
 * - 32 entries = 352 bytes
 * - 64 entries = 704 bytes
 */
typedef struct {
    uint16_t old_vram;      /**< Previous VRAM position (for restore) */
    uint16_t new_vram;      /**< New VRAM position (for save/draw) */
    uint16_t scratch;       /**< Background save buffer in VRAM */
    uint16_t sprite_cache;  /**< Sprite data in VRAM cache (plane 0) */
    uint8_t flags;          /**< BATCH_RESTORE | BATCH_SAVE | BATCH_DRAW */
    uint8_t sprite_type;    /**< SPRITE_TYPE_* draw format */
    uint8_t x_offset;       /**< Sub-pixel X offset (0-3) */
} retro_sprite_batch_entry_t;

/**
 * Single sprite entry for RAM-based sprites.
 *
 * Larger than VRAM entry due to far pointers (19 packed bytes per entry):
 * - 32 entries = 608 bytes
 * - 64 entries = 1216 bytes
 */
typedef struct {
    uint16_t old_vram;        /**< Previous VRAM position (for restore) */
    uint16_t new_vram;        /**< New VRAM position (for save/draw) */
    uint8_t __far *background_ram; /**< Plane-major background buffer in RAM */
    uint8_t __far *sprite_ram; /**< Far pointer to sprite data in RAM */
    uint16_t background_vram; /**< Strided VRAM background, when background_ram is NULL */
    uint8_t flags;            /**< BATCH_* operation and RAM draw-format flags */
    uint8_t old_x_offset;     /**< Saved background X offset (0-3) */
    uint8_t x_offset;         /**< Sub-pixel X offset (0-3) */
    uint8_t clip_top;         /**< Rows to skip at top (0-15 for clipping) */
    uint8_t clip_bottom;      /**< Rows to skip at bottom (0-15 for clipping) */
} retro_sprite_batch_entry_ram_t;

/*============================================================================
 * BATCH RENDERER STRUCTURE
 *============================================================================*/

/**
 * Batch sprite renderer state.
 *
 * The batch collects sprite operations during the frame and executes
 * them all at once in an optimized order during VBLANK.
 *
 * Supports both VRAM-based and RAM-based sprite pixels. RAM-pixel sprites may
 * save backgrounds in VRAM for Write Mode 1 transfers or in far RAM as a
 * capacity fallback.
 */
typedef struct retro_sprite_batch {
    /* VRAM-based sprites */
    retro_sprite_batch_entry_t *entries;      /**< Array of VRAM sprite entries */
    uint16_t count;                           /**< Current VRAM sprite count */
    uint16_t capacity;                        /**< Maximum VRAM sprites */

    /* RAM-based sprites */
    retro_sprite_batch_entry_ram_t *ram_entries; /**< Array of RAM sprite entries (can be NULL) */
    uint16_t ram_count;                       /**< Current RAM sprite count */
    uint16_t ram_capacity;                    /**< Maximum RAM sprites (0 if disabled) */

    /* Shared config */
    uint16_t stride;                          /**< Screen stride (bytes/row) */
    uint16_t scratch_stride;                  /**< Scratch buffer stride (4 for packed) */
} retro_sprite_batch_t;

/*============================================================================
 * SPRITE TYPE CONSTANTS
 *============================================================================*/

/** Normal sprite (no flip) - uses mask-based blitter */
#define SPRITE_TYPE_NORMAL   0

/** Horizontally mirrored sprite - uses mirror blitter */
#define SPRITE_TYPE_MIRROR   1

/** Fully opaque sprite stored without mask bytes */
#define SPRITE_TYPE_OPAQUE   2

/** COLOR0 sprite with arbitrary X offset (per-plane blit) */
#define SPRITE_TYPE_COLOR0_PRECISE 3

/** COLOR0 sprite from RAM (not VRAM cache) - faster RAM→VRAM blit */
#define SPRITE_TYPE_COLOR0_RAM 4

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
 * @param scratch_stride  Scratch buffer stride (4 for packed Write Mode 1)
 */
void retro_sprite_batch_init(retro_sprite_batch_t *batch,
                              retro_sprite_batch_entry_t *buffer,
                              uint16_t capacity,
                              uint16_t stride,
                              uint16_t scratch_stride);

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
 * @param scratch        Background save buffer in VRAM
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
 * The sprite_cache must use the exact cache layout expected by
 * modex_sprite_blit_aligned_mirror_strided(). The current
 * VRAM_ASSET_SPRITE_MIRROR manager upload path is not compatible; prefer
 * precomputed left/right COLOR0 RAM sprites for new code.
 *
 * @param batch         Batch to add to
 * @param old_vram      Previous VRAM address (for restore), 0 if none
 * @param new_vram      New VRAM address (for save/draw), 0 if none
 * @param scratch        Background save buffer in VRAM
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
 * Add a fully opaque sprite stored in maskless COLOR0 layout.
 * Every source pixel is copied, including color index zero.
 */
int retro_sprite_batch_add_opaque(retro_sprite_batch_t *batch,
                                   uint16_t old_vram,
                                   uint16_t new_vram,
                                   uint16_t scratch,
                                   uint16_t sprite_cache,
                                   uint8_t x_offset,
                                   uint8_t flags);

/**
 * Add a COLOR0 sprite with arbitrary X offset (precise, per-plane blit).
 *
 * @param x_offset     Sub-pixel X offset (0-3)
 */
int retro_sprite_batch_add_color0_precise(retro_sprite_batch_t *batch,
                                           uint16_t old_vram,
                                           uint16_t new_vram,
                                           uint16_t scratch,
                                           uint16_t sprite_cache,
                                           uint8_t x_offset,
                                           uint8_t flags);

/*============================================================================
 * RAM SPRITE FUNCTIONS
 *
 * RAM sprites are faster than VRAM cache sprites for certain workloads
 * because RAM reads are fast and we only write to VRAM.
 *============================================================================*/

/**
 * Initialize RAM sprite support for a batch.
 * Call after retro_sprite_batch_init() if RAM sprites are needed.
 *
 * @param batch         Batch structure (already initialized)
 * @param ram_buffer    Pre-allocated RAM entry buffer (static allocation)
 * @param ram_capacity  Maximum number of RAM sprites (at most
 *                      RETRO_SPRITE_BATCH_MAX)
 */
void retro_sprite_batch_init_ram(retro_sprite_batch_t *batch,
                                  retro_sprite_batch_entry_ram_t *ram_buffer,
                                  uint16_t ram_capacity);

/**
 * Add a RAM-based COLOR0 sprite to the batch.
 *
 * Faster than VRAM cache sprites because:
 * - RAM reads are instant (no VGA latency)
 * - Skip VRAM latch reads entirely
 * - Only VRAM writes happen
 *
 * @param batch         Batch to add to
 * @param old_vram      Previous VRAM address (for restore), 0 if none
 * @param new_vram      New VRAM address (for save/draw), 0 if none
 * @param scratch       VRAM address of background save buffer
 * @param sprite_ram    Far pointer to sprite data in RAM (strided format)
 * @param x_offset      Sub-pixel X offset (0-3)
 * @param flags         BATCH_* flags; add BATCH_OPAQUE to copy color zero
 * @return              1 on success, 0 if batch is full
 */
int retro_sprite_batch_add_ram(retro_sprite_batch_t *batch,
                                uint16_t old_vram,
                                uint16_t new_vram,
                                uint8_t __far *background_ram,
                                uint8_t __far *sprite_ram,
                                uint8_t x_offset,
                                uint8_t flags);

/**
 * Add a RAM sprite with independent saved and current sub-byte offsets.
 * Restore width is derived from old_x_offset; save/draw use x_offset.
 */
int retro_sprite_batch_add_ram_offsets(retro_sprite_batch_t *batch,
                                        uint16_t old_vram,
                                        uint16_t new_vram,
                                        uint8_t __far *background_ram,
                                        uint8_t __far *sprite_ram,
                                        uint8_t old_x_offset,
                                        uint8_t x_offset,
                                        uint8_t flags);

/**
 * Add a RAM-based COLOR0 sprite with vertical clipping.
 *
 * Use this for sprites partially off the top or bottom of the screen.
 * The blitter will skip the specified rows and only save/draw the visible portion.
 *
 * Example: Sprite at screen_y = -5 (top 5 rows off-screen)
 *   - clip_top = 5 (skip rows 0-4)
 *   - new_vram = calc_vram(screen_x, 0) (draw at Y=0, not Y=-5)
 *   - Blitter draws rows 5-15 of sprite at screen rows 0-10
 *
 * @param batch         Batch to add to
 * @param old_vram      Previous VRAM address (for restore), 0 if none
 * @param new_vram      New VRAM address (for save/draw) - should be at clipped position
 * @param background_ram Plane-major 320-byte background buffer in system RAM
 * @param sprite_ram    Far pointer to sprite data in RAM (strided format)
 * @param x_offset      Sub-pixel X offset (0-3)
 * @param flags         BATCH_* flags; add BATCH_OPAQUE to copy color zero
 * @param clip_top      Rows to skip at top (0 = no clipping)
 * @param clip_bottom   Rows to skip at bottom (0 = no clipping)
 * @return              1 on success, 0 if batch is full
 */
int retro_sprite_batch_add_ram_clipped(retro_sprite_batch_t *batch,
                                        uint16_t old_vram,
                                        uint16_t new_vram,
                                        uint8_t __far *background_ram,
                                        uint8_t __far *sprite_ram,
                                        uint8_t x_offset,
                                        uint8_t flags,
                                        uint8_t clip_top,
                                        uint8_t clip_bottom);

/**
 * Add a clipped RAM sprite with independent saved and current sub-byte offsets.
 * Restore width is derived from old_x_offset; save/draw use x_offset.
 */
int retro_sprite_batch_add_ram_clipped_offsets(
    retro_sprite_batch_t *batch,
    uint16_t old_vram,
    uint16_t new_vram,
    uint8_t __far *background_ram,
    uint8_t __far *sprite_ram,
    uint8_t old_x_offset,
    uint8_t x_offset,
    uint8_t flags,
    uint8_t clip_top,
    uint8_t clip_bottom);

/**
 * Add a RAM-pixel sprite whose background scratch is stored in VRAM.
 * The scratch allocation must be at least 5 bytes by 16 rows and use the
 * batch scratch stride. Sprite drawing still reads pixels from sprite_ram.
 */
int retro_sprite_batch_add_ram_vram_bg_offsets(
    retro_sprite_batch_t *batch,
    uint16_t old_vram,
    uint16_t new_vram,
    uint16_t background_vram,
    uint8_t __far *sprite_ram,
    uint8_t old_x_offset,
    uint8_t x_offset,
    uint8_t flags);

/** Add a clipped RAM-pixel sprite with its background scratch in VRAM. */
int retro_sprite_batch_add_ram_vram_bg_clipped_offsets(
    retro_sprite_batch_t *batch,
    uint16_t old_vram,
    uint16_t new_vram,
    uint16_t background_vram,
    uint8_t __far *sprite_ram,
    uint8_t old_x_offset,
    uint8_t x_offset,
    uint8_t flags,
    uint8_t clip_top,
    uint8_t clip_bottom);

/**
 * Execute all batched operations in optimized order.
 *
 * Execution order:
 * 1. Restore far-RAM backgrounds in Write Mode 0
 * 2. Restore/save all VRAM backgrounds in one Write Mode 1 session
 * 3. Save far-RAM fallback backgrounds
 * 4. For each plane 0-3:
 *    - Set Map Mask for plane
 *    - Draw all RAM sprites (entries with BATCH_DRAW)
 *
 * @param batch     Batch to execute
 */
void retro_sprite_batch_execute(retro_sprite_batch_t *batch);

/**
 * Execute RESTORE phase only (Write Mode 1).
 *
 * Restores old sprite backgrounds for sprites that moved/exited.
 * Use this before tile streaming in scrolling games to prevent the restore
 * from overwriting freshly-streamed tiles at circular buffer wrap points.
 *
 * Typical split-phase usage:
 * @code
 * retro_sprite_batch_execute_restore(&batch);     // 1. Undo old sprites
 * retro_modex_tilemap_stream_tiles_page(...);      // 2. Stream fresh tiles
 * retro_sprite_batch_execute_save_draw(&batch);    // 3. Save bg + draw sprites
 * @endcode
 *
 * @param batch     Batch to execute (restore entries only)
 */
void retro_sprite_batch_execute_restore(retro_sprite_batch_t *batch);

/**
 * Restore phase without changing VGA write mode.
 * PRE-CONDITION: Write Mode 1 and all four planes are enabled.
 */
void retro_sprite_batch_execute_restore_no_mode(retro_sprite_batch_t *batch);

/** Restore only system-RAM sprite backgrounds. Requires Write Mode 0. */
void retro_sprite_batch_execute_restore_ram(retro_sprite_batch_t *batch);

/**
 * Execute SAVE + DRAW phases only.
 *
 * Saves new backgrounds and draws sprites. Must be called after
 * retro_sprite_batch_execute_restore() and tile streaming.
 *
 * @param batch     Batch to execute (save + draw entries only)
 */
void retro_sprite_batch_execute_save_draw(retro_sprite_batch_t *batch);

/**
 * Save phase without changing VGA write mode.
 * PRE-CONDITION: Write Mode 1 and all four planes are enabled.
 */
void retro_sprite_batch_execute_save_no_mode(retro_sprite_batch_t *batch);

/** Save only system-RAM sprite backgrounds (VRAM to RAM). */
void retro_sprite_batch_execute_save_ram(retro_sprite_batch_t *batch);

/**
 * Draw phase only. Caller must have restored Write Mode 0.
 */
void retro_sprite_batch_execute_draw(retro_sprite_batch_t *batch);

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

/** Opaque VRAM draw descriptor using maskless COLOR0 storage. */
typedef struct {
    uint16_t dest_vram;
    uint16_t src_vram;
    uint8_t x_offset;       /**< Sub-byte X offset (0-3) */
} retro_batch_draw_opaque_desc_t;

/**
 * Descriptor for batch save/restore operations.
 */
typedef struct {
    uint16_t screen_vram;   /**< Screen VRAM offset */
    uint16_t scratch_vram;  /**< Scratch buffer VRAM offset */
} retro_batch_bg_desc_t;

/** Bytes required for one precise 16x16 background in system RAM. */
#define RETRO_SPRITE_BG_RAM_BYTES (4u * 5u * 16u)

/**
 * Background transfer descriptor for a RAM-resident sprite.
 * Scratch layout is plane-major with four 80-byte slots. Aligned backgrounds
 * use the first 64 bytes of each slot; precise backgrounds use all 80 bytes.
 */
typedef struct {
    uint16_t screen_vram;
    uint16_t rows;
    uint8_t __far *scratch_ram;
    uint16_t row_bytes;       /**< 4 when aligned, 5 when precise */
} retro_batch_bg_ram_desc_t;

/** Row-counted Write Mode 1 transfer descriptor for VRAM scratch. */
typedef struct {
    uint16_t screen_vram;
    uint16_t scratch_vram;
    uint16_t rows;
    uint16_t row_bytes;       /**< 4 when aligned, 5 when precise */
} retro_batch_bg_vram_desc_t;

/**
 * Restore RAM sprite backgrounds from system RAM to VRAM in Write Mode 0.
 * Processes all descriptors plane-by-plane with four Map Mask changes total.
 */
void modex_batch_restore_bg_ram(
    retro_batch_bg_ram_desc_t __far *descriptors,
    uint16_t count,
    uint16_t screen_stride);

/**
 * Save RAM sprite backgrounds from VRAM to system RAM.
 * Processes all descriptors plane-by-plane with four Read Map changes total.
 */
void modex_batch_save_bg_ram(
    retro_batch_bg_ram_desc_t __far *descriptors,
    uint16_t count,
    uint16_t screen_stride);

/** Save one aligned rectangular Mode X background into plane-major RAM. */
void modex_save_bg_ram_rect(uint16_t screen_vram,
                            uint8_t __far *scratch_ram,
                            uint16_t row_bytes,
                            uint16_t rows,
                            uint16_t screen_stride);

/** Restore one aligned rectangular Mode X background from plane-major RAM. */
void modex_restore_bg_ram_rect(uint16_t screen_vram,
                               uint8_t __far *scratch_ram,
                               uint16_t row_bytes,
                               uint16_t rows,
                               uint16_t screen_stride);

/** Fill one aligned Mode X rectangle; one write updates all four planes. */
void modex_fill_rect_bytes(uint16_t screen_vram,
                           uint16_t row_bytes,
                           uint16_t rows,
                           uint16_t screen_stride,
                           uint8_t color);

/**
 * Restore then save row-counted VRAM backgrounds in the caller's Write Mode 1
 * session. Screen and scratch use the same stride.
 */
void modex_batch_restore_save_bg_vram_no_mode(
    retro_batch_bg_vram_desc_t __far *restore_descs,
    uint16_t restore_count,
    retro_batch_bg_vram_desc_t __far *save_descs,
    uint16_t save_count,
    uint16_t stride);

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
 * _no_mode variant: identical to modex_batch_restore_save_bg() but does NOT
 * set Write Mode 1 at entry or restore Write Mode 0 at exit.
 *
 * PRE-CONDITION: Write Mode 1 and all planes (0x0F) must already be enabled.
 * Use modex_set_write_mode_1() before calling, modex_restore_write_mode_0() after.
 */
void modex_batch_restore_save_bg_no_mode(retro_batch_bg_desc_t __far *restore_descs,
                                          uint16_t restore_count,
                                          retro_batch_bg_desc_t __far *save_descs,
                                          uint16_t save_count,
                                          uint16_t screen_stride,
                                          uint16_t scratch_stride);

/**
 * Restore and save one contiguous, aligned 80x16 background span.
 *
 * The scratch buffer uses 20 bytes per row. This is the fast path for five
 * horizontally adjacent 16x16 parts; use the descriptor batch when the span
 * is clipped or wraps in VRAM.
 */
void modex_restore_save_bg_80x16(uint16_t restore_screen,
                                  uint16_t restore_scratch,
                                  uint16_t save_screen,
                                  uint16_t save_scratch,
                                  uint16_t screen_stride,
                                  uint16_t scratch_stride);

/** Restore one contiguous, aligned 80x16 background span. */
void modex_restore_bg_80x16(uint16_t screen,
                             uint16_t scratch,
                             uint16_t screen_stride,
                             uint16_t scratch_stride);

/** Save one contiguous, aligned 80x16 background span. */
void modex_save_bg_80x16(uint16_t screen,
                          uint16_t scratch,
                          uint16_t screen_stride,
                          uint16_t scratch_stride);

/**
 * Batch restore/save for COLOR0 precise sprites (5 bytes per row).
 * Uses Write Mode 1 latch copy for all 4 planes at once.
 * STRIDED SCRATCH: Both screen and scratch use the same stride.
 *
 * @param restore_descs   Far pointer to restore descriptors
 * @param restore_count   Number of sprites to restore
 * @param save_descs      Far pointer to save descriptors
 * @param save_count      Number of sprites to save
 * @param stride          Stride for BOTH screen and scratch
 */
void modex_batch_restore_save_bg_latch5_strided(retro_batch_bg_desc_t __far *restore_descs,
                                                 uint16_t restore_count,
                                                 retro_batch_bg_desc_t __far *save_descs,
                                                 uint16_t save_count,
                                                 uint16_t stride);

/**
 * _no_mode variant: identical to modex_batch_restore_save_bg_latch5_strided()
 * but does NOT set Write Mode 1 at entry or restore Write Mode 0 at exit.
 *
 * PRE-CONDITION: Write Mode 1 and all planes (0x0F) must already be enabled.
 */
void modex_batch_restore_save_bg_latch5_no_mode(retro_batch_bg_desc_t __far *restore_descs,
                                                 uint16_t restore_count,
                                                 retro_batch_bg_desc_t __far *save_descs,
                                                 uint16_t save_count,
                                                 uint16_t stride);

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

/** Draw separate masked and opaque lists in one four-plane pass. */
void modex_batch_draw_mixed_all_planes(
    retro_batch_draw_desc_t __far *masked_descriptors,
    uint16_t masked_count,
    retro_batch_draw_opaque_desc_t __far *opaque_descriptors,
    uint16_t opaque_count,
    uint16_t dest_stride,
    uint16_t masked_src_stride,
    uint16_t opaque_src_stride);

/**
 * Descriptor for RAM-based sprite drawing (precise, pixel-perfect).
 * 8 bytes per sprite.
 */
typedef struct {
    uint16_t dest_vram;         /**< Destination VRAM offset */
    uint8_t  x_offset;          /**< Sub-byte X offset (0-3) */
    uint8_t  rows;              /**< Row count: 0 or 16 = full 16 rows, 1-15 = clipped */
    uint8_t __far *src_ram;     /**< Far pointer to RAM sprite data (4 bytes) */
} retro_batch_draw_ram_precise_desc_t;

/**
 * Batch draw COLOR0-transparent sprites from RAM with variable row counts.
 *
 * Handles x_offset 0-3 for pixel-perfect sprite placement.
 * The descriptor's `rows` field controls per-sprite row count:
 *   - rows=0 or rows=16 → draws 16 rows (full sprite)
 *   - rows=1..15 → draws that many rows (clipped sprite)
 *
 * descriptor.src_ram must be PRE-ADJUSTED to skip clip_top rows.
 * Only 4 VGA plane switches total regardless of sprite count.
 *
 * @param descriptors   Far pointer to array of precise RAM draw descriptors
 * @param count         Number of sprites
 * @param dest_stride   Screen stride
 * @param src_stride    Sprite row stride in RAM (typically 16 for 16x16)
 */
void modex_batch_draw_color0_ram_clipped(retro_batch_draw_ram_precise_desc_t __far *descriptors,
                                         uint16_t count,
                                         uint16_t dest_stride,
                                         uint16_t src_stride);

/**
 * 386 variant: Uses 32-bit reads for the aligned fast path (~19% faster).
 * Slow path (clipped/misaligned) falls back to 286 word reads.
 *
 * ONLY CALL ON 386+ CPUs! Will crash on 8086/286.
 * Same parameters and descriptor format as modex_batch_draw_color0_ram_clipped.
 */
void modex_batch_draw_color0_ram_clipped_386(retro_batch_draw_ram_precise_desc_t __far *descriptors,
                                             uint16_t count,
                                             uint16_t dest_stride,
                                             uint16_t src_stride);

/**
 * Draw ALL RAM sprites for a SINGLE plane.
 *
 * Caller must set Map Mask to the target plane BEFORE calling.
 * This function does NOT switch planes or restore Map Mask.
 * Use in a for(plane=0..3) loop with modex_set_plane_read_write().
 *
 * Same descriptor format and semantics as modex_batch_draw_color0_ram_clipped.
 *
 * @param descriptors   Far pointer to array of precise RAM draw descriptors
 * @param count         Number of sprites
 * @param dest_stride   Screen stride
 * @param src_stride    Sprite row stride in RAM (typically 16 for 16x16)
 * @param plane         Target plane (0-3), used for pixel offset dispatch
 */
void modex_batch_draw_ram_one_plane(retro_batch_draw_ram_precise_desc_t __far *descriptors,
                                     uint16_t count,
                                     uint16_t dest_stride,
                                     uint16_t src_stride,
                                     uint16_t plane);

/**
 * Draw opaque plane-major RAM sprites for one already-selected VGA plane.
 * Uses the same descriptor and clipping contract as the COLOR0 worker.
 */
void modex_batch_draw_opaque_ram_one_plane(
    retro_batch_draw_ram_precise_desc_t __far *descriptors,
    uint16_t count,
    uint16_t dest_stride,
    uint16_t src_stride,
    uint16_t plane);

/**
 * Descriptor for RLE sprite drawing.
 * 6 bytes per sprite.
 */
typedef struct {
    uint16_t dest_vram;         /**< Destination VRAM offset */
    uint8_t __far *src_rle;     /**< Far pointer to RLE sprite data */
} retro_batch_draw_rle_desc_t;

/**
 * Descriptor for MASKED sprite drawing (same layout as RLE).
 * 6 bytes per sprite.
 */
typedef struct {
    uint16_t dest_vram;         /**< Destination VRAM offset */
    uint8_t __far *src_masked;  /**< Far pointer to MASKED sprite data (288 bytes) */
} retro_batch_draw_masked_desc_t;

/**
 * Batch draw RLE-encoded sprites from RAM.
 *
 * RLE format per row: [16-bit mask][visible pixels only]
 * - Bit N of mask = 1 means pixel N is visible
 * - Only visible pixels are stored after mask
 *
 * Benefits:
 * - Skips transparent pixels entirely (no VRAM writes)
 * - Variable-length encoding saves memory for sparse sprites
 * - Can batch writes when multiple consecutive pixels visible
 *
 * ALIGNED ONLY: x_offset=0 assumed.
 *
 * @param descriptors   Far pointer to array of RLE draw descriptors
 * @param count         Number of sprites
 * @param dest_stride   Screen stride
 */
void modex_batch_draw_rle_ram(retro_batch_draw_rle_desc_t __far *descriptors,
                               uint16_t count,
                               uint16_t dest_stride);

/**
 * Draw masked sprites from RAM using precomputed plane masks.
 *
 * MASKED FORMAT (288 bytes per sprite):
 *   Bytes 0-31:   16 rows × 2-byte visibility masks
 *   Bytes 32-287: 16 rows × 16 pixels (raw sprite data)
 *
 * Uses jump table dispatch to 16 optimized handlers per plane:
 *   - Pattern 0x0: Skip row entirely (no VRAM access)
 *   - Pattern 0xF: Write all 4 bytes (no transparency tests)
 *   - Other patterns: Minimal per-pixel writes
 *
 * ALIGNED ONLY: x_offset=0 assumed.
 *
 * @param descriptors   Far pointer to array of masked draw descriptors
 * @param count         Number of sprites
 * @param dest_stride   Screen stride
 */
void modex_batch_draw_masked_ram(retro_batch_draw_masked_desc_t __far *descriptors,
                                  uint16_t count,
                                  uint16_t dest_stride);

/**
 * Convert a raw 16×16 sprite to RLE format.
 *
 * Input: 256 bytes (16 rows × 16 pixels)
 * Output: 32-288 bytes depending on transparency
 *
 * @param src       Source sprite data (256 bytes, row-major)
 * @param dst       Destination buffer (must be at least 288 bytes)
 * @param transp    Transparent color index (typically 0)
 * @return          Size of RLE data in bytes
 */
uint16_t sprite_encode_rle(const uint8_t __far *src,
                            uint8_t __far *dst,
                            uint8_t transp);

/**
 * Convert a raw 16×16 sprite to MASKED format.
 *
 * MASKED FORMAT (288 bytes, fixed size):
 *   Bytes 0-31:   16 rows × 2-byte visibility masks
 *   Bytes 32-287: 16 rows × 16 pixels (raw sprite data copied)
 *
 * Unlike RLE, this format has fixed size - better for arrays/allocation.
 *
 * @param src       Source sprite data (256 bytes, row-major)
 * @param dst       Destination buffer (must be exactly 288 bytes)
 * @param transp    Transparent color index (typically 0)
 * @return          Always 288
 */
uint16_t sprite_encode_masked(const uint8_t __far *src,
                               uint8_t __far *dst,
                               uint8_t transp);

/* Watcom pragma aux declarations */
#ifdef __WATCOMC__
#pragma aux modex_batch_draw_all_planes parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_draw_mixed_all_planes parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_draw_color0_ram_clipped parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_draw_color0_ram_clipped_386 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_draw_ram_one_plane parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_draw_opaque_ram_one_plane parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_restore_bg_ram parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_save_bg_ram parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_save_bg_ram_rect parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_restore_bg_ram_rect parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_fill_rect_bytes parm caller [] modify [ax bx cx dx si di es]
#pragma aux modex_batch_draw_rle_ram parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_draw_masked_ram parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_restore_save_bg parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_restore_save_bg_no_mode parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_restore_save_bg_80x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_restore_bg_80x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_save_bg_80x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_restore_save_bg_latch5_strided parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_restore_save_bg_latch5_no_mode parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_restore_save_bg_vram_no_mode parm caller [] modify [ax bx cx dx si di es ds]
#endif

#ifdef __cplusplus
}
#endif

#endif /* RETRO_SPRITE_BATCH_H */
