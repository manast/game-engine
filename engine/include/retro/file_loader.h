/*
 * file_loader.h - Binary asset file loader for DOS
 * 
 * Loads Mode X tile and sprite data from disk directly to VRAM cache.
 * Supports .bin files created by png2modex.py converter.
 * 
 * Binary formats:
 *   - 16x16 tiles: 256 row-major indexed pixels
 *   - 16x16 Color0 sprites: 4 planes x 64 bytes each
 *   - Color0 layout: [plane0:64][plane1:64][plane2:64][plane3:64]
 * 
 * Palette format (.pal):
 *   - 768 bytes (256 colors × 3 RGB components)
 *   - 6-bit VGA format (values 0-63)
 */
#ifndef RETRO_FILE_LOADER_H
#define RETRO_FILE_LOADER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Error codes */
typedef enum {
    FILE_LOAD_OK = 0,
    FILE_LOAD_ERR_OPEN,      /* Could not open file */
    FILE_LOAD_ERR_READ,      /* Read failed or incomplete */
    FILE_LOAD_ERR_MEMORY,    /* Buffer too small */
    FILE_LOAD_ERR_SIZE       /* File size doesn't match expected */
} file_load_error_t;

/*
 * Load a raw binary file into RAM buffer.
 * 
 * @param filename      Path to file
 * @param buffer        Destination buffer (must be pre-allocated)
 * @param buffer_size   Size of buffer in bytes
 * @param bytes_read    Output: actual bytes read
 * @return              Error code
 */
file_load_error_t file_load_raw(const char *filename,
                                void *buffer,
                                uint32_t buffer_size,
                                uint32_t *bytes_read);

/*
 * Load a VGA palette file (.pal) and set the DAC registers.
 * 
 * @param filename      Path to .pal file (768 bytes)
 * @param first_color   First DAC index to write (0-255)
 * @param num_colors    Number of colors to load (1-256)
 * @return              Error code
 */
file_load_error_t file_load_palette(const char *filename,
                                    uint8_t first_color,
                                    uint16_t num_colors);

/*
 * Load palette to RAM buffer instead of directly to DAC.
 * Useful for palette banking/manipulation.
 * 
 * @param filename      Path to .pal file
 * @param palette_buf   Output buffer (num_colors * 3 bytes)
 * @param num_colors    Number of colors to load
 * @return              Error code
 */
file_load_error_t file_load_palette_to_ram(const char *filename,
                                           uint8_t *palette_buf,
                                           uint16_t num_colors);

/*
 * Load palette to RAM buffer with automatic size detection.
 * Determines color count from file size.
 * 
 * @param filename      Path to .pal file
 * @param palette_buf   Output buffer (must be at least 768 bytes for max 256 colors)
 * @param num_colors    Output: actual number of colors loaded
 * @return              Error code
 */
file_load_error_t file_load_palette_auto(const char *filename,
                                         uint8_t *palette_buf,
                                         uint16_t *num_colors);

/*
 * Load tile data directly to VRAM cache (Write Mode 0).
 * Each tile is 256 row-major indexed pixels.
 * 
 * For packed cache (horizontal scroller):
 *   tiles are stored sequentially at cache_offset
 * 
 * For strided cache (vertical scroller):
 *   tiles are spaced by screen_stride between rows
 * 
 * @param filename      Path to .bin file
 * @param cache_offset  VRAM offset where first tile starts
 * @param tile_count    Number of 16x16 tiles to load
 * @param strided       0=packed, 1=strided (uses stride parameter)
 * @param stride        Screen stride (only used if strided=1)
 * @return              Error code
 */
file_load_error_t file_load_tiles_to_vram(const char *filename,
                                          uint16_t cache_offset,
                                          uint16_t tile_count,
                                          uint8_t strided,
                                          uint16_t stride);

/*
 * Load Color0 format sprites directly from disk to VRAM cache.
 * No palette remapping - use for memory-constrained situations.
 * 
 * @param filename        Path to .bin file
 * @param cache_offset    VRAM offset where first sprite starts
 * @param sprite_count    Number of 16x16 sprites to load
 * @param strided         0=packed, 1=strided
 * @param stride          Screen stride (only used if strided=1)
 * @return                Error code
 */
file_load_error_t file_load_sprites_color0_to_vram(const char *filename,
                                                   uint16_t cache_offset,
                                                   uint16_t sprite_count,
                                                   uint8_t strided,
                                                   uint16_t stride);

/*============================================================================
 * RAM → VRAM UPLOAD FUNCTIONS
 * 
 * For dynamic sheet management: load to RAM once, upload to VRAM as needed
 * with optional palette remapping. Useful when swapping sheets frequently.
 *============================================================================*/

/*
 * Upload sprites from RAM buffer to VRAM cache with palette remapping.
 * 
 * Color remapping: 0 stays 0 (transparent), others get offset added.
 * Use palette_offset=0 for no remapping.
 * 
 * @param ram_buffer      Plane-major source data (256 bytes per sprite)
 * @param cache_offset    VRAM offset where first sprite starts
 * @param sprite_count    Number of 16x16 sprites to upload
 * @param palette_offset  Palette bank offset (0 = no remap)
 * @param strided         0=packed, 1=strided
 * @param stride          Screen stride (only used if strided=1)
 */
void vram_upload_sprites_color0(const uint8_t *ram_buffer,
                                uint16_t cache_offset,
                                uint16_t sprite_count,
                                uint8_t palette_offset,
                                uint8_t strided,
                                uint16_t stride);

/*
 * Upload tiles from RAM buffer to VRAM cache (no remapping needed).
 * 
 * @param ram_buffer      Row-major source data (256 bytes per tile)
 * @param cache_offset    VRAM offset where first tile starts
 * @param tile_count      Number of 16x16 tiles to upload
 * @param strided         0=packed, 1=strided
 * @param stride          Screen stride (only used if strided=1)
 */
void vram_upload_tiles(const uint8_t *ram_buffer,
                       uint16_t cache_offset,
                       uint16_t tile_count,
                       uint8_t strided,
                       uint16_t stride);

/*
 * Get file size without loading.
 * 
 * @param filename      Path to file
 * @param size          Output: file size in bytes
 * @return              Error code
 */
file_load_error_t file_get_size(const char *filename, uint32_t *size);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_FILE_LOADER_H */
