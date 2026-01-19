/**
 * @file overlay.h
 * @brief Fixed-position overlay system for HUD/text over scrolling backgrounds
 *
 * The overlay system provides a clean abstraction for rendering fixed-position
 * elements (HUD, score, health bar) on top of hardware-scrolled backgrounds.
 *
 * ## Coordinate Systems
 *
 * 1. **Screen coordinates** (0-319, 0-199)
 *    - Fixed position on the physical display
 *    - HUD elements use these: "score at screen position (8, 8)"
 *
 * 2. **World coordinates** (tilemap space)
 *    - Absolute position in the game world
 *    - Player/enemies use these
 *
 * 3. **VRAM coordinates** (hardware)
 *    - Byte offset + bit position in video memory
 *    - Changes with hardware scroll (start_addr, pel_pan)
 *
 * ## The Problem
 *
 * VGA hardware scrolling shifts where "screen position 0" reads from in VRAM.
 * Without compensation, a HUD written at a fixed VRAM address will appear to
 * scroll with the background.
 *
 * ## The Solution
 *
 * This module provides `retro_overlay_screen_to_vram()` which converts fixed
 * screen coordinates to the correct VRAM location, accounting for:
 * - CRTC Start Address (which byte VGA reads first)
 * - Pel Pan (sub-byte horizontal shift 0-7 pixels)
 *
 * Usage:
 * ```c
 * retro_overlay_view_t view;
 * retro_overlay_vram_pos_t pos;
 *
 * // Get current scroll state from tilemap
 * retro_overlay_begin(tilemap, &view);
 *
 * // Convert fixed screen position (8, 136) to VRAM coordinates
 * retro_overlay_screen_to_vram(&view, 8, 136, &pos);
 *
 * // pos.offset = VRAM byte offset to write to
 * // pos.bit_shift = which bit within that byte (0-7)
 * ```
 */

#ifndef RETRO_OVERLAY_H
#define RETRO_OVERLAY_H

#include "retro/base_types.h"
#include "retro/tilemap.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * TYPE DEFINITIONS
 * ========================================================================= */

/**
 * @brief Snapshot of scroll state for overlay rendering
 *
 * Captured once per frame after apply_scroll(), used for all overlay
 * operations that frame. This ensures consistent coordinates even if
 * scroll state changes mid-frame.
 */
typedef struct {
    uint16_t start_addr;   /**< CRTC start address (VRAM byte offset) */
    uint16_t stride;       /**< Bytes per scanline (84 for horizontal mode) */
    uint8_t  pel_pan;      /**< Horizontal pixel shift (0-7) */
    uint8_t  fine_y;       /**< Vertical pixel offset within top tile (0-15) */
} retro_overlay_view_t;

/**
 * @brief VRAM position for a screen coordinate
 *
 * Result of screen-to-VRAM coordinate conversion.
 */
typedef struct {
    uint16_t offset;       /**< VRAM byte offset (add to A000:0000) */
    uint8_t  bit_shift;    /**< Bit position within byte (0-7, 0=leftmost) */
} retro_overlay_vram_pos_t;

/* ============================================================================
 * OVERLAY VIEW MANAGEMENT
 * ========================================================================= */

/**
 * @brief Begin overlay rendering, capturing current scroll state
 *
 * Call this once per frame after retro_tilemap_apply_scroll() to capture
 * the scroll state. Use the returned view for all overlay operations
 * until the next frame.
 *
 * @param tilemap Tilemap handle
 * @param view    Output: overlay view (scroll state snapshot)
 */
void retro_overlay_begin(
    retro_tilemap_t *tilemap,
    retro_overlay_view_t *view
);

/* ============================================================================
 * COORDINATE CONVERSION
 * ========================================================================= */

/**
 * @brief Convert screen coordinates to VRAM position
 *
 * Given a fixed screen position (like HUD at 8,8), returns the VRAM
 * byte offset and bit position needed to write there, accounting for
 * current hardware scroll state.
 *
 * ## How it works
 *
 * The VGA with pel_pan=P reads screen pixel X from:
 *   - Bit (X+P) % 8 of byte start_addr + Y*stride + (X+P)/8
 *
 * To write at a fixed screen position, we must write where VGA will READ:
 *   - adjusted_x = screen_x + pel_pan
 *   - byte_offset = start_addr + screen_y * stride + adjusted_x / 8
 *   - bit_shift = adjusted_x % 8
 *
 * @param view     Overlay view from retro_overlay_begin()
 * @param screen_x Screen X coordinate (0-319)
 * @param screen_y Screen Y coordinate (0-199)
 * @param pos      Output: VRAM position
 */
void retro_overlay_screen_to_vram(
    const retro_overlay_view_t *view,
    int16_t screen_x,
    int16_t screen_y,
    retro_overlay_vram_pos_t *pos
);

/**
 * @brief Get VRAM offset for start of a screen row
 *
 * Convenience function for row-by-row rendering. Returns the VRAM
 * byte offset for the start of the given screen row.
 *
 * @param view     Overlay view from retro_overlay_begin()
 * @param screen_y Screen Y coordinate (0-199)
 * @return VRAM byte offset for start of row
 */
uint16_t retro_overlay_row_offset(
    const retro_overlay_view_t *view,
    int16_t screen_y
);

/* ============================================================================
 * PATTERN DRAWING (Write Mode 3)
 * ========================================================================= */

/**
 * @brief Draw an 8xN bitmap pattern at a screen position using Write Mode 3
 *
 * Draws a 1-bit pattern (like a font glyph or icon) at the specified screen
 * position. Uses VGA Write Mode 3 for transparent rendering - pattern bits
 * that are 1 get the foreground color, bits that are 0 preserve background.
 *
 * Pattern is drawn with proper bit-shifting if screen_x is not byte-aligned.
 *
 * @param view       Overlay view from retro_overlay_begin()
 * @param screen_x   Screen X coordinate (0-319, any alignment)
 * @param screen_y   Screen Y coordinate (0-199)
 * @param pattern    Pointer to pattern data (1 byte per row)
 * @param height     Pattern height in pixels (typically 8 for fonts)
 * @param color      Foreground color (0-15)
 */
void retro_overlay_draw_pattern(
    const retro_overlay_view_t *view,
    int16_t screen_x,
    int16_t screen_y,
    const uint8_t *pattern,
    uint8_t height,
    uint8_t color
);

/**
 * @brief Draw a single character at a screen position
 *
 * Uses the BIOS 8x8 font (if available) or built-in test pattern.
 *
 * @param view       Overlay view from retro_overlay_begin()
 * @param screen_x   Screen X coordinate (0-319)
 * @param screen_y   Screen Y coordinate (0-199)
 * @param ch         Character to draw (ASCII 0-127)
 * @param color      Foreground color (0-15)
 */
void retro_overlay_draw_char(
    const retro_overlay_view_t *view,
    int16_t screen_x,
    int16_t screen_y,
    char ch,
    uint8_t color
);

/**
 * @brief Draw a string at a screen position
 *
 * @param view       Overlay view from retro_overlay_begin()
 * @param screen_x   Screen X coordinate (0-319)
 * @param screen_y   Screen Y coordinate (0-199)
 * @param str        Null-terminated string
 * @param color      Foreground color (0-15)
 */
void retro_overlay_draw_string(
    const retro_overlay_view_t *view,
    int16_t screen_x,
    int16_t screen_y,
    const char *str,
    uint8_t color
);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_OVERLAY_H */
