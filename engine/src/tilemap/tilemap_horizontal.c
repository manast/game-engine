/**
 * @file tilemap_horizontal.c
 * @brief Horizontal scroller mode implementation (stride 84 with mirroring)
 * 
 * Based on working tile_demo/main_64k.c implementation.
 * Uses stride 84 with horizontal mirroring for glitch-free scrolling.
 */

#include <dos.h>
#include <conio.h>
#include "tilemap_internal.h"
#include "retro/vga.h"
#include "retro/sprite_blitter.h"

/* ============================================================================
 * MIRRORING FUNCTIONS
 * ========================================================================= */

/*
 * Mirror one column's 2 bytes at a single VRAM row.
 * Primary region: bytes 0-41 (columns 0-20)
 * Mirror region:  bytes 42-83 (copy of columns 0-20)
 */
static void mirror_column_byte(uint8_t buf_col, uint16_t vram_row)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t row_offset = vram_row * TILEMAP_STRIDE_HORIZONTAL;
    uint16_t src = row_offset + (uint16_t)buf_col * 2;
    uint16_t dst = src + 42;  /* Mirror is 42 bytes offset */
    volatile uint8_t dummy;
    
    /* Copy 2 bytes (one tile column) */
    dummy = vram[src];
    vram[dst] = dummy;
    dummy = vram[src + 1];
    vram[dst + 1] = dummy;
}

/*
 * Mirror full row (42 bytes) - used only during initial fill.
 * Uses Write Mode 1 for fast VRAM-to-VRAM copy (all 4 planes at once).
 * NOTE: Caller must have Write Mode 1 already enabled!
 */
void tilemap_mirror_full_row(uint16_t vram_row)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t row_offset = vram_row * TILEMAP_STRIDE_HORIZONTAL;
    uint8_t i;
    volatile uint8_t dummy;
    
    /* Copy bytes 0-41 to bytes 42-83 */
    for (i = 0; i < 42; i++) {
        dummy = vram[row_offset + i];
        vram[row_offset + 42 + i] = dummy;
    }
}

/*
 * Mirror ONE column across all visible pixel rows (TILES_Y * TILE_SIZE).
 * Called after drawing a single tile column - only 2 bytes × 224 rows!
 */
void tilemap_mirror_column(uint8_t buf_col, uint16_t start_vram_row)
{
    int16_t r;
    
    /* Enable Write Mode 1 and all planes - ONCE for all rows */
    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
    outp(0x3CE, 0x05); outp(0x3CF, 0x01);
    
    for (r = 0; r < TILEMAP_TILE_SIZE * TILEMAP_TILES_Y; r++) {
        mirror_column_byte(buf_col, start_vram_row + (uint16_t)r);
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05); outp(0x3CF, 0x00);
}

/*
 * Mirror ONE column across one tile's pixel rows (16 pixel rows).
 * Used when drawing a single tile row during vertical scroll.
 */
void tilemap_mirror_column_tile_row(uint8_t buf_col, uint16_t start_vram_row)
{
    int16_t r;
    
    /* Enable Write Mode 1 and all planes - ONCE for all rows */
    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
    outp(0x3CE, 0x05); outp(0x3CF, 0x01);
    
    for (r = 0; r < TILEMAP_TILE_SIZE; r++) {
        mirror_column_byte(buf_col, start_vram_row + (uint16_t)r);
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05); outp(0x3CF, 0x00);
}

/* ============================================================================
 * TILE DRAWING FUNCTIONS
 * ========================================================================= */

/*
 * Draw a column of tiles at buf_col for world column world_col.
 * Uses batch function for minimal per-tile overhead.
 * Also mirrors just THIS column for proper horizontal wrap.
 */
void tilemap_draw_column(
    retro_tilemap_t *tilemap,
    int16_t world_col,
    uint8_t buf_col)
{
    uint16_t tile_offsets[TILEMAP_TILES_Y];
    int16_t r;
    uint16_t dest;
    
    /* Build tile offset array */
    for (r = 0; r < TILEMAP_TILES_Y; r++) {
        int16_t world_row = tilemap->first_map_row + r;
        uint8_t tile_idx = tilemap_get_map_tile(tilemap, world_col, world_row);
        tile_offsets[r] = tilemap->tile_offsets[tile_idx];
    }
    
    /* Calculate destination - top of column in circular buffer */
    dest = tilemap->buf_pixel_row * tilemap->stride + (uint16_t)buf_col * 2;
    
    /* Single batch call - VGA setup once for all tiles! */
    retro_vram_tile_copy_column(dest, tile_offsets, TILEMAP_TILES_Y, 2, tilemap->stride);
    
    /* Mirror ONLY this column (2 bytes × 224 rows, not 42 × 224!) */
    tilemap_mirror_column(buf_col, tilemap->buf_pixel_row);
}

/*
 * Draw a row of tiles for world row world_row at VRAM pixel row vram_row.
 * Uses batch function for minimal per-tile overhead.
 * Also mirrors the row for proper horizontal wrap.
 */
void tilemap_draw_row_at_vram(
    retro_tilemap_t *tilemap,
    int16_t world_row,
    uint16_t vram_row)
{
    uint16_t tile_offsets[TILEMAP_TILES_X];
    int16_t c, col;
    uint16_t dest;
    uint8_t buf_col;
    
    /* Build tile offset array - circular, starting at buf_col_0 */
    buf_col = tilemap->buf_col_0;
    for (c = 0; c < TILEMAP_TILES_X; c++) {
        int16_t world_col = tilemap->first_map_col + c;
        uint8_t tile_idx = tilemap_get_map_tile(tilemap, world_col, world_row);
        tile_offsets[buf_col] = tilemap->tile_offsets[tile_idx];
        buf_col++;
        if (buf_col >= TILEMAP_TILES_X) buf_col = 0;
    }
    
    /* Draw tiles at their circular buffer positions */
    dest = vram_row * tilemap->stride;
    retro_vram_tile_copy_row(dest, tile_offsets, TILEMAP_TILES_X, 2, tilemap->stride);
    
    /* Mirror each column for this tile row */
    for (col = 0; col < TILEMAP_TILES_X; col++) {
        tilemap_mirror_column_tile_row((uint8_t)col, vram_row);
    }
}

/*
 * Fill entire buffer with initial tiles using batch row blitter.
 */
void tilemap_fill_buffer(
    retro_tilemap_t *tilemap,
    int16_t start_col,
    int16_t start_row)
{
    int16_t r, pr;
    
    tilemap->first_map_col = start_col;
    tilemap->first_map_row = start_row;
    tilemap->buf_col_0 = 0;
    tilemap->buf_pixel_row = 0;
    
    /* Enable Write Mode 1 ONCE for all mirroring */
    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
    outp(0x3CE, 0x05); outp(0x3CF, 0x01);
    
    /* Draw each row using batch blitter */
    for (r = 0; r < TILEMAP_TILES_Y; r++) {
        uint16_t tile_offsets[TILEMAP_TILES_X];
        uint16_t vram_row = (uint16_t)r * TILEMAP_TILE_SIZE;
        uint16_t dest = vram_row * tilemap->stride;
        int16_t c;
        
        /* Build tile offset array for this row */
        for (c = 0; c < TILEMAP_TILES_X; c++) {
            uint8_t tile_idx = tilemap_get_map_tile(tilemap, start_col + c, start_row + r);
            tile_offsets[c] = tilemap->tile_offsets[tile_idx];
        }
        
        /* Single batch call for entire row */
        retro_vram_tile_copy_row(dest, tile_offsets, TILEMAP_TILES_X, 2, tilemap->stride);
        
        /* Mirror all 16 pixel rows of this tile row */
        for (pr = 0; pr < TILEMAP_TILE_SIZE; pr++) {
            tilemap_mirror_full_row(vram_row + (uint16_t)pr);
        }
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05); outp(0x3CF, 0x00);
}

/* ============================================================================
 * SCROLL UPDATE (HORIZONTAL MODE)
 * ========================================================================= */

/*
 * Update scroll state and draw new tiles as needed.
 * Handles both horizontal (unlimited, circular) and vertical (limited) scrolling.
 */
void tilemap_update_scroll(retro_tilemap_t *tilemap)
{
    int16_t fine_x;
    int16_t fine_y;
    uint16_t new_vram_row;
    uint8_t old_buf_col;
    int16_t max_x, max_y;
    
    /* Bounds clamping */
    max_x = (tilemap->map_width - TILEMAP_VISIBLE_TILES_X) * 16;
    max_y = (tilemap->map_height - TILEMAP_VISIBLE_TILES_Y) * 16;
    
    if (tilemap->scroll_x < 0) tilemap->scroll_x = 0;
    if (tilemap->scroll_y < 0) tilemap->scroll_y = 0;
    if (tilemap->scroll_x > max_x) tilemap->scroll_x = max_x;
    if (tilemap->scroll_y > max_y) tilemap->scroll_y = max_y;
    
    /*
     * HORIZONTAL SCROLLING - CIRCULAR buffer (stride 84 allows this!)
     */
    fine_x = tilemap->scroll_x - tilemap->first_map_col * 16;
    
    /* Scrolling RIGHT */
    while (fine_x >= 16) {
        old_buf_col = tilemap->buf_col_0;
        tilemap->first_map_col++;
        tilemap->buf_col_0++;
        if (tilemap->buf_col_0 >= TILEMAP_TILES_X) tilemap->buf_col_0 = 0;
        fine_x -= 16;
        
        /* Draw new rightmost tile at the recycled buffer position */
        tilemap_draw_column(tilemap, tilemap->first_map_col + TILEMAP_TILES_X - 1, old_buf_col);
    }
    
    /* Scrolling LEFT */
    while (fine_x < 0) {
        tilemap->first_map_col--;
        if (tilemap->buf_col_0 == 0) tilemap->buf_col_0 = TILEMAP_TILES_X - 1;
        else tilemap->buf_col_0--;
        fine_x += 16;
        
        /* Draw new leftmost tile at buf_col_0 */
        tilemap_draw_column(tilemap, tilemap->first_map_col, tilemap->buf_col_0);
    }
    
    /*
     * VERTICAL SCROLLING - circular buffer with 64KB wrap
     */
    fine_y = tilemap->scroll_y - tilemap->first_map_row * 16;
    
    /* Scrolling DOWN */
    while (fine_y >= 16) {
        tilemap->first_map_row++;
        tilemap->buf_pixel_row += TILEMAP_TILE_SIZE;
        fine_y -= 16;
        
        /* Draw new bottom row */
        new_vram_row = tilemap->buf_pixel_row + (uint16_t)(TILEMAP_TILES_Y - 1) * TILEMAP_TILE_SIZE;
        tilemap_draw_row_at_vram(tilemap, tilemap->first_map_row + TILEMAP_TILES_Y - 1, new_vram_row);
    }
    
    /* Scrolling UP */
    while (fine_y < 0) {
        tilemap->first_map_row--;
        tilemap->buf_pixel_row -= TILEMAP_TILE_SIZE;
        fine_y += 16;
        
        /* Draw new top row */
        tilemap_draw_row_at_vram(tilemap, tilemap->first_map_row, tilemap->buf_pixel_row);
    }

    /* Capture normalized fine scroll offsets for consumers (0-15 pixels) */
    tilemap->tile_scroll_x = (uint8_t)fine_x;
    tilemap->tile_scroll_y = (uint8_t)fine_y;
}
