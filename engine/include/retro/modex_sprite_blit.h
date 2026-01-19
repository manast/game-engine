/*
 * Mode X Sprite Blitter API
 * 
 * Ultra-fast masked sprite rendering for Mode X (320x200x256).
 * 
 * ============================================================================
 * PLANE 0 SPRITE CACHE ARCHITECTURE
 * ============================================================================
 *
 * Sprites are stored in VRAM PLANE 0 ONLY, providing 4x cache capacity.
 * 
 * WHY THIS WORKS:
 * - VGA has independent read/write plane controls
 * - Map Mask (3C4h/02h): Selects which planes receive CPU WRITES (bitmask)
 * - Read Map (3CEh/04h): Selects which single plane CPU READS from (0-3)
 * - You can read from plane 0 while writing to plane 2!
 *
 * HOW THE BLITTER USES THIS:
 * - Sprite data is stored SEQUENTIALLY in plane 0: [mask][p0][p1][p2][p3]
 * - p0-p3 are the color values for each destination plane
 * - Blitter sets Read Map = 0 once at start
 * - For each destination plane (0-3):
 *     - Set Map Mask to target plane
 *     - Read pixel value from plane 0 at offset 1/2/3/4
 *     - Write to screen (goes to target plane)
 *
 * RESULT: 4x more sprites fit in same address space!
 * See docs/SPRITE_CACHE_ARCHITECTURE.md for full explanation.
 * 
 * ============================================================================
 * TWO RENDERING MODES
 * ============================================================================
 *
 * 1. ALIGNED MODE (X % 4 == 0) - Fastest, uses Write Mode 1 latch copy
 *    - modex_sprite_blit_aligned()   - Ultra-fast sprite blit
 *    - modex_latch_save_4x16()       - Background save (all planes at once!)
 *    - modex_latch_restore_4x16()    - Background restore (all planes at once!)
 *    - modex_set_write_mode_1()      - Setup for batch latch operations
 *    - modex_restore_write_mode_0()  - Teardown after batch operations
 * 
 * 2. PRECISE MODE (any X) - Pixel-perfect positioning, per-plane processing
 *    - modex_sprite_blit_plane()     - Single-plane sprite blit
 *    - modex_save_bg_plane()         - Single-plane background save
 *    - modex_restore_bg_plane()      - Single-plane background restore
 *    - modex_set_plane_read_write()  - Setup for specific plane
 *    - modex_restore_all_planes()    - Enable all planes after processing
 *
 * PERFORMANCE COMPARISON:
 *   Aligned mode: ~1200 cycles/sprite (latch copy + unrolled blit)
 *   Precise mode: ~3100 cycles/sprite (per-plane processing)
 *
 * USE ALIGNED MODE FOR: Bullets, particles, enemies, pickups
 * USE PRECISE MODE FOR: Player ship, smooth-moving objects
 *
 * See docs/MODEX_SPRITE_BLITTING.md for detailed documentation.
 * See docs/SPRITE_CACHE_ARCHITECTURE.md for plane 0 storage explanation.
 *
 * Implementation: engine/asm/modex/sprite_blit.asm
 */
#ifndef RETRO_MODEX_SPRITE_BLIT_H
#define RETRO_MODEX_SPRITE_BLIT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * SPRITE FORMAT: Interleaved Mask (320 bytes per 16x16 sprite)
 * ============================================================================
 * 
 * Format: For each row (0-15), for each column (0-3):
 *   [mask][plane0][plane1][plane2][plane3] = 5 bytes
 * 
 * mask byte: bit N = 1 means pixel for plane N is opaque
 * plane bytes: actual pixel color values (0-255) for DESTINATION planes
 * 
 * Total: 16 rows × 4 columns × 5 bytes = 320 bytes
 * 
 * IMPORTANT: The plane0-plane3 bytes are stored SEQUENTIALLY in VRAM plane 0!
 * They are NOT stored in separate VGA planes. This is the key insight that
 * enables 4x cache capacity. The blitter reads all bytes from plane 0 and
 * writes them to the appropriate destination planes.
 * 
 * Memory layout in VRAM plane 0:
 *   Address 0xB000: mask, p0, p1, p2, p3, mask, p0, p1, p2, p3, ...
 *                   └── col 0 ────────┘  └── col 1 ────────┘
 * 
 * Blitter operation:
 *   1. Set Read Map = 0 (read all bytes from plane 0)
 *   2. For destination plane N:
 *      - Set Map Mask = (1 << N)  
 *      - Read from offset N+1 (p0=1, p1=2, p2=3, p3=4)
 *      - Write to screen (goes to plane N)
 * 
 * This format enables:
 * - Fast transparency detection (one mask byte tests 4 pixels)
 * - Direct pixel writes (no bit unpacking)
 * - Works with any X alignment via bit rotation
 * - 4x sprite cache capacity (planes 1-3 unused in cache area)
 */
#define MODEX_SPRITE_SIZE_16x16    320

/* ============================================================================
 * SPRITE UPLOAD - Convert raw sprite to VRAM cache
 * ============================================================================ */

/*
 * Upload a 16x16 sprite to VRAM cache in interleaved mask format.
 * 
 * Converts from linear [row][column] format to Mode X interleaved format
 * and stores in PLANE 0 ONLY for maximum cache efficiency.
 * 
 * @param vram_addr     VRAM offset where sprite will be stored (320 bytes)
 * @param sprite        Raw sprite data [16][16] (256 bytes)
 * @param transparent   Color index to treat as transparent (usually 0)
 */
void modex_upload_sprite_16x16(uint16_t vram_addr, 
                                const uint8_t sprite[16][16],
                                uint8_t transparent);

/*
 * Upload a 16x16 sprite with STRIDED row storage for VERTICAL SCROLL MODE.
 * 
 * For wide stride vertical scrollers, sprite data must be stored with each
 * row at stride intervals to prevent bleeding into visible scanlines.
 * 
 * VRAM layout: Row N stored at vram_addr + N * stride
 * Each row is 20 bytes: 4 columns × 5 bytes [mask][p0][p1][p2][p3]
 * 
 * @param vram_addr     VRAM offset where sprite row 0 starts (in cache region)
 * @param sprite        Raw sprite data [16][16] (256 bytes)
 * @param transparent   Color index to treat as transparent (usually 0)
 * @param stride        Screen stride (e.g., 256 for wide stride mode)
 */
void modex_upload_sprite_16x16_strided(uint16_t vram_addr, 
                                        const uint8_t sprite[16][16],
                                        uint8_t transparent,
                                        uint16_t stride);

/* ============================================================================
 * SPRITE FORMAT: Compiled (variable size, sparse sprites)
 * ============================================================================
 * 
 * Compiled sprites skip transparent pixels entirely, encoding only opaque
 * pixels as drawing commands. Ideal for sprites with lots of transparency.
 * 
 * Format:
 *   word: height (pixels)
 *   For each row:
 *     Commands until 0x00:
 *       byte: (plane_mask << 4) | column_offset
 *       byte: pixel value
 *     byte: 0x00 (end of row)
 * 
 * Use modex_compile_sprite() to convert from raw format.
 */

/* ============================================================================
 * PRAGMA AUX DECLARATIONS (Watcom C stack calling convention)
 * ============================================================================ */

/* General blitters */
#pragma aux modex_blit_sprite_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_sprite_fast parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_sprite_compiled parm caller [] modify [ax bx cx dx si di es ds]

/* Aligned mode (fast path) */
#pragma aux modex_sprite_blit_aligned parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_sprite_blit_aligned_mirror parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_set_write_mode_1 parm caller [] modify [ax dx]
#pragma aux modex_restore_write_mode_0 parm caller [] modify [ax dx]
#pragma aux modex_latch_save_4x16 parm caller [] modify [ax bx si di es ds]
#pragma aux modex_latch_restore_4x16 parm caller [] modify [ax bx si di es ds]

/* Precise mode (per-plane) */
#pragma aux modex_set_plane_read_write parm caller [] modify [ax cx dx]
#pragma aux modex_restore_all_planes parm caller [] modify [ax dx]
#pragma aux modex_save_bg_plane parm caller [] modify [ax bx si di es ds]
#pragma aux modex_restore_bg_plane parm caller [] modify [ax bx si di es ds]
#pragma aux modex_sprite_blit_plane parm caller [] modify [ax bx cx dx si di es ds]

/* Full background save/restore (self-contained, includes mode setup) */
#pragma aux modex_save_bg_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_restore_bg_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_save_bg_aligned parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_restore_bg_aligned parm caller [] modify [ax bx cx dx si di es ds]

/* Strided functions for VERTICAL SCROLL MODE (wide stride interleaved cache) */
#pragma aux modex_sprite_blit_aligned_strided parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_sprite_blit_aligned_mirror_strided parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_save_bg_aligned_strided parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_restore_bg_aligned_strided parm caller [] modify [ax bx cx dx si di es ds]

/* ============================================================================
 * ALIGNED MODE - FAST PATH (X % 4 == 0)
 * 
 * Use Write Mode 1 latch copy for background save/restore.
 * All 4 planes copied simultaneously - 4x faster than per-plane!
 * ============================================================================ */

/*
 * Set VGA to Write Mode 1 for batch latch copy operations.
 * Call ONCE before processing multiple sprites.
 * 
 * CRITICAL: Preserves bit 6 for 256-color Mode X compatibility.
 */
void modex_set_write_mode_1(void);

/*
 * Restore VGA to Write Mode 0 after batch latch copy operations.
 * Call ONCE after processing multiple sprites.
 * 
 * CRITICAL: Preserves bit 6 for 256-color Mode X compatibility.
 */
void modex_restore_write_mode_0(void);

/*
 * Save 16x16 background using Write Mode 1 latch copy.
 * REQUIREMENT: Must be called between set_write_mode_1/restore_write_mode_0.
 * REQUIREMENT: Screen address must be 4-pixel aligned (x % 4 == 0).
 * 
 * @param screen    VRAM offset of screen location (must be aligned)
 * @param scratch   VRAM offset of scratch buffer (64 bytes needed)
 * @param stride    Screen stride (bytes per scanline)
 */
void modex_latch_save_4x16(uint16_t screen, uint16_t scratch, uint16_t stride);

/*
 * Restore 16x16 background using Write Mode 1 latch copy.
 * REQUIREMENT: Must be called between set_write_mode_1/restore_write_mode_0.
 * REQUIREMENT: Screen address must be 4-pixel aligned (x % 4 == 0).
 * 
 * @param screen    VRAM offset of screen location (must be aligned)
 * @param scratch   VRAM offset of scratch buffer (previously saved)
 * @param stride    Screen stride (bytes per scanline)
 */
void modex_latch_restore_4x16(uint16_t screen, uint16_t scratch, uint16_t stride);

/*
 * Ultra-fast sprite blit for 4-pixel aligned positions.
 * Fully unrolled, all constants computed at assembly time.
 * 
 * @param dest      VRAM offset of destination (must be aligned)
 * @param src       VRAM offset of sprite data (320-byte format)
 * @param stride    Screen stride
 * 
 * Performance: ~800 cycles (fully unrolled, immediate offsets)
 * Use when: Sprite X position is a multiple of 4
 */
void modex_sprite_blit_aligned(uint16_t dest, uint16_t src, uint16_t stride);

/*
 * Horizontally MIRRORED sprite blit for 4-pixel aligned positions.
 * Same parameters and performance as modex_sprite_blit_aligned, but the
 * sprite is drawn horizontally flipped (for left-facing characters).
 * 
 * This allows storing only one direction (e.g., right-facing) and
 * rendering the opposite direction via mirroring, saving 50% VRAM
 * for character animations.
 * 
 * @param dest      VRAM offset of destination (must be aligned)
 * @param src       VRAM offset of sprite data (320-byte format)
 * @param stride    Screen stride
 * 
 * Performance: Same as modex_sprite_blit_aligned (~800 cycles)
 * Use when: Sprite X position is a multiple of 4 AND sprite faces opposite direction
 */
void modex_sprite_blit_aligned_mirror(uint16_t dest, uint16_t src, uint16_t stride);

/*
 * Save 16x16 background - SELF-CONTAINED (sets up Write Mode 1 internally).
 * Use for single-sprite operations where batch mode isn't needed.
 * 
 * @param screen    VRAM offset of screen location (must be 4-pixel aligned)
 * @param scratch   VRAM offset of scratch buffer (64 bytes needed)
 * @param stride    Screen stride (bytes per scanline)
 */
void modex_save_bg_aligned(uint16_t screen, uint16_t scratch, uint16_t stride);

/*
 * Restore 16x16 background - SELF-CONTAINED (sets up Write Mode 1 internally).
 * Use for single-sprite operations where batch mode isn't needed.
 * 
 * @param screen    VRAM offset of screen location (must be 4-pixel aligned)
 * @param scratch   VRAM offset of scratch buffer (previously saved)
 * @param stride    Screen stride (bytes per scanline)
 */
void modex_restore_bg_aligned(uint16_t screen, uint16_t scratch, uint16_t stride);

/* ============================================================================
 * STRIDED FUNCTIONS FOR VERTICAL SCROLL MODE
 * 
 * For wide stride vertical scrollers (e.g., stride 256), sprite and scratch
 * data must be stored with each row at stride intervals to stay within the
 * cache region (bytes 96-255) of each scanline.
 * 
 * These functions accept separate strides for screen and cache areas.
 * For interleaved cache, both are the same (e.g., 256).
 * ============================================================================ */

/*
 * Sprite blit for STRIDED sprite storage (vertical scroll mode).
 * Source sprite rows are at src_stride intervals, not contiguous 20-byte rows.
 * 
 * @param dest          VRAM offset of screen destination
 * @param src           VRAM offset of sprite in cache (strided storage)
 * @param dest_stride   Screen stride (e.g., 256)
 * @param src_stride    Sprite row spacing in cache (usually same as dest_stride)
 */
void modex_sprite_blit_aligned_strided(uint16_t dest, uint16_t src, 
                                        uint16_t dest_stride, uint16_t src_stride);

/*
 * MIRRORED sprite blit for STRIDED storage (vertical scroll mode).
 * Combines horizontal mirroring with strided source storage.
 * Use for left-facing sprites when only right-facing is stored.
 * 
 * @param dest          VRAM offset of screen destination
 * @param src           VRAM offset of sprite in cache (strided storage)
 * @param dest_stride   Screen stride (e.g., 256)
 * @param src_stride    Sprite row spacing in cache (usually same as dest_stride)
 * 
 * Performance: Same as modex_sprite_blit_aligned_strided
 * Use when: Sprite stored as right-facing but needs to render left-facing
 */
void modex_sprite_blit_aligned_mirror_strided(uint16_t dest, uint16_t src,
                                               uint16_t dest_stride, uint16_t src_stride);

/*
 * Save 16x16 background with STRIDED scratch storage (vertical scroll mode).
 * Scratch rows stored at scratch_stride intervals to stay in cache region.
 * 
 * @param screen         VRAM offset of screen location
 * @param scratch        VRAM offset of scratch buffer (strided storage)
 * @param screen_stride  Screen stride (e.g., 256)
 * @param scratch_stride Scratch row spacing (usually same as screen_stride)
 */
void modex_save_bg_aligned_strided(uint16_t screen, uint16_t scratch,
                                    uint16_t screen_stride, uint16_t scratch_stride);

/*
 * Restore 16x16 background from STRIDED scratch storage (vertical scroll mode).
 * 
 * @param screen         VRAM offset of screen location
 * @param scratch        VRAM offset of scratch buffer (strided storage)
 * @param screen_stride  Screen stride (e.g., 256)
 * @param scratch_stride Scratch row spacing (usually same as screen_stride)
 */
void modex_restore_bg_aligned_strided(uint16_t screen, uint16_t scratch,
                                       uint16_t screen_stride, uint16_t scratch_stride);

/* ============================================================================
 * PRECISE MODE - ANY X POSITION
 * 
 * Per-plane processing for pixel-perfect sprite positioning.
 * Use when smooth sub-pixel movement is required.
 * ============================================================================ */

/*
 * Set both read and write operations to a specific plane.
 * Call this ONCE, then process ALL sprites for this plane.
 * 
 * @param plane     Plane number (0-3)
 */
void modex_set_plane_read_write(uint16_t plane);

/*
 * Restore Map Mask to all planes (0x0F).
 * Call after processing all planes.
 */
void modex_restore_all_planes(void);

/*
 * Save background for ONE plane.
 * REQUIREMENT: Plane must be set via modex_set_plane_read_write() first.
 * 
 * @param screen    VRAM offset of screen location
 * @param scratch   VRAM offset of scratch buffer (80 bytes needed per plane)
 * @param stride    Screen stride
 */
void modex_save_bg_plane(uint16_t screen, uint16_t scratch, uint16_t stride);

/*
 * Restore background for ONE plane.
 * REQUIREMENT: Plane must be set via modex_set_plane_read_write() first.
 * 
 * @param screen    VRAM offset of screen location
 * @param scratch   VRAM offset of scratch buffer
 * @param stride    Screen stride
 */
void modex_restore_bg_plane(uint16_t screen, uint16_t scratch, uint16_t stride);

/*
 * Blit sprite for ONE plane with arbitrary X offset.
 * REQUIREMENT: Plane must be set via modex_set_plane_read_write() first.
 * 
 * @param dest      VRAM offset of destination
 * @param src       VRAM offset of sprite data (320-byte format)
 * @param stride    Screen stride
 * @param x_offset  Sub-pixel X offset (0-3)
 * @param plane     Plane being processed (0-3)
 */
void modex_sprite_blit_plane(uint16_t dest, uint16_t src, uint16_t stride,
                              uint16_t x_offset, uint16_t plane);

/* ============================================================================
 * GENERAL-PURPOSE BLITTERS
 * ============================================================================ */

/*
 * General-purpose 16x16 masked sprite blit.
 * Handles any X alignment (0-3 sub-pixel offset).
 * 
 * @param dest      VRAM offset of destination (top-left corner, byte-aligned)
 * @param src       VRAM offset of sprite data in cache (320-byte format)
 * @param stride    Destination stride (e.g., 168 for mirrored scroll buffer)
 * @param x_offset  Sub-pixel X offset (0-3), handles non-aligned positions
 * 
 * Performance: ~3000 cycles worst case (all pixels opaque)
 * Use when: Sprites can be at any X position
 */
void modex_blit_sprite_16x16(uint16_t dest, uint16_t src,
                              uint16_t stride, uint16_t x_offset);

/*
 * Ultra-fast 16x16 masked sprite blit for ALIGNED sprites only.
 * Assumes x_offset = 0 (sprite X is multiple of 4).
 * 
 * Optimizations:
 * - Processes plane-by-plane (4 register switches vs 64)
 * - Fully unrolled inner loops
 * - No rotation calculations
 * 
 * @param dest      VRAM offset of destination
 * @param src       VRAM offset of sprite data (320-byte format)
 * @param stride    Destination stride
 * 
 * Performance: ~1500 cycles worst case
 * Use when: Sprites are constrained to 4-pixel grid
 */
void modex_blit_sprite_fast(uint16_t dest, uint16_t src, uint16_t stride);

/*
 * Compiled sprite blit for maximum speed with sparse sprites.
 * 
 * @param dest      VRAM offset of destination
 * @param sprite    Far pointer to compiled sprite data
 * @param stride    Destination stride
 * 
 * Performance: O(opaque_pixels), best for sparse sprites
 * Use when: Sprites have >50% transparency
 */
void modex_blit_sprite_compiled(uint16_t dest, const uint8_t __far *sprite,
                                 uint16_t stride);

/* ============================================================================
 * SPRITE CONVERSION UTILITIES (C implementation)
 * ============================================================================ */

/*
 * Convert linear pixel data to interleaved mask format.
 * 
 * @param dest          Output buffer (320 bytes for 16x16)
 * @param src           Source pixels (16x16 = 256 bytes, row-major)
 * @param width         Sprite width (must be 16)
 * @param height        Sprite height (must be 16)
 * @param transparent   Transparent color index (usually 0)
 * 
 * Source format: Linear, 1 byte per pixel, row by row
 * Example: src[0] = pixel(0,0), src[1] = pixel(1,0), ..., src[16] = pixel(0,1)
 */
void modex_convert_sprite_16x16(uint8_t *dest, const uint8_t *src,
                                 uint8_t width, uint8_t height,
                                 uint8_t transparent);

/* ============================================================================
 * CONSTANTS
 * ============================================================================ */

/* Standard sprite cache location (after scroll buffer at stride 168) */
#define MODEX_SPRITE_CACHE_BASE     0xB000

/* Maximum sprites that fit in cache (20KB / 320 bytes) */
#define MODEX_MAX_CACHED_SPRITES    64

/* Background scratch area for sprite restore */
#define MODEX_SCRATCH_BASE          0x8340
#define MODEX_SCRATCH_SIZE          0x2CC0  /* ~11KB */

/* Background save slot sizes for 16x16 sprite */
#define MODEX_BG_SAVE_ALIGNED       64      /* 4 bytes × 16 rows (aligned mode) */
#define MODEX_BG_SAVE_PRECISE       80      /* 5 bytes × 16 rows per plane (precise mode) */

/* Maximum scratch slots available */
#define MODEX_MAX_ALIGNED_SLOTS     (MODEX_SCRATCH_SIZE / MODEX_BG_SAVE_ALIGNED)   /* ~179 */
#define MODEX_MAX_PRECISE_SLOTS     (MODEX_SCRATCH_SIZE / MODEX_BG_SAVE_PRECISE)   /* ~143 */

/* ============================================================================
 * HELPER MACROS
 * ============================================================================ */

/*
 * Calculate VRAM offset for a screen position.
 * @param x      X coordinate (pixels)
 * @param y      Y coordinate (pixels)
 * @param stride Screen stride (bytes per scanline)
 */
#define MODEX_SCREEN_OFFSET(x, y, stride)  ((uint16_t)((y) * (stride) + ((x) >> 2)))

/*
 * Calculate X offset (sub-pixel position within byte).
 * @param x      X coordinate (pixels)
 * @return       0-3 sub-pixel offset
 */
#define MODEX_X_OFFSET(x)                  ((x) & 3)

/*
 * Check if X coordinate is 4-pixel aligned.
 * @param x      X coordinate (pixels)
 * @return       Non-zero if aligned, 0 if not
 */
#define MODEX_IS_ALIGNED(x)                (((x) & 3) == 0)

/*
 * Calculate scratch buffer offset for a sprite slot.
 * @param slot   Sprite slot number
 * @param mode   0 = aligned (64 bytes), 1 = precise (80 bytes)
 */
#define MODEX_SCRATCH_OFFSET(slot, mode)   \
    (MODEX_SCRATCH_BASE + (slot) * ((mode) ? MODEX_BG_SAVE_PRECISE : MODEX_BG_SAVE_ALIGNED))

#ifdef __cplusplus
}
#endif

#endif /* RETRO_MODEX_SPRITE_BLIT_H */
