/*
 * Mode X Sprite Utilities - C Implementation
 * 
 * Provides sprite conversion and upload functions for Mode X engine.
 */

#include "retro/modex_sprite_blit.h"
#include <conio.h>

/* VGA ports */
#define VGA_SEQ_INDEX   0x3C4
#define VGA_SEQ_DATA    0x3C5
#define VGA_MAP_MASK    0x02

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/*
 * Convert linear sprite to interleaved mask format.
 * 
 * Input format: 256 bytes, row-major, 1 byte per pixel
 *   byte[0] = pixel(0,0), byte[1] = pixel(1,0), ...
 * 
 * Output format: 320 bytes
 *   For each row (16):
 *     For each column (4):
 *       [mask][p0][p1][p2][p3] = 5 bytes
 *   mask bit N = 1 if plane N pixel is opaque
 */
void modex_convert_sprite_16x16(uint8_t *dest, const uint8_t *src,
                                 uint8_t width, uint8_t height,
                                 uint8_t transparent)
{
    uint8_t row, col;
    
    (void)width;    /* Must be 16 */
    (void)height;   /* Must be 16 */
    
    for (row = 0; row < 16; row++) {
        const uint8_t *row_src = src + row * 16;
        
        for (col = 0; col < 4; col++) {
            uint8_t mask = 0;
            uint8_t p0, p1, p2, p3;
            
            /* Mode X: pixel X goes to plane (X % 4), byte offset (X / 4) */
            /* For byte column N: pixels N*4, N*4+1, N*4+2, N*4+3 go to planes 0,1,2,3 */
            p0 = row_src[col * 4 + 0];  /* Plane 0: pixel col*4 */
            p1 = row_src[col * 4 + 1];  /* Plane 1: pixel col*4+1 */
            p2 = row_src[col * 4 + 2];  /* Plane 2: pixel col*4+2 */
            p3 = row_src[col * 4 + 3];  /* Plane 3: pixel col*4+3 */
            
            /* Build mask (bit N = plane N is opaque) */
            if (p0 != transparent) mask |= 0x01;
            if (p1 != transparent) mask |= 0x02;
            if (p2 != transparent) mask |= 0x04;
            if (p3 != transparent) mask |= 0x08;
            
            /* Write interleaved format */
            *dest++ = mask;
            *dest++ = p0;
            *dest++ = p1;
            *dest++ = p2;
            *dest++ = p3;
        }
    }
}

/*
 * Upload sprite directly to VRAM cache in interleaved mask format.
 * Converts on-the-fly without intermediate buffer.
 * 
 * IMPORTANT: Stores to PLANE 0 ONLY for 4x cache capacity.
 * The blitter reads from plane 0 and writes to destination planes.
 */
void modex_upload_sprite_16x16(uint16_t vram_offset, 
                                const uint8_t sprite[16][16],
                                uint8_t transparent)
{
    uint8_t row, col;
    uint16_t dest_offset = vram_offset;
    
    /* Write to PLANE 0 ONLY - 4x more cache capacity! */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x01);
    
    for (row = 0; row < 16; row++) {
        for (col = 0; col < 4; col++) {
            uint8_t mask = 0;
            uint8_t p0, p1, p2, p3;
            
            /* Mode X: pixel X goes to plane (X % 4), byte (X / 4) */
            p0 = sprite[row][col * 4 + 0];
            p1 = sprite[row][col * 4 + 1];
            p2 = sprite[row][col * 4 + 2];
            p3 = sprite[row][col * 4 + 3];
            
            if (p0 != transparent) mask |= 0x01;
            if (p1 != transparent) mask |= 0x02;
            if (p2 != transparent) mask |= 0x04;
            if (p3 != transparent) mask |= 0x08;
            
            /* Write to VRAM plane 0 */
            g_vram[dest_offset++] = mask;
            g_vram[dest_offset++] = p0;
            g_vram[dest_offset++] = p1;
            g_vram[dest_offset++] = p2;
            g_vram[dest_offset++] = p3;
        }
    }
    
    /* Restore all planes enabled for normal drawing */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
}

/*
 * Upload sprite to VRAM with strided row storage.
 * For VERTICAL SCROLL MODE where cache is interleaved per scanline.
 * 
 * Each sprite row (20 bytes: 4 cols × 5 bytes) is stored at stride intervals.
 * This prevents sprite data from bleeding into visible scanlines.
 * 
 * VRAM layout for 16x16 sprite with stride 256:
 *   Row 0:  vram_offset + 0*256
 *   Row 1:  vram_offset + 1*256
 *   ...
 *   Row 15: vram_offset + 15*256
 * 
 * Total: 16 rows × 20 bytes = 320 bytes (but spread across 16*stride bytes)
 */
void modex_upload_sprite_16x16_strided(uint16_t vram_offset, 
                                        const uint8_t sprite[16][16],
                                        uint8_t transparent,
                                        uint16_t stride)
{
    uint8_t row, col;
    uint16_t dest_offset;
    
    /* Write to PLANE 0 ONLY - 4x more cache capacity! */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x01);
    
    for (row = 0; row < 16; row++) {
        dest_offset = vram_offset + (uint16_t)row * stride;
        
        for (col = 0; col < 4; col++) {
            uint8_t mask = 0;
            uint8_t p0, p1, p2, p3;
            
            /* Mode X: pixel X goes to plane (X % 4), byte (X / 4) */
            p0 = sprite[row][col * 4 + 0];
            p1 = sprite[row][col * 4 + 1];
            p2 = sprite[row][col * 4 + 2];
            p3 = sprite[row][col * 4 + 3];
            
            if (p0 != transparent) mask |= 0x01;
            if (p1 != transparent) mask |= 0x02;
            if (p2 != transparent) mask |= 0x04;
            if (p3 != transparent) mask |= 0x08;
            
            /* Write to VRAM plane 0 - 5 bytes per column */
            g_vram[dest_offset++] = mask;
            g_vram[dest_offset++] = p0;
            g_vram[dest_offset++] = p1;
            g_vram[dest_offset++] = p2;
            g_vram[dest_offset++] = p3;
        }
    }
    
    /* Restore all planes enabled for normal drawing */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
}

/*
 * Upload sprite in COLOR0 format (no mask) with strided row storage.
 * Sprite data is stored in PLANE 0 ONLY as 16 bytes per row:
 *   [p0][p1][p2][p3] × 4 columns
 * Color 0 is treated as transparent at render time.
 */
void modex_upload_sprite_16x16_color0_strided(uint16_t vram_offset,
                                              const uint8_t sprite[16][16],
                                              uint16_t stride)
{
    uint8_t row, col;
    uint16_t dest_offset;

    /* Write to PLANE 0 ONLY - 4x more cache capacity! */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x01);

    for (row = 0; row < 16; row++) {
        dest_offset = vram_offset + (uint16_t)row * stride;

        for (col = 0; col < 4; col++) {
            g_vram[dest_offset++] = sprite[row][col * 4 + 0];
            g_vram[dest_offset++] = sprite[row][col * 4 + 1];
            g_vram[dest_offset++] = sprite[row][col * 4 + 2];
            g_vram[dest_offset++] = sprite[row][col * 4 + 3];
        }
    }

    /* Restore all planes enabled for normal drawing */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
}

void modex_upload_sprite_16x16_opaque_strided(uint16_t vram_offset,
                                              const uint8_t sprite[16][16],
                                              uint16_t stride)
{
    modex_upload_sprite_16x16_color0_strided(vram_offset, sprite, stride);
}

/*
 * Fast opaque sprite upload - no mask, all pixels written.
 * For sprites that are 100% opaque (no transparency).
 * 
 * Format: Just pixel values in planar order
 *   For each row: [p0][p1][p2][p3] for col 0, then col 1, etc.
 * Total: 16 rows × 4 cols × 4 planes = 256 bytes
 */
void modex_upload_sprite_opaque(uint16_t vram_offset, const uint8_t *src)
{
    uint8_t row, col;
    uint16_t dest_offset = vram_offset;
    
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
    
    for (row = 0; row < 16; row++) {
        const uint8_t *row_src = src + row * 16;
        
        for (col = 0; col < 4; col++) {
            /* Mode X: pixel X goes to plane (X % 4), byte (X / 4) */
            g_vram[dest_offset++] = row_src[col * 4 + 0];  /* Plane 0 */
            g_vram[dest_offset++] = row_src[col * 4 + 1];  /* Plane 1 */
            g_vram[dest_offset++] = row_src[col * 4 + 2];  /* Plane 2 */
            g_vram[dest_offset++] = row_src[col * 4 + 3];  /* Plane 3 */
        }
    }
}
