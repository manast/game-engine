/**
 * @file compiled_sprite.c
 * @brief Compiled Sprite Code Generator
 *
 * Converts sprite pixel data into executable x86 machine code.
 * 
 * Sprite format: Color 0 = transparent, non-zero = solid.
 * No separate mask bytes - transparency is determined by pixel value.
 */

#include <retro/compiled_sprite.h>
#include <string.h>

/* x86 instruction encoding helpers */

/* MOV byte [ES:DI+disp8], imm8 = 26 C6 45 disp8 imm8 (5 bytes) */
/* MOV byte [ES:DI], imm8       = 26 C6 05 imm8       (4 bytes) */
static uint8_t __far *emit_mov_byte_esdi(uint8_t __far *p, uint8_t disp, uint8_t value) {
    *p++ = 0x26;        /* ES: segment override */
    *p++ = 0xC6;        /* MOV r/m8, imm8 */
    if (disp == 0) {
        *p++ = 0x05;    /* [DI] */
    } else {
        *p++ = 0x45;    /* [DI+disp8] */
        *p++ = disp;
    }
    *p++ = value;
    return p;
}

/* MOV word [ES:DI+disp8], imm16 = 26 C7 45 disp8 imm16 (6 bytes) */
/* MOV word [ES:DI], imm16       = 26 C7 05 imm16       (5 bytes) */
static uint8_t __far *emit_mov_word_esdi(uint8_t __far *p, uint8_t disp, uint16_t value) {
    *p++ = 0x26;        /* ES: segment override */
    *p++ = 0xC7;        /* MOV r/m16, imm16 */
    if (disp == 0) {
        *p++ = 0x05;    /* [DI] */
    } else {
        *p++ = 0x45;    /* [DI+disp8] */
        *p++ = disp;
    }
    *p++ = (uint8_t)(value & 0xFF);
    *p++ = (uint8_t)(value >> 8);
    return p;
}

/* ADD DI, DX = 01 D7 (2 bytes) */
static uint8_t __far *emit_add_di_dx(uint8_t __far *p) {
    *p++ = 0x01;
    *p++ = 0xD7;
    return p;
}

/* RETF = CB (1 byte) */
static uint8_t __far *emit_retf(uint8_t __far *p) {
    *p++ = 0xCB;
    return p;
}

/**
 * Compile code for one plane of a sprite.
 *
 * Sprite data format (no mask, color 0 = transparent):
 *   For 16x16 sprite, each plane has 64 bytes:
 *   Row 0: [pix0][pix1][pix2][pix3] (4 pixels = 4 bytes)
 *   Row 1: [pix0][pix1][pix2][pix3]
 *   ... (16 rows total)
 *
 * Pixel value 0 = transparent (skip), non-zero = solid (emit MOV).
 */
static uint8_t __far *compile_plane(
    uint8_t __far *code,
    const uint8_t __far *plane_data,
    uint8_t width_cols,  /* 4 for 16-pixel, 2 for 8-pixel */
    uint8_t height_rows
) {
    uint8_t __far *p = code;
    uint8_t row, col;
    
    for (row = 0; row < height_rows; row++) {
        const uint8_t __far *row_data = plane_data + (row * width_cols);
        
        /* Try to coalesce consecutive solid pixels into words */
        col = 0;
        while (col < width_cols) {
            uint8_t pix0 = row_data[col];
            
            if (pix0 == 0) {
                /* Transparent - skip */
                col++;
                continue;
            }
            
            /* Check if next pixel is also solid (for word coalescing) */
            if (col + 1 < width_cols) {
                uint8_t pix1 = row_data[col + 1];
                
                if (pix1 != 0) {
                    /* Two consecutive solid pixels - emit WORD */
                    uint16_t word_val = pix0 | ((uint16_t)pix1 << 8);
                    
                    p = emit_mov_word_esdi(p, col, word_val);
                    col += 2;
                    continue;
                }
            }
            
            /* Single solid pixel - emit BYTE */
            p = emit_mov_byte_esdi(p, col, pix0);
            col++;
        }
        
        /* Advance to next row */
        p = emit_add_di_dx(p);
    }
    
    return p;
}

/**
 * Compile a sprite into executable code.
 *
 * Sprite data is stored per-plane, no mask bytes.
 * For 16x16: 64 bytes per plane × 4 planes = 256 bytes total.
 * Plane 0 at offset 0, Plane 1 at 64, Plane 2 at 128, Plane 3 at 192.
 */
uint16_t retro_compile_sprite(
    compiled_sprite_t *sprite,
    const uint8_t __far *sprite_data,
    uint8_t __far *code_buffer,
    compiled_sprite_size_t size
) {
    uint8_t __far *code = code_buffer;
    uint8_t __far *plane_start;
    uint8_t width_cols, height_rows;
    uint16_t plane_size;  /* bytes per plane in sprite data */
    uint8_t plane;
    
    /* Determine dimensions */
    switch (size) {
        case COMPILED_SPRITE_8x8:
            width_cols = 2;   /* 8 pixels / 4 = 2 columns */
            height_rows = 8;
            plane_size = 8 * 2;  /* 8 rows × 2 cols = 16 bytes */
            sprite->width = 8;
            sprite->height = 8;
            break;
        case COMPILED_SPRITE_32x32:
            width_cols = 8;   /* 32 pixels / 4 = 8 columns */
            height_rows = 32;
            plane_size = 32 * 8;  /* 32 rows × 8 cols = 256 bytes */
            sprite->width = 32;
            sprite->height = 32;
            break;
        case COMPILED_SPRITE_16x16:
        default:
            width_cols = 4;   /* 16 pixels / 4 = 4 columns */
            height_rows = 16;
            plane_size = 16 * 4;  /* 16 rows × 4 cols = 64 bytes */
            sprite->width = 16;
            sprite->height = 16;
            break;
    }
    
    /* Compile each plane */
    for (plane = 0; plane < 4; plane++) {
        const uint8_t __far *plane_data = sprite_data + (plane * plane_size);
        
        plane_start = code;
        sprite->code[plane] = code;
        
        code = compile_plane(code, plane_data, width_cols, height_rows);
        code = emit_retf(code);
        
        sprite->code_size[plane] = (uint16_t)(code - plane_start);
    }
    
    sprite->total_size = (uint16_t)(code - code_buffer);
    return sprite->total_size;
}
