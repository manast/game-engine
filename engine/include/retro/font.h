/*
 * Retro Game Engine - Font Rendering
 * 
 * Uses VGA Write Mode 3 for ultra-fast text rendering over scrolling backgrounds.
 * 
 * Write Mode 3 Operation:
 *   1. Read destination -> fills latches with background
 *   2. CPU data (font byte) ANDed with Bit Mask -> final mask
 *   3. Where mask=1: Set/Reset color written
 *   4. Where mask=0: Latched background preserved
 * 
 * This means:
 *   - No software masking needed
 *   - All 4 planes written simultaneously  
 *   - Background automatically preserved under transparent pixels
 *   - Perfect for text over scrolling tilemaps
 */

#ifndef RETRO_FONT_H
#define RETRO_FONT_H

#include <stdint.h>

/*
 * Font structure - 8xN bitmap fonts
 * 
 * Font data layout: 256 characters × height bytes per char
 * Each byte = 8 horizontal pixels (MSB = leftmost)
 * 
 * Typical sizes:
 *   8x8:  2KB (256 × 8)
 *   8x14: 3.5KB (256 × 14) - VGA BIOS font
 *   8x16: 4KB (256 × 16)
 */
typedef struct {
    const uint8_t __far *data;  /* Font bitmap data */
    uint8_t char_width;          /* Character width in pixels (always 8 for now) */
    uint8_t char_height;         /* Character height in pixels (8, 14, or 16) */
    uint8_t first_char;          /* First character code in font */
    uint8_t last_char;           /* Last character code in font */
} retro_font_t;

/*
 * Text rendering state
 */
typedef struct {
    const retro_font_t *font;    /* Current font */
    uint8_t fg_color;            /* Foreground color (0-15) */
    uint8_t bg_color;            /* Background color (0-15, or 0xFF for transparent) */
    uint16_t stride;             /* Screen stride in bytes */
} retro_text_state_t;

/*
 * Initialize text rendering state
 * 
 * @param state   Text state to initialize
 * @param font    Font to use
 * @param stride  Screen stride (40 for standard, 84 for horizontal scroll, etc.)
 */
void retro_text_init(retro_text_state_t *state, 
                     const retro_font_t *font,
                     uint16_t stride);

/*
 * Set text colors
 * 
 * @param state    Text state
 * @param fg       Foreground color (0-15)
 * @param bg       Background color (0-15), or RETRO_TEXT_TRANSPARENT (0xFF)
 */
#define RETRO_TEXT_TRANSPARENT 0xFF

void retro_text_set_color(retro_text_state_t *state, 
                          uint8_t fg, 
                          uint8_t bg);

/*
 * Draw a single character (Write Mode 3, transparent background)
 * 
 * Uses Write Mode 3 for maximum speed:
 *   - Reads destination to latch background
 *   - Font byte directly controls which pixels get foreground color
 *   - Background preserved where font bit = 0
 * 
 * @param state       Text state with font and colors
 * @param dest_offset VRAM offset for top-left of character
 * @param ch          Character to draw
 */
void retro_text_draw_char(const retro_text_state_t *state,
                          uint16_t dest_offset,
                          char ch);

/*
 * Draw a single character with opaque background (Write Mode 0)
 * 
 * Draws both foreground AND background colors.
 * Slightly slower than transparent but useful for UI elements.
 * 
 * @param state       Text state with font and colors
 * @param dest_offset VRAM offset for top-left of character
 * @param ch          Character to draw
 */
void retro_text_draw_char_opaque(const retro_text_state_t *state,
                                  uint16_t dest_offset,
                                  char ch);

/*
 * Draw a string (transparent background)
 * 
 * @param state       Text state with font and colors
 * @param dest_offset VRAM offset for start of string
 * @param str         Null-terminated string
 */
void retro_text_draw_string(const retro_text_state_t *state,
                            uint16_t dest_offset,
                            const char *str);

/*
 * Draw a string with opaque background
 * 
 * @param state       Text state with font and colors
 * @param dest_offset VRAM offset for start of string
 * @param str         Null-terminated string
 */
void retro_text_draw_string_opaque(const retro_text_state_t *state,
                                    uint16_t dest_offset,
                                    const char *str);

/*
 * Draw byte-aligned opaque text in 256-color Mode X.
 * dest_offset must start on a four-pixel boundary. Each 8-pixel character
 * occupies two consecutive VRAM byte columns.
 */
void retro_text_draw_char_modex_opaque(const retro_text_state_t *state,
                                        uint16_t dest_offset,
                                        char ch);

void retro_text_draw_string_modex_opaque(const retro_text_state_t *state,
                                          uint16_t dest_offset,
                                          const char *str);

/*
 * Draw compact 4x6 opaque text in 256-color Mode X.
 * The prepacked font supports ASCII 32-90 and folds lowercase to uppercase.
 * dest_offset must start on a four-pixel boundary.
 */
void retro_text_draw_string_modex_4x6_opaque(uint16_t dest_offset,
                                             const char *str,
                                             uint8_t fg_color,
                                             uint8_t bg_color,
                                             uint16_t stride);

/* Return one four-pixel row from the compact font, or zero past row five. */
uint8_t retro_font_4x6_row(char ch, uint8_t row);

/* Draw BIOS 8x8 glyph foreground pixels without changing the background. */
void retro_text_draw_string_modex_8x8_transparent(uint16_t dest_offset,
                                                  const char *str,
                                                  uint8_t fg_color,
                                                  uint16_t stride);

/*
 * Draw a 3x5 glyph in each four-pixel Mode X cell, leaving one pixel of
 * inter-character spacing. Intended for dense HUD labels and counters.
 */
void retro_text_draw_string_modex_3x5_opaque(uint16_t dest_offset,
                                             const char *str,
                                             uint8_t fg_color,
                                             uint8_t bg_color,
                                             uint16_t stride);

/* =========================================================================
 * ASM Blitter Functions (called by above, can also be used directly)
 * ========================================================================= */

#ifdef __WATCOMC__
#pragma aux retro_font_blit_char_wm3 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_font_blit_char_opaque parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_font_blit_string_wm3 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_font_blit_string_wm3_vram parm caller [] modify [ax bx cx dx si di es ds]
#endif

/*
 * Fast character blit - Write Mode 3 (transparent)
 * 
 * @param dest_offset  VRAM destination offset
 * @param font_data    Far pointer to character bitmap (height bytes)
 * @param height       Character height (8, 14, or 16)
 * @param fg_color     Foreground color (0-15)
 * @param stride       Screen stride
 */
void retro_font_blit_char_wm3(uint16_t dest_offset,
                              const uint8_t __far *font_data,
                              uint8_t height,
                              uint8_t fg_color,
                              uint16_t stride);

/*
 * Fast character blit - Write Mode 0 (opaque)
 * 
 * @param dest_offset  VRAM destination offset
 * @param font_data    Far pointer to character bitmap
 * @param height       Character height
 * @param fg_color     Foreground color (0-15)
 * @param bg_color     Background color (0-15)
 * @param stride       Screen stride
 */
void retro_font_blit_char_opaque(uint16_t dest_offset,
                                  const uint8_t __far *font_data,
                                  uint8_t height,
                                  uint8_t fg_color,
                                  uint8_t bg_color,
                                  uint16_t stride);

/*
 * Fast string blit - Write Mode 3 (transparent) with sub-byte alignment
 * 
 * Optimized for strings: VGA setup done once for entire string.
 * Supports sub-byte alignment via bit_shift for pel_pan scrolling.
 * 
 * @param dest_offset  VRAM destination offset
 * @param str          Far pointer to null-terminated string
 * @param font_base    Far pointer to font data (256 chars × height bytes)
 * @param height       Character height (8, 14, or 16)
 * @param fg_color     Foreground color (0-15)
 * @param stride       Screen stride
 * @param bit_shift    Sub-byte alignment (0-7), 0 for byte-aligned
 */
void retro_font_blit_string_wm3(uint16_t dest_offset,
                                const char __far *str,
                                const uint8_t __far *font_base,
                                uint8_t height,
                                uint8_t fg_color,
                                uint16_t stride,
                                uint8_t bit_shift);

/*
 * Fast string blit - Write Mode 3 (transparent) - VRAM font cache version
 * 
 * Same as retro_font_blit_string_wm3 but reads font data from VRAM cache
 * instead of RAM. This is faster because DS=ES=A000h (no segment switching).
 * 
 * Font data must be pre-uploaded to VRAM using retro_font_upload_to_vram().
 * 
 * @param dest_offset     VRAM destination offset
 * @param str             Far pointer to null-terminated string
 * @param font_vram_offset VRAM offset where font data is cached
 * @param height          Character height (8, 14, or 16)
 * @param fg_color        Foreground color (0-15)
 * @param stride          Screen stride
 * @param bit_shift       Sub-byte alignment (0-7), 0 for byte-aligned
 */
void retro_font_blit_string_wm3_vram(uint16_t dest_offset,
                                     const char __far *str,
                                     uint16_t font_vram_offset,
                                     uint8_t height,
                                     uint8_t fg_color,
                                     uint16_t stride,
                                     uint8_t bit_shift);

/*
 * Upload font data to VRAM cache for fast VRAM→VRAM blitting.
 * 
 * @param font_data       Far pointer to font data (num_chars × height bytes)
 * @param num_chars       Number of characters (128 or 256)
 * @param height          Character height (8, 14, or 16)
 * @param vram_offset     VRAM destination offset
 * @return                Size in bytes uploaded (num_chars × height)
 */
uint16_t retro_font_upload_to_vram(const uint8_t __far *font_data,
                                   uint16_t num_chars,
                                   uint8_t height,
                                   uint16_t vram_offset);

/* =========================================================================
 * Built-in Fonts
 * ========================================================================= */

/*
 * Get the VGA BIOS 8x8 font (from ROM at F000:FA6E)
 * 128 characters (0x00-0x7F), 8 pixels tall
 */
const retro_font_t *retro_font_get_bios_8x8(void);

/*
 * Get the VGA BIOS 8x14 font (via INT 10h, AX=1130h, BH=02h)
 * 256 characters, 14 pixels tall
 */
const retro_font_t *retro_font_get_bios_8x14(void);

/*
 * Get the VGA BIOS 8x16 font (via INT 10h, AX=1130h, BH=06h)
 * 256 characters, 16 pixels tall
 */
const retro_font_t *retro_font_get_bios_8x16(void);

#endif /* RETRO_FONT_H */
