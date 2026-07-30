/*
 * Retro Game Engine - Font Rendering Implementation
 * 
 * High-level font API wrapping the fast ASM blitters.
 * Uses VGA Write Mode 3 for transparent text over scrolling backgrounds.
 */

#include "retro/font.h"
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>

/* ASM function declarations */
extern void retro_font_blit_char_wm3(uint16_t dest_offset,
                                      const uint8_t __far *font_data,
                                      uint8_t height,
                                      uint8_t fg_color,
                                      uint16_t stride);

extern void retro_font_blit_char_opaque(uint16_t dest_offset,
                                         const uint8_t __far *font_data,
                                         uint8_t height,
                                         uint8_t fg_color,
                                         uint8_t bg_color,
                                         uint16_t stride);

extern void retro_font_blit_string_wm3(uint16_t dest_offset,
                                        const char __far *str,
                                        const uint8_t __far *font_base,
                                        uint8_t height,
                                        uint8_t fg_color,
                                        uint16_t stride,
                                        uint8_t bit_shift);

extern void retro_font_blit_string_wm3_vram(uint16_t dest_offset,
                                             const char __far *str,
                                             uint16_t font_vram_offset,
                                             uint8_t height,
                                             uint8_t fg_color,
                                             uint16_t stride,
                                             uint8_t bit_shift);

/* =========================================================================
 * BIOS Font Pointers
 * ========================================================================= */

/* 
 * VGA BIOS 8x8 font is at F000:FA6E in ROM 
 * Contains 128 characters (0x00-0x7F)
 */
#define BIOS_8x8_SEG  0xF000
#define BIOS_8x8_OFF  0xFA6E

static retro_font_t g_bios_8x8 = {
    .data = NULL,  /* Set at runtime */
    .char_width = 8,
    .char_height = 8,
    .first_char = 0,
    .last_char = 127
};

static retro_font_t g_bios_8x14 = {
    .data = NULL,
    .char_width = 8,
    .char_height = 14,
    .first_char = 0,
    .last_char = 255
};

static retro_font_t g_bios_8x16 = {
    .data = NULL,
    .char_width = 8,
    .char_height = 16,
    .first_char = 0,
    .last_char = 255
};

/*
 * Get BIOS font pointer via INT 10h
 * 
 * INT 10h AX=1130h returns font pointer in ES:BP
 * We need to use REGPACK structure since BP isn't in standard REGS union
 */
static const uint8_t __far *get_bios_font(uint8_t which)
{
    union REGPACK regs;
    
    memset(&regs, 0, sizeof(regs));
    regs.w.ax = 0x1130;     /* Get font pointer */
    regs.h.bh = which;       /* 0x02 = 8x14, 0x06 = 8x16 */
    intr(0x10, &regs);
    
    return MK_FP(regs.w.es, regs.w.bp);
}

const retro_font_t *retro_font_get_bios_8x8(void)
{
    if (g_bios_8x8.data == NULL) {
        g_bios_8x8.data = MK_FP(BIOS_8x8_SEG, BIOS_8x8_OFF);
    }
    return &g_bios_8x8;
}

const retro_font_t *retro_font_get_bios_8x14(void)
{
    if (g_bios_8x14.data == NULL) {
        g_bios_8x14.data = get_bios_font(0x02);
    }
    return &g_bios_8x14;
}

const retro_font_t *retro_font_get_bios_8x16(void)
{
    if (g_bios_8x16.data == NULL) {
        g_bios_8x16.data = get_bios_font(0x06);
    }
    return &g_bios_8x16;
}

/* =========================================================================
 * Text State Management
 * ========================================================================= */

void retro_text_init(retro_text_state_t *state, 
                     const retro_font_t *font,
                     uint16_t stride)
{
    state->font = font;
    state->fg_color = 15;   /* White */
    state->bg_color = RETRO_TEXT_TRANSPARENT;
    state->stride = stride;
}

void retro_text_set_color(retro_text_state_t *state, 
                          uint8_t fg, 
                          uint8_t bg)
{
    state->fg_color = fg;
    state->bg_color = bg;
}

/* =========================================================================
 * Character Drawing
 * ========================================================================= */

void retro_text_draw_char(const retro_text_state_t *state,
                          uint16_t dest_offset,
                          char ch)
{
    const retro_font_t *font = state->font;
    const uint8_t __far *char_data;
    uint8_t char_code = (uint8_t)ch;
    
    /* Bounds check */
    if (char_code < font->first_char || char_code > font->last_char) {
        return;
    }
    
    /* Calculate offset to character data */
    char_data = font->data + ((char_code - font->first_char) * font->char_height);
    
    /* Call ASM blitter */
    retro_font_blit_char_wm3(dest_offset, 
                              char_data,
                              font->char_height,
                              state->fg_color,
                              state->stride);
}

void retro_text_draw_char_opaque(const retro_text_state_t *state,
                                  uint16_t dest_offset,
                                  char ch)
{
    const retro_font_t *font = state->font;
    const uint8_t __far *char_data;
    uint8_t char_code = (uint8_t)ch;
    
    /* Bounds check */
    if (char_code < font->first_char || char_code > font->last_char) {
        return;
    }
    
    /* Calculate offset to character data */
    char_data = font->data + ((char_code - font->first_char) * font->char_height);
    
    /* Call ASM blitter */
    retro_font_blit_char_opaque(dest_offset, 
                                 char_data,
                                 font->char_height,
                                 state->fg_color,
                                 state->bg_color,
                                 state->stride);
}

/* =========================================================================
 * String Drawing
 * ========================================================================= */

void retro_text_draw_string(const retro_text_state_t *state,
                            uint16_t dest_offset,
                            const char *str)
{
    const retro_font_t *font = state->font;
    
    /* Use optimized ASM string blitter (byte-aligned, bit_shift=0) */
    retro_font_blit_string_wm3(dest_offset,
                                (const char __far *)str,
                                font->data,
                                font->char_height,
                                state->fg_color,
                                state->stride,
                                0);  /* byte-aligned */
}

void retro_text_draw_string_opaque(const retro_text_state_t *state,
                                    uint16_t dest_offset,
                                    const char *str)
{
    /* Draw character by character (opaque doesn't have string optimization yet) */
    while (*str) {
        retro_text_draw_char_opaque(state, dest_offset, *str);
        dest_offset++;  /* 8 pixels = 1 byte */
        str++;
    }
}

void retro_text_draw_char_modex_opaque(const retro_text_state_t *state,
                                        uint16_t dest_offset,
                                        char ch)
{
    const retro_font_t *font = state->font;
    const uint8_t __far *char_data;
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint8_t char_code = (uint8_t)ch;
    uint8_t plane;

    if (char_code < font->first_char || char_code > font->last_char) {
        return;
    }

    char_data = font->data +
        ((char_code - font->first_char) * font->char_height);

    outp(0x3CE, 0x05); outp(0x3CF, 0x40);  /* Write Mode 0, Mode X shift */
    outp(0x3CE, 0x01); outp(0x3CF, 0x00);  /* Disable Set/Reset */
    outp(0x3CE, 0x03); outp(0x3CF, 0x00);  /* No rotate/logical op */
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);  /* Write all color bits */

    for (plane = 0; plane < 4; plane++) {
        uint8_t left_bit = (uint8_t)(0x80 >> plane);
        uint8_t right_bit = (uint8_t)(0x08 >> plane);
        uint8_t row;

        outp(0x3C4, 0x02);
        outp(0x3C5, (uint8_t)(1 << plane));

        for (row = 0; row < font->char_height; row++) {
            uint16_t addr = dest_offset + (uint16_t)row * state->stride;
            uint8_t glyph = char_data[row];
            vram[addr] = (glyph & left_bit) ? state->fg_color : state->bg_color;
            vram[addr + 1] = (glyph & right_bit) ? state->fg_color : state->bg_color;
        }
    }

    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
}

void retro_text_draw_string_modex_opaque(const retro_text_state_t *state,
                                          uint16_t dest_offset,
                                          const char *str)
{
    while (*str) {
        retro_text_draw_char_modex_opaque(state, dest_offset, *str);
        dest_offset += 2;
        str++;
    }
}

/* =========================================================================
 * VRAM Font Cache
 * ========================================================================= */

/*
 * Upload font data to VRAM for fast VRAM→VRAM blitting.
 * 
 * Font data is 1bpp (one byte per character row), so it only needs
 * to be uploaded to plane 0. The VGA hardware in Write Mode 3 uses
 * the CPU data byte as the mask, so single-plane storage works.
 */
uint16_t retro_font_upload_to_vram(const uint8_t __far *font_data,
                                   uint16_t num_chars,
                                   uint8_t height,
                                   uint16_t vram_offset)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, vram_offset);
    uint16_t size = num_chars * height;
    uint16_t i;
    
    /* Set Write Mode 0, enable all planes for writing */
    outp(0x3CE, 0x05); outp(0x3CF, 0x00);  /* Write Mode 0 */
    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);  /* All planes */
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);  /* Bit Mask = 0xFF */
    
    /* Copy font data to VRAM */
    for (i = 0; i < size; i++) {
        vram[i] = font_data[i];
    }
    
    return size;
}
