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

    outp(0x3CE, 0x05); outp(0x3CF, 0x40);
    outp(0x3CE, 0x01); outp(0x3CF, 0x00);
    outp(0x3CE, 0x03); outp(0x3CF, 0x00);
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);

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

#define PACK_4X6(a, b, c, d, e, f) \
    (uint8_t)(((a) << 4) | (b)), \
    (uint8_t)(((c) << 4) | (d)), \
    (uint8_t)(((e) << 4) | (f))

/* ASCII 32-90, packed as two four-bit rows per byte. */
static const uint8_t g_font_4x6[] = {
    PACK_4X6(0, 0, 0, 0, 0, 0),
    PACK_4X6(4, 4, 4, 4, 0, 4),
    PACK_4X6(10, 10, 0, 0, 0, 0),
    PACK_4X6(10, 15, 10, 10, 15, 10),
    PACK_4X6(6, 12, 6, 3, 12, 6),
    PACK_4X6(9, 2, 4, 8, 9, 0),
    PACK_4X6(6, 8, 6, 9, 9, 6),
    PACK_4X6(4, 4, 0, 0, 0, 0),
    PACK_4X6(2, 4, 8, 8, 4, 2),
    PACK_4X6(8, 4, 2, 2, 4, 8),
    PACK_4X6(0, 10, 4, 10, 0, 0),
    PACK_4X6(0, 4, 14, 4, 0, 0),
    PACK_4X6(0, 0, 0, 0, 4, 8),
    PACK_4X6(0, 0, 14, 0, 0, 0),
    PACK_4X6(0, 0, 0, 0, 0, 4),
    PACK_4X6(1, 2, 2, 4, 8, 8),
    PACK_4X6(6, 9, 11, 13, 9, 6),
    PACK_4X6(4, 12, 4, 4, 4, 14),
    PACK_4X6(6, 9, 1, 2, 4, 15),
    PACK_4X6(14, 1, 6, 1, 9, 6),
    PACK_4X6(2, 6, 10, 15, 2, 2),
    PACK_4X6(15, 8, 14, 1, 9, 6),
    PACK_4X6(6, 8, 14, 9, 9, 6),
    PACK_4X6(15, 1, 2, 4, 4, 4),
    PACK_4X6(6, 9, 6, 9, 9, 6),
    PACK_4X6(6, 9, 7, 1, 2, 12),
    PACK_4X6(0, 4, 0, 0, 4, 0),
    PACK_4X6(0, 4, 0, 0, 4, 8),
    PACK_4X6(1, 2, 4, 2, 1, 0),
    PACK_4X6(0, 14, 0, 14, 0, 0),
    PACK_4X6(8, 4, 2, 4, 8, 0),
    PACK_4X6(6, 9, 1, 2, 0, 2),
    PACK_4X6(6, 9, 11, 11, 8, 7),
    PACK_4X6(6, 9, 9, 15, 9, 9),
    PACK_4X6(14, 9, 14, 9, 9, 14),
    PACK_4X6(7, 8, 8, 8, 8, 7),
    PACK_4X6(14, 9, 9, 9, 9, 14),
    PACK_4X6(15, 8, 14, 8, 8, 15),
    PACK_4X6(15, 8, 14, 8, 8, 8),
    PACK_4X6(7, 8, 8, 11, 9, 7),
    PACK_4X6(9, 9, 15, 9, 9, 9),
    PACK_4X6(14, 4, 4, 4, 4, 14),
    PACK_4X6(1, 1, 1, 1, 9, 6),
    PACK_4X6(9, 10, 12, 10, 9, 9),
    PACK_4X6(8, 8, 8, 8, 8, 15),
    PACK_4X6(9, 15, 15, 9, 9, 9),
    PACK_4X6(9, 13, 13, 11, 11, 9),
    PACK_4X6(6, 9, 9, 9, 9, 6),
    PACK_4X6(14, 9, 9, 14, 8, 8),
    PACK_4X6(6, 9, 9, 9, 11, 7),
    PACK_4X6(14, 9, 9, 14, 10, 9),
    PACK_4X6(7, 8, 6, 1, 1, 14),
    PACK_4X6(15, 4, 4, 4, 4, 4),
    PACK_4X6(9, 9, 9, 9, 9, 6),
    PACK_4X6(9, 9, 9, 9, 6, 6),
    PACK_4X6(9, 9, 9, 15, 15, 9),
    PACK_4X6(9, 9, 6, 6, 9, 9),
    PACK_4X6(9, 9, 6, 4, 4, 4),
    PACK_4X6(15, 1, 2, 4, 8, 15)
};

#undef PACK_4X6

#define PACK_3X5(a, b, c, d, e) \
    (uint16_t)(((uint16_t)(a) << 12) | ((uint16_t)(b) << 9) | \
               ((uint16_t)(c) << 6) | ((uint16_t)(d) << 3) | (e))

/* ASCII 32-90, packed as five three-bit rows. */
static const uint16_t g_font_3x5[] = {
    PACK_3X5(0, 0, 0, 0, 0),
    PACK_3X5(2, 2, 2, 0, 2),
    PACK_3X5(5, 5, 0, 0, 0),
    PACK_3X5(5, 7, 5, 7, 5),
    PACK_3X5(3, 6, 2, 3, 6),
    PACK_3X5(5, 1, 2, 4, 5),
    PACK_3X5(2, 5, 2, 5, 3),
    PACK_3X5(2, 2, 0, 0, 0),
    PACK_3X5(1, 2, 2, 2, 1),
    PACK_3X5(4, 2, 2, 2, 4),
    PACK_3X5(0, 5, 2, 5, 0),
    PACK_3X5(0, 2, 7, 2, 0),
    PACK_3X5(0, 0, 0, 2, 4),
    PACK_3X5(0, 0, 7, 0, 0),
    PACK_3X5(0, 0, 0, 0, 2),
    PACK_3X5(1, 1, 2, 4, 4),
    PACK_3X5(7, 5, 5, 5, 7),
    PACK_3X5(2, 6, 2, 2, 7),
    PACK_3X5(6, 1, 7, 4, 7),
    PACK_3X5(6, 1, 6, 1, 6),
    PACK_3X5(5, 5, 7, 1, 1),
    PACK_3X5(7, 4, 6, 1, 6),
    PACK_3X5(3, 4, 7, 5, 7),
    PACK_3X5(7, 1, 2, 2, 2),
    PACK_3X5(7, 5, 7, 5, 7),
    PACK_3X5(7, 5, 7, 1, 6),
    PACK_3X5(0, 2, 0, 2, 0),
    PACK_3X5(0, 2, 0, 2, 4),
    PACK_3X5(1, 2, 4, 2, 1),
    PACK_3X5(0, 7, 0, 7, 0),
    PACK_3X5(4, 2, 1, 2, 4),
    PACK_3X5(6, 1, 2, 0, 2),
    PACK_3X5(7, 5, 7, 4, 7),
    PACK_3X5(2, 5, 7, 5, 5),
    PACK_3X5(6, 5, 6, 5, 6),
    PACK_3X5(3, 4, 4, 4, 3),
    PACK_3X5(6, 5, 5, 5, 6),
    PACK_3X5(7, 4, 6, 4, 7),
    PACK_3X5(7, 4, 6, 4, 4),
    PACK_3X5(3, 4, 5, 5, 3),
    PACK_3X5(5, 5, 7, 5, 5),
    PACK_3X5(7, 2, 2, 2, 7),
    PACK_3X5(1, 1, 1, 5, 2),
    PACK_3X5(5, 5, 6, 5, 5),
    PACK_3X5(4, 4, 4, 4, 7),
    PACK_3X5(5, 7, 7, 5, 5),
    PACK_3X5(5, 7, 7, 7, 5),
    PACK_3X5(2, 5, 5, 5, 2),
    PACK_3X5(6, 5, 6, 4, 4),
    PACK_3X5(2, 5, 5, 7, 3),
    PACK_3X5(6, 5, 6, 5, 5),
    PACK_3X5(3, 4, 2, 1, 6),
    PACK_3X5(7, 2, 2, 2, 2),
    PACK_3X5(5, 5, 5, 5, 7),
    PACK_3X5(5, 5, 5, 5, 2),
    PACK_3X5(5, 5, 7, 7, 5),
    PACK_3X5(5, 5, 2, 5, 5),
    PACK_3X5(5, 5, 2, 2, 2),
    PACK_3X5(7, 1, 2, 4, 7)
};

#undef PACK_3X5

#define FONT_4X6_CHUNK_CHARS 40
#define FONT_4X6_CHUNK_CELLS (FONT_4X6_CHUNK_CHARS * 6)

static const uint8_t g_font_4x6_plane_mask[16] = {
    0, 8, 4, 12, 2, 10, 6, 14,
    1, 9, 5, 13, 3, 11, 7, 15
};

static const uint8_t *font_4x6_glyph(uint8_t character)
{
    if (character >= 'a' && character <= 'z')
        character = (uint8_t)(character - ('a' - 'A'));
    if (character < 32 || character > 90) character = '?';
    return &g_font_4x6[(uint16_t)(character - 32) * 3u];
}

uint8_t retro_font_4x6_row(char ch, uint8_t row)
{
    const uint8_t *glyph;
    uint8_t packed;

    if (row >= 6) return 0;
    glyph = font_4x6_glyph((uint8_t)ch);
    packed = glyph[row >> 1];
    return (row & 1u)
        ? (uint8_t)(packed & 0x0Fu)
        : (uint8_t)(packed >> 4);
}

#define FONT_8X8_CHUNK_CHARS 20
#define FONT_8X8_CHUNK_CELLS (FONT_8X8_CHUNK_CHARS * 8 * 2)

void retro_text_draw_string_modex_8x8_transparent(uint16_t dest_offset,
                                                  const char *str,
                                                  uint8_t fg_color,
                                                  uint16_t stride)
{
    const retro_font_t *font = retro_font_get_bios_8x8();
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t addresses[FONT_8X8_CHUNK_CELLS];
    uint16_t counts[16];
    uint16_t starts[16];
    uint16_t next[16];

    if (!str || !*str || !font || !font->data) return;

    outp(0x3CE, 0x05); outp(0x3CF, 0x40);
    outp(0x3CE, 0x01); outp(0x3CF, 0x00);
    outp(0x3CE, 0x03); outp(0x3CF, 0x00);
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);

    while (*str) {
        uint16_t length = 0;
        uint16_t column;
        uint8_t mask;
        uint8_t row;

        while (length < FONT_8X8_CHUNK_CHARS && str[length]) length++;
        memset(counts, 0, sizeof(counts));
        for (column = 0; column < length; column++) {
            uint8_t character = (uint8_t)str[column];
            const uint8_t __far *glyph;

            if (character < font->first_char ||
                character > font->last_char)
                character = '?';
            glyph = font->data +
                (uint16_t)(character - font->first_char) * 8u;
            for (row = 0; row < 8; row++) {
                counts[glyph[row] >> 4]++;
                counts[glyph[row] & 0x0Fu]++;
            }
        }

        starts[0] = 0;
        for (mask = 1; mask < 16; mask++)
            starts[mask] = starts[mask - 1] + counts[mask - 1];
        memcpy(next, starts, sizeof(next));
        for (column = 0; column < length; column++) {
            uint8_t character = (uint8_t)str[column];
            const uint8_t __far *glyph;

            if (character < font->first_char ||
                character > font->last_char)
                character = '?';
            glyph = font->data +
                (uint16_t)(character - font->first_char) * 8u;
            for (row = 0; row < 8; row++) {
                uint8_t left = (uint8_t)(glyph[row] >> 4);
                uint8_t right = (uint8_t)(glyph[row] & 0x0Fu);
                uint16_t row_addr = dest_offset +
                    (uint16_t)row * stride + column * 2u;

                addresses[next[left]++] = row_addr;
                addresses[next[right]++] = row_addr + 1u;
            }
        }

        for (mask = 1; mask < 16; mask++) {
            uint16_t index;
            uint16_t end = starts[mask] + counts[mask];

            if (!counts[mask]) continue;
            outpw(0x3C4,
                  (uint16_t)((uint16_t)g_font_4x6_plane_mask[mask] << 8) |
                  0x02u);
            for (index = starts[mask]; index < end; index++)
                vram[addresses[index]] = fg_color;
        }

        str += length;
        dest_offset += length * 2u;
    }

    outpw(0x3C4, 0x0F02);
}

#undef FONT_8X8_CHUNK_CELLS
#undef FONT_8X8_CHUNK_CHARS

static uint8_t font_3x5_row(uint8_t character, uint8_t row)
{
    uint16_t glyph;

    if (row >= 5) return 0;
    if (character >= 'a' && character <= 'z')
        character = (uint8_t)(character - ('a' - 'A'));
    if (character < 32 || character > 90) character = '?';
    glyph = g_font_3x5[character - 32];
    return (uint8_t)((glyph >> ((4u - row) * 3u)) & 7u);
}

#define FONT_3X5_CHUNK_CHARS 40
#define FONT_3X5_CHUNK_CELLS (FONT_3X5_CHUNK_CHARS * 5)

void retro_text_draw_string_modex_3x5_opaque(uint16_t dest_offset,
                                             const char *str,
                                             uint8_t fg_color,
                                             uint8_t bg_color,
                                             uint16_t stride)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t addresses[FONT_3X5_CHUNK_CELLS];
    uint16_t counts[8];
    uint16_t starts[8];
    uint16_t next[8];

    if (!str || !*str) return;

    outp(0x3CE, 0x05); outp(0x3CF, 0x40);
    outp(0x3CE, 0x01); outp(0x3CF, 0x00);
    outp(0x3CE, 0x03); outp(0x3CF, 0x00);
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);

    while (*str) {
        uint16_t length = 0;
        uint16_t column;
        uint8_t mask;
        uint8_t row;

        while (length < FONT_3X5_CHUNK_CHARS && str[length]) length++;
        memset(counts, 0, sizeof(counts));
        for (column = 0; column < length; column++) {
            for (row = 0; row < 5; row++)
                counts[font_3x5_row((uint8_t)str[column], row)]++;
        }

        starts[0] = 0;
        for (mask = 1; mask < 8; mask++)
            starts[mask] = starts[mask - 1] + counts[mask - 1];
        memcpy(next, starts, sizeof(next));
        for (column = 0; column < length; column++) {
            for (row = 0; row < 5; row++) {
                uint8_t pixels = font_3x5_row(
                    (uint8_t)str[column], row);

                addresses[next[pixels]++] = dest_offset + column +
                    (uint16_t)row * stride;
            }
        }

        outpw(0x3C4, 0x0F02);
        for (row = 0; row < 5; row++)
            _fmemset(vram + dest_offset + (uint16_t)row * stride,
                     bg_color, length);

        for (mask = 1; mask < 8; mask++) {
            uint16_t index;
            uint16_t end = starts[mask] + counts[mask];

            if (!counts[mask]) continue;
            outpw(0x3C4,
                  (uint16_t)((uint16_t)
                  g_font_4x6_plane_mask[mask << 1] << 8) | 0x02u);
            for (index = starts[mask]; index < end; index++)
                vram[addresses[index]] = fg_color;
        }

        str += length;
        dest_offset += length;
    }

    outpw(0x3C4, 0x0F02);
}

#undef FONT_3X5_CHUNK_CELLS
#undef FONT_3X5_CHUNK_CHARS

void retro_text_draw_string_modex_4x6_opaque(uint16_t dest_offset,
                                             const char *str,
                                             uint8_t fg_color,
                                             uint8_t bg_color,
                                             uint16_t stride)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t addresses[FONT_4X6_CHUNK_CELLS];
    uint16_t counts[16];
    uint16_t starts[16];
    uint16_t next[16];

    if (!str || !*str) return;

    outp(0x3CE, 0x05); outp(0x3CF, 0x40);
    outp(0x3CE, 0x01); outp(0x3CF, 0x00);
    outp(0x3CE, 0x03); outp(0x3CF, 0x00);
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);

    while (*str) {
        uint16_t length = 0;
        uint16_t column;
        uint8_t mask;
        uint8_t row;

        while (length < FONT_4X6_CHUNK_CHARS && str[length]) length++;
        memset(counts, 0, sizeof(counts));
        for (column = 0; column < length; column++) {
            const uint8_t *glyph = font_4x6_glyph((uint8_t)str[column]);

            for (row = 0; row < 6; row++) {
                uint8_t packed = glyph[row >> 1];
                uint8_t pixels = (row & 1u)
                    ? (uint8_t)(packed & 0x0Fu)
                    : (uint8_t)(packed >> 4);
                counts[pixels]++;
            }
        }

        starts[0] = 0;
        for (mask = 1; mask < 16; mask++)
            starts[mask] = starts[mask - 1] + counts[mask - 1];
        memcpy(next, starts, sizeof(next));
        for (column = 0; column < length; column++) {
            const uint8_t *glyph = font_4x6_glyph((uint8_t)str[column]);

            for (row = 0; row < 6; row++) {
                uint8_t packed = glyph[row >> 1];
                uint8_t pixels = (row & 1u)
                    ? (uint8_t)(packed & 0x0Fu)
                    : (uint8_t)(packed >> 4);
                addresses[next[pixels]++] = dest_offset + column +
                    (uint16_t)row * stride;
            }
        }

        outpw(0x3C4, 0x0F02);
        for (row = 0; row < 6; row++)
            _fmemset(vram + dest_offset + (uint16_t)row * stride,
                     bg_color, length);

        for (mask = 1; mask < 16; mask++) {
            uint16_t index;
            uint16_t end = starts[mask] + counts[mask];

            if (!counts[mask]) continue;
            outpw(0x3C4,
                  (uint16_t)((uint16_t)g_font_4x6_plane_mask[mask] << 8) |
                  0x02u);
            for (index = starts[mask]; index < end; index++)
                vram[addresses[index]] = fg_color;
        }

        str += length;
        dest_offset += length;
    }

    outpw(0x3C4, 0x0F02);
}

#undef FONT_4X6_CHUNK_CELLS
#undef FONT_4X6_CHUNK_CHARS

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
