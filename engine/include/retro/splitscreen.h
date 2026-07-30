/*
 * splitscreen.h - VGA hardware split screen for HUD / parallax
 *
 * Uses the VGA Line Compare register to split the display into two
 * independent regions:
 *
 *   Top region (scanlines 0 to split_line-1):
 *     Displays from CRTC Start Address (scrollable game area)
 *
 *   Bottom region (scanlines split_line to V_DISPLAY_END):
 *     Always displays from VRAM offset 0 (fixed HUD / status bar)
 *
 * The bottom region is immune to Start Address and Pel Panning changes,
 * making it ideal for a fixed HUD that never scrolls.
 *
 * VRAM Layout (example: stride 256, 24-pixel HUD):
 *
 *   Offset 0x0000: HUD area (24 rows x stride)   <-- always visible below split
 *   Offset 0x1800: Scroll buffer (232 rows x 256) <-- scrolled via Start Address
 *
 * Key properties:
 *   - HUD is rendered ONCE and stays stable (no flicker, no per-frame redraw)
 *   - Page flipping affects only the top region; HUD shows same data on both pages
 *   - Pel Panning resets at the split line (HUD always pixel-aligned)
 *   - Zero CPU overhead during display (pure hardware feature)
 *
 * Usage:
 *   1. Call retro_splitscreen_set() after entering Mode X
 *   2. Configure tilemap/pageflip with reduced buffer_rows and vram_row_offset
 *   3. Render HUD at VRAM offset 0 (rows 0 to HUD_HEIGHT-1)
 *   4. The game area renders normally above the split line
 *
 * Integration with page flipping:
 *   - Set pageflip buffer_rows = 256 - HUD_HEIGHT
 *   - Set pageflip/tilemap vram_row_offset = HUD_HEIGHT
 *   - The scroll buffer occupies VRAM rows HUD_HEIGHT to 255
 *   - With stride 256: (HUD_HEIGHT + buffer_rows) * 256 = 64KB (exact wrap)
 */

#ifndef RETRO_SPLITSCREEN_H
#define RETRO_SPLITSCREEN_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Set the VGA split screen at a given pixel row.
 *
 * Everything below pixel_row displays from VRAM offset 0 (the HUD).
 * Everything above pixel_row displays from the CRTC Start Address (scrollable).
 *
 * Pel Panning is automatically reset at the split line so the HUD
 * is always pixel-aligned regardless of horizontal scroll position.
 *
 * @param pixel_row  The first pixel row of the HUD area (0-199 for 200-line mode).
 *                   The game area is pixel_row lines tall.
 *                   Example: pixel_row=176 gives 176-line game + 24-line HUD.
 *
 * @param double_scan  Set to 1 for 200-line modes (Mode 13h/X with double-scan),
 *                     0 for 240-line or non-doubled modes.
 */
void retro_splitscreen_set(uint16_t pixel_row, uint8_t double_scan);

/*
 * Disable the split screen (set Line Compare above visible area).
 * Restores full-screen scrolling with no HUD.
 */
void retro_splitscreen_disable(void);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_SPLITSCREEN_H */
