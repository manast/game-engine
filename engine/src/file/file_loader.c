/*
 * file_loader.c - Binary asset file loader for DOS
 * 
 * Implements disk loading of Mode X tile/sprite data directly to VRAM.
 * Uses standard C file I/O which Open Watcom maps to DOS int 21h.
 */

#include "retro/file_loader.h"
#include <stdio.h>
#include <dos.h>
#include <conio.h>

/* VGA ports */
#define VGA_SEQ_INDEX       0x3C4
#define VGA_SEQ_DATA        0x3C5
#define VGA_DAC_WRITE_INDEX 0x3C8
#define VGA_DAC_DATA        0x3C9

/* Sequencer registers */
#define SEQ_MAP_MASK        0x02

/* VRAM segment */
#define VRAM_SEGMENT        0xA000

/* Bytes per 16x16 asset (Color0 format) */
#define BYTES_PER_TILE      256
#define BYTES_PER_PLANE     64   /* 16 rows × 4 bytes per row */

/*============================================================================
 * BASIC FILE OPERATIONS
 *============================================================================*/

file_load_error_t file_get_size(const char *filename, uint32_t *size)
{
    FILE *fp;
    
    fp = fopen(filename, "rb");
    if (!fp) {
        return FILE_LOAD_ERR_OPEN;
    }
    
    /* Seek to end to get size */
    fseek(fp, 0, SEEK_END);
    *size = (uint32_t)ftell(fp);
    fclose(fp);
    
    return FILE_LOAD_OK;
}

file_load_error_t file_load_raw(const char *filename,
                                void *buffer,
                                uint32_t buffer_size,
                                uint32_t *bytes_read)
{
    FILE *fp;
    uint32_t file_size;
    uint32_t to_read;
    
    fp = fopen(filename, "rb");
    if (!fp) {
        return FILE_LOAD_ERR_OPEN;
    }
    
    /* Get file size */
    fseek(fp, 0, SEEK_END);
    file_size = (uint32_t)ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    /* Determine how much to read */
    to_read = (file_size < buffer_size) ? file_size : buffer_size;
    
    /* Read data */
    *bytes_read = (uint32_t)fread(buffer, 1, to_read, fp);
    fclose(fp);
    
    if (*bytes_read != to_read) {
        return FILE_LOAD_ERR_READ;
    }
    
    return FILE_LOAD_OK;
}

/*============================================================================
 * PALETTE LOADING
 *============================================================================*/

file_load_error_t file_load_palette(const char *filename,
                                    uint8_t first_color,
                                    uint16_t num_colors)
{
    FILE *fp;
    uint16_t i;
    uint8_t r, g, b;
    
    fp = fopen(filename, "rb");
    if (!fp) {
        return FILE_LOAD_ERR_OPEN;
    }
    
    /* Read from start of file, write to DAC starting at first_color */
    /* (The file contains its own palette data, we're placing it at first_color) */
    
    /* Write to DAC starting at first_color */
    outp(VGA_DAC_WRITE_INDEX, first_color);
    
    for (i = 0; i < num_colors; i++) {
        if (fread(&r, 1, 1, fp) != 1) break;
        if (fread(&g, 1, 1, fp) != 1) break;
        if (fread(&b, 1, 1, fp) != 1) break;
        
        outp(VGA_DAC_DATA, r);
        outp(VGA_DAC_DATA, g);
        outp(VGA_DAC_DATA, b);
    }
    
    fclose(fp);
    return FILE_LOAD_OK;
}

file_load_error_t file_load_palette_to_ram(const char *filename,
                                           uint8_t *palette_buf,
                                           uint16_t num_colors)
{
    FILE *fp;
    size_t bytes_to_read;
    size_t bytes_read;
    
    fp = fopen(filename, "rb");
    if (!fp) {
        return FILE_LOAD_ERR_OPEN;
    }
    
    bytes_to_read = (size_t)num_colors * 3;
    bytes_read = fread(palette_buf, 1, bytes_to_read, fp);
    fclose(fp);
    
    if (bytes_read != bytes_to_read) {
        return FILE_LOAD_ERR_READ;
    }
    
    return FILE_LOAD_OK;
}

file_load_error_t file_load_palette_auto(const char *filename,
                                         uint8_t *palette_buf,
                                         uint16_t *num_colors)
{
    FILE *fp;
    uint32_t file_size;
    size_t bytes_read;
    
    fp = fopen(filename, "rb");
    if (!fp) {
        return FILE_LOAD_ERR_OPEN;
    }
    
    /* Get file size */
    fseek(fp, 0, SEEK_END);
    file_size = (uint32_t)ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    /* Calculate color count (3 bytes per color, max 256 colors) */
    *num_colors = (uint16_t)(file_size / 3);
    if (*num_colors > 256) {
        *num_colors = 256;
    }
    if (*num_colors == 0) {
        fclose(fp);
        return FILE_LOAD_ERR_SIZE;
    }
    
    /* Read palette data */
    bytes_read = fread(palette_buf, 1, (size_t)(*num_colors) * 3, fp);
    fclose(fp);
    
    if (bytes_read != (size_t)(*num_colors) * 3) {
        return FILE_LOAD_ERR_READ;
    }
    
    return FILE_LOAD_OK;
}

/*============================================================================
 * VRAM UPLOAD HELPERS
 *============================================================================*/

/*
 * Set Map Mask to enable specific plane(s) for writing.
 */
static void set_map_mask(uint8_t mask)
{
    outp(VGA_SEQ_INDEX, SEQ_MAP_MASK);
    outp(VGA_SEQ_DATA, mask);
}

/*
 * Upload a single 16x16 tile/sprite to VRAM in PACKED format.
 * 
 * Source format: 256 bytes = row-major [row][col] (same as C arrays)
 * Destination: 64 bytes (4 bytes/row × 16 rows) in each plane
 * 
 * For packed cache, all 64 bytes per plane are contiguous.
 * This converts from row-major to planar during upload.
 */
static void upload_asset_packed(uint8_t __far *vram_base,
                               uint16_t vram_offset,
                               const uint8_t *asset_data)
{
    uint8_t plane;
    uint16_t row;
    uint8_t __far *dst;
    
    for (plane = 0; plane < 4; plane++) {
        /* Enable this plane only */
        set_map_mask(1 << plane);
        
        /* Destination: same VRAM offset, different plane */
        dst = vram_base + vram_offset;
        
        /* Copy 16 rows, 4 bytes each */
        for (row = 0; row < 16; row++) {
            /* Extract pixels for this plane from row-major source */
            /* plane 0 = cols 0,4,8,12; plane 1 = cols 1,5,9,13; etc. */
            dst[0] = asset_data[row * 16 + plane + 0];   /* col plane+0 */
            dst[1] = asset_data[row * 16 + plane + 4];   /* col plane+4 */
            dst[2] = asset_data[row * 16 + plane + 8];   /* col plane+8 */
            dst[3] = asset_data[row * 16 + plane + 12];  /* col plane+12 */
            dst += 4;
        }
    }
}

/*
 * Upload a single 16x16 tile/sprite to VRAM in STRIDED format.
 * 
 * Source format: 256 bytes = row-major [row][col] (same as C arrays)
 * Destination: 4 bytes per row, rows separated by stride
 * 
 * For strided cache (vertical scroller), each row is spaced by stride.
 * This converts from row-major to planar during upload.
 */
static void upload_asset_strided(uint8_t __far *vram_base,
                                uint16_t vram_offset,
                                const uint8_t *asset_data,
                                uint16_t stride)
{
    uint8_t plane;
    uint16_t row;
    uint8_t __far *dst;
    
    for (plane = 0; plane < 4; plane++) {
        /* Enable this plane only */
        set_map_mask(1 << plane);
        
        /* Destination: starting at vram_offset, rows spaced by stride */
        dst = vram_base + vram_offset;
        
        /* Copy 16 rows, 4 bytes each */
        for (row = 0; row < 16; row++) {
            /* Extract pixels for this plane from row-major source */
            /* plane 0 = cols 0,4,8,12; plane 1 = cols 1,5,9,13; etc. */
            dst[0] = asset_data[row * 16 + plane + 0];   /* col plane+0 */
            dst[1] = asset_data[row * 16 + plane + 4];   /* col plane+4 */
            dst[2] = asset_data[row * 16 + plane + 8];   /* col plane+8 */
            dst[3] = asset_data[row * 16 + plane + 12];  /* col plane+12 */
            dst += stride;
        }
    }
}

/*============================================================================
 * TILE/SPRITE LOADING TO VRAM
 *============================================================================*/

file_load_error_t file_load_tiles_to_vram(const char *filename,
                                          uint16_t cache_offset,
                                          uint16_t tile_count,
                                          uint8_t strided,
                                          uint16_t stride)
{
    FILE *fp;
    uint8_t __far *vram;
    uint8_t tile_buffer[256];  /* One tile at a time */
    uint16_t tile;
    uint16_t vram_offset;
    
    fp = fopen(filename, "rb");
    if (!fp) {
        return FILE_LOAD_ERR_OPEN;
    }
    
    /* Get VRAM pointer */
    vram = (uint8_t __far *)MK_FP(VRAM_SEGMENT, 0);
    vram_offset = cache_offset;
    
    for (tile = 0; tile < tile_count; tile++) {
        /* Read one tile from disk */
        if (fread(tile_buffer, 1, BYTES_PER_TILE, fp) != BYTES_PER_TILE) {
            fclose(fp);
            return FILE_LOAD_ERR_READ;
        }
        
        /* Upload to VRAM */
        if (strided) {
            upload_asset_strided(vram, vram_offset, tile_buffer, stride);
            /* For strided, tiles are spaced horizontally by 4 bytes */
            vram_offset += 4;
        } else {
            upload_asset_packed(vram, vram_offset, tile_buffer);
            /* For packed, tiles are sequential at 64 bytes each */
            vram_offset += 64;
        }
    }
    
    fclose(fp);
    
    /* Restore all planes enabled */
    set_map_mask(0x0F);
    
    return FILE_LOAD_OK;
}

/*============================================================================
 * RAM → VRAM UPLOAD FUNCTIONS
 *============================================================================*/

/*
 * Upload a single sprite with palette remapping (packed format).
 */
static void upload_sprite_remapped_packed(uint8_t __far *vram_base,
                                          uint16_t vram_offset,
                                          const uint8_t *sprite_data,
                                          uint8_t palette_offset)
{
    uint8_t plane;
    uint16_t i;
    const uint8_t *src;
    uint8_t __far *dst;
    uint8_t pixel;
    
    for (plane = 0; plane < 4; plane++) {
        set_map_mask(1 << plane);
        src = sprite_data + (plane * BYTES_PER_PLANE);
        dst = vram_base + vram_offset;
        
        for (i = 0; i < BYTES_PER_PLANE; i++) {
            pixel = *src++;
            /* Remap: color 0 stays 0, others get offset */
            *dst++ = (pixel == 0) ? 0 : (pixel + palette_offset);
        }
    }
}

/*
 * Upload a single sprite with palette remapping (strided format).
 */
static void upload_sprite_remapped_strided(uint8_t __far *vram_base,
                                           uint16_t vram_offset,
                                           const uint8_t *sprite_data,
                                           uint8_t palette_offset,
                                           uint16_t stride)
{
    uint8_t plane;
    uint16_t row;
    const uint8_t *src;
    uint8_t __far *dst;
    uint16_t byte;
    uint8_t pixel;
    
    for (plane = 0; plane < 4; plane++) {
        set_map_mask(1 << plane);
        src = sprite_data + (plane * BYTES_PER_PLANE);
        dst = vram_base + vram_offset;
        
        for (row = 0; row < 16; row++) {
            for (byte = 0; byte < 4; byte++) {
                pixel = *src++;
                dst[byte] = (pixel == 0) ? 0 : (pixel + palette_offset);
            }
            dst += stride;
        }
    }
}

void vram_upload_sprites_color0(const uint8_t *ram_buffer,
                                uint16_t cache_offset,
                                uint16_t sprite_count,
                                uint8_t palette_offset,
                                uint8_t strided,
                                uint16_t stride)
{
    uint8_t __far *vram;
    uint16_t sprite;
    uint16_t vram_offset;
    const uint8_t *src;
    
    vram = (uint8_t __far *)MK_FP(VRAM_SEGMENT, 0);
    vram_offset = cache_offset;
    src = ram_buffer;
    
    for (sprite = 0; sprite < sprite_count; sprite++) {
        if (strided) {
            upload_sprite_remapped_strided(vram, vram_offset, src,
                                           palette_offset, stride);
        } else {
            upload_sprite_remapped_packed(vram, vram_offset, src,
                                          palette_offset);
        }
        
        src += BYTES_PER_TILE;
        vram_offset += strided ? 4 : 64;
    }
    
    set_map_mask(0x0F);
}

void vram_upload_tiles(const uint8_t *ram_buffer,
                       uint16_t cache_offset,
                       uint16_t tile_count,
                       uint8_t strided,
                       uint16_t stride)
{
    uint8_t __far *vram;
    uint16_t tile;
    uint16_t vram_offset;
    const uint8_t *src;

    vram = (uint8_t __far *)MK_FP(VRAM_SEGMENT, 0);
    vram_offset = cache_offset;
    src = ram_buffer;

    for (tile = 0; tile < tile_count; tile++) {
        if (strided) {
            upload_asset_strided(vram, vram_offset, src, stride);
        } else {
            upload_asset_packed(vram, vram_offset, src);
        }

        src += BYTES_PER_TILE;
        vram_offset += strided ? 4 : 64;
    }

    set_map_mask(0x0F);
}

/*============================================================================
 * FILE → VRAM DIRECT LOADING (no remapping, memory-efficient)
 *============================================================================*/

file_load_error_t file_load_sprites_color0_to_vram(const char *filename,
                                                   uint16_t cache_offset,
                                                   uint16_t sprite_count,
                                                   uint8_t strided,
                                                   uint16_t stride)
{
    FILE *fp;
    uint8_t __far *vram;
    uint8_t sprite_buffer[BYTES_PER_TILE];
    uint16_t sprite;
    uint16_t vram_offset;

    fp = fopen(filename, "rb");
    if (!fp) {
        return FILE_LOAD_ERR_OPEN;
    }

    vram = (uint8_t __far *)MK_FP(VRAM_SEGMENT, 0);
    vram_offset = cache_offset;

    for (sprite = 0; sprite < sprite_count; sprite++) {
        if (fread(sprite_buffer, 1, BYTES_PER_TILE, fp) != BYTES_PER_TILE) {
            fclose(fp);
            set_map_mask(0x0F);
            return FILE_LOAD_ERR_READ;
        }

        if (strided) {
            upload_sprite_remapped_strided(vram, vram_offset,
                                           sprite_buffer, 0, stride);
            vram_offset += 4;
        } else {
            upload_sprite_remapped_packed(vram, vram_offset,
                                          sprite_buffer, 0);
            vram_offset += BYTES_PER_PLANE;
        }
    }

    fclose(fp);
    set_map_mask(0x0F);
    return FILE_LOAD_OK;
}
