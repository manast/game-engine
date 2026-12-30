/*
 * modex_tilemap.c - Mode X tilemap implementation
 */

#include "retro/modex_tilemap.h"
#include "retro/modex_blit.h"
#include "retro/modex_sprite_blit.h"
#include "retro/pageflip.h"
#include "retro/vga.h"
#include <conio.h>
#include <string.h>

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/* Temporary tile offset arrays (static to avoid stack allocation) */
static uint16_t s_row_tile_offsets[32];    /* Up to 32 tiles per row */
static uint16_t s_col_tile_offsets[32];    /* Up to 32 tiles per column */
#define ANIMATION_COPY_BATCH_SIZE 64
static modex_tile_copy_desc_t
    s_animation_copy_descs[ANIMATION_COPY_BATCH_SIZE];

static uint16_t resolve_tile_source(const retro_modex_tilemap_t *tm,
                                    uint8_t tile_index)
{
    uint8_t animation_slot = tm->tile_animation_lookup[tile_index];

    if (animation_slot != 0) {
        return retro_modex_tilemap_get_tile_animation_source(tm, tile_index);
    }

    if (tm->tile_offsets != (const uint16_t *)0) {
        return tm->tile_offsets[tile_index];
    }

    if (tm->screen_stride >= 256) {
        return tm->tile_cache_addr + (tile_index * 4);
    }
    return tm->tile_cache_addr + tile_index * tm->tile_stride;
}

static int16_t calculate_max_scroll(uint16_t map_tiles,
                                    uint8_t tile_size,
                                    uint16_t screen_size)
{
    int32_t maximum = (int32_t)map_tiles * tile_size - screen_size;

    if (maximum <= 0) return 0;
    if (maximum > 32767L) return 32767;
    return (int16_t)maximum;
}

static int floor_tile_index(int16_t pixel, uint8_t tile_size)
{
    int32_t value = pixel;

    if (value >= 0) return (int)(value / tile_size);
    return -(int)((-value + tile_size - 1) / tile_size);
}

void retro_modex_tilemap_init(retro_modex_tilemap_t *tm,
                               const retro_modex_tilemap_config_t *config)
{
    /* Copy configuration */
    tm->map_width = config->map_width;
    tm->map_height = config->map_height;
    tm->tile_size = config->tile_size;
    tm->screen_width = config->screen_width;
    tm->screen_height = config->screen_height;
    tm->screen_stride = config->screen_stride;
    tm->tile_cache_addr = config->tile_cache_addr;
    tm->tile_stride = config->tile_stride;
    tm->tile_offsets = config->tile_offsets;
    tm->buffer_tiles_x = config->buffer_tiles_x;
    tm->primary_bytes = config->primary_bytes;
    tm->buffer_pixel_rows = config->buffer_pixel_rows;
    tm->vram_row_offset = config->vram_row_offset;
    tm->map_data = config->map_data;
    tm->padding_tile = 0;
    
    /* Initialize scroll to origin */
    tm->scroll_x = 0;
    tm->scroll_y = 0;
    
    /* Initialize previous scroll for streaming detection */
    tm->prev_scroll_x = 0;
    tm->prev_scroll_y = 0;
    
    /* Initialize tile streaming trackers */
    tm->prev_tile_x = 0;
    tm->prev_right_tile = (config->screen_width / config->tile_size);  /* e.g., 20 */
    tm->prev_tile_y = 0;
    tm->prev_bottom_tile = (config->screen_height / config->tile_size);
    
    /* Calculate max scroll */
    tm->max_scroll_x = calculate_max_scroll(
        config->map_width, config->tile_size, config->screen_width);
    tm->max_scroll_y = calculate_max_scroll(
        config->map_height, config->tile_size, config->screen_height);
    
    /* Initialize hardware scroll values */
    tm->hw_start_addr = 0;
    tm->hw_pel_pan = 0;

    /* No sprite sub-scroll by default */
    tm->sprite_subscroll_y = 0;
    
    /* No tiles streamed yet */
    tm->tiles_streamed = 0;

        memset(tm->tile_animation_lookup, 0,
            sizeof(tm->tile_animation_lookup));
        tm->tile_animation_count = 0;
        tm->animation_generation = 0;
        tm->animation_page_generation[0] = 0;
        tm->animation_page_generation[1] = 0;
        tm->animation_dirty_page[0] = 0;
        tm->animation_dirty_page[1] = 0;
    
    /* Initialize per-page tracking (for pageflip mode) */
    {
        int p;
        int right = (config->screen_width / config->tile_size);
        int bottom = (config->screen_height / config->tile_size);
        for (p = 0; p < 2; p++) {
            tm->prev_tile_x_page[p] = 0;
            tm->prev_right_tile_page[p] = right;
            tm->prev_tile_y_page[p] = 0;
            tm->prev_bottom_tile_page[p] = bottom;
            tm->prev_scroll_x_page[p] = 0;
            tm->prev_scroll_y_page[p] = 0;
            tm->tiles_streamed_page[p] = 0;
        }
    }
}

static void upload_tile_vram_internal(retro_modex_tilemap_t *tm,
                                      uint16_t cache_offset,
                                      const uint8_t tile_data[16][16],
                                      uint8_t palette_offset)
{
    uint16_t row, col;
    uint16_t row_stride;
    
    /* 
     * Tile storage depends on scroll mode:
     * - Interleaved cache (screen_stride >= 256): tiles use screen_stride for rows
     *   Tiles are placed side-by-side in cache region, each using 4 columns
     * - Packed cache (screen_stride < 256): tiles use packed 4-byte rows
     *   Tiles stored consecutively at tile_cache_addr
     */
    row_stride = (tm->screen_stride >= 256) ? tm->screen_stride : 4;

    for (row = 0; row < 16; row++) {
        for (col = 0; col < 16; col++) {
            uint8_t plane = col & 3;
            uint16_t byte_x = col >> 2;
            uint16_t addr = cache_offset + (row * row_stride) + byte_x;
            
            /* Select single plane for writing */
            outp(VGA_SEQ_INDEX, 0x02);
            outp(VGA_SEQ_DATA, 1 << plane);
            
            g_vram[addr] = (uint8_t)(tile_data[row][col] + palette_offset);
        }
    }
    
    /* Restore all planes enabled */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

void retro_modex_tilemap_upload_tile(retro_modex_tilemap_t *tm,
                                      uint8_t tile_index,
                                      const uint8_t tile_data[16][16])
{
    upload_tile_vram_internal(tm, resolve_tile_source(tm, tile_index),
                              tile_data, 0);
}

void retro_modex_tilemap_upload_tile_palette(retro_modex_tilemap_t *tm,
                                              uint8_t tile_index,
                                              const uint8_t tile_data[16][16],
                                              uint8_t palette_offset)
{
    upload_tile_vram_internal(tm, resolve_tile_source(tm, tile_index),
                              tile_data, palette_offset);
}

void retro_modex_tilemap_upload_tile_vram(retro_modex_tilemap_t *tm,
                                           uint16_t vram_offset,
                                           const uint8_t tile_data[16][16])
{
    upload_tile_vram_internal(tm, vram_offset, tile_data, 0);
}

void retro_modex_tilemap_upload_tile_vram_palette(
    retro_modex_tilemap_t *tm,
    uint16_t vram_offset,
    const uint8_t tile_data[16][16],
    uint8_t palette_offset)
{
    upload_tile_vram_internal(tm, vram_offset, tile_data, palette_offset);
}

/* Internal: Draw a single row of tiles */
static void draw_row_internal(retro_modex_tilemap_t *tm, int map_row,
                              uint16_t page_col, uint8_t no_mode)
{
    int x;
    int left_tile, right_tile, num_tiles;
    int buf_col;
    uint16_t dest_primary, dest_mirror;
    
    /* Calculate visible tile range */
    left_tile = tm->scroll_x >> 4;
    right_tile = (tm->scroll_x + tm->screen_width) >> 4;
    
    /* Clamp to map bounds */
    if (right_tile >= tm->map_width) right_tile = tm->map_width - 1;
    num_tiles = right_tile - left_tile + 1;
    if (num_tiles > 32) num_tiles = 32;  /* Safety clamp */
    
    /* Build tile offset array */
    for (x = 0; x < num_tiles; x++) {
        uint8_t tile_idx = tm->map_data[map_row * tm->map_width + left_tile + x];
        s_row_tile_offsets[x] = resolve_tile_source(tm, tile_idx);
    }
    
    /* Calculate buffer column (circular) */
    buf_col = left_tile % tm->buffer_tiles_x;
    
    /* Calculate buffer row for circular vertical buffer */
    /* map_row's pixel position wraps within buffer_pixel_rows */
    {
        uint16_t buf_pixel_y;
        if (tm->buffer_pixel_rows > 0) {
            buf_pixel_y = (map_row * tm->tile_size) % tm->buffer_pixel_rows;
        } else {
            buf_pixel_y = map_row * tm->tile_size;  /* No wrap - linear mode */
        }
    
        /* Draw to primary region (offset by vram_row_offset for split screen HUD) */
        dest_primary = page_col + buf_col * 4 + ((buf_pixel_y + tm->vram_row_offset) * tm->screen_stride);
    }
    
    /* Batch the complete row so VGA write mode is configured only once. */
    if (tm->screen_stride >= 256) {
        if (!no_mode) {
            modex_set_write_mode_1();
        }
        for (x = 0; x < num_tiles; x++) {
            uint16_t dest = dest_primary + (uint16_t)x * 4;
            modex_blit_tile_interleaved_no_mode(
                dest, s_row_tile_offsets[x], tm->screen_stride);
            if (tm->primary_bytes < tm->screen_stride) {
                modex_blit_tile_interleaved_no_mode(
                    dest + tm->primary_bytes,
                    s_row_tile_offsets[x], tm->screen_stride);
            }
        }
        if (!no_mode) {
            modex_restore_write_mode_0();
        }
    } else {
        modex_blit_row(dest_primary, s_row_tile_offsets, num_tiles, tm->screen_stride);
    }
    
    /* Draw to horizontal mirror region only if configured (horizontal scroll mode) */
    if (tm->primary_bytes < tm->screen_stride) {
        dest_mirror = dest_primary + tm->primary_bytes;
        if (tm->screen_stride < 256) {
            modex_blit_row(dest_mirror, s_row_tile_offsets, num_tiles, tm->screen_stride);
        }
    }
}

/* Internal: Draw a single column of tiles */
static void draw_column_internal(retro_modex_tilemap_t *tm, int map_col,
                                 int buf_col, uint16_t page_col,
                                 uint8_t no_mode)
{
    int y;
    int top_tile, bottom_tile, num_tiles;
    uint16_t dest_primary, dest_mirror;
    uint16_t base_x_offset;
    
    /* Calculate visible tile range */
    top_tile = tm->scroll_y >> 4;
    bottom_tile = (tm->scroll_y + tm->screen_height) >> 4;
    
    /* Clamp to map bounds */
    if (bottom_tile >= tm->map_height) bottom_tile = tm->map_height - 1;
    num_tiles = bottom_tile - top_tile + 1;
    if (num_tiles > 32) num_tiles = 32;  /* Safety clamp */
    
    /* Calculate X byte offset for this column */
    base_x_offset = page_col + buf_col * 4;

    /* A 256-row, 256-byte-stride buffer fills the 64K VGA aperture exactly.
     * The ASM blitter's 16-bit DI wrap therefore matches the tilemap ring. */
    if (tm->screen_stride == 256 && tm->buffer_pixel_rows == 256) {
        uint16_t buf_pixel_y;

        for (y = 0; y < num_tiles; y++) {
            uint8_t tile_idx = tm->map_data[(top_tile + y) * tm->map_width + map_col];
            s_col_tile_offsets[y] = resolve_tile_source(tm, tile_idx);
        }

        buf_pixel_y = (top_tile * tm->tile_size) % tm->buffer_pixel_rows;
        dest_primary = base_x_offset +
            ((buf_pixel_y + tm->vram_row_offset) * tm->screen_stride);
        if (no_mode) {
            modex_blit_column_interleaved_no_mode(dest_primary,
                                                  s_col_tile_offsets,
                                                  num_tiles, tm->screen_stride);
        } else {
            modex_blit_column_interleaved(dest_primary, s_col_tile_offsets,
                                          num_tiles, tm->screen_stride);
        }

        if (tm->primary_bytes < tm->screen_stride) {
            dest_mirror = dest_primary + tm->primary_bytes;
            if (no_mode) {
                modex_blit_column_interleaved_no_mode(dest_mirror,
                                                      s_col_tile_offsets,
                                                      num_tiles, tm->screen_stride);
            } else {
                modex_blit_column_interleaved(dest_mirror, s_col_tile_offsets,
                                              num_tiles, tm->screen_stride);
            }
        }
        return;
    }
    
    /* Circular buffer mode: draw tiles one-by-one with wrap */
    if (tm->buffer_pixel_rows > 0) {
        for (y = 0; y < num_tiles; y++) {
            int map_row = top_tile + y;
            uint8_t tile_idx = tm->map_data[map_row * tm->map_width + map_col];
            uint16_t tile_src;
            uint16_t buf_pixel_y;
            
            tile_src = resolve_tile_source(tm, tile_idx);
            
            /* Calculate wrapped Y position for this tile (offset for split screen HUD) */
            buf_pixel_y = (map_row * tm->tile_size) % tm->buffer_pixel_rows;
            dest_primary = base_x_offset + ((buf_pixel_y + tm->vram_row_offset) * tm->screen_stride);
            
            /* Draw single tile - use interleaved blitter for wide stride */
            if (tm->screen_stride >= 256) {
                if (no_mode) {
                    modex_blit_tile_interleaved_no_mode(dest_primary, tile_src,
                                                        tm->screen_stride);
                } else {
                    modex_blit_tile_interleaved(dest_primary, tile_src,
                                                tm->screen_stride);
                }
            } else {
                modex_blit_tile(dest_primary, tile_src, tm->screen_stride);
            }
            
            /* Horizontal mirror region if configured */
            if (tm->primary_bytes < tm->screen_stride) {
                dest_mirror = dest_primary + tm->primary_bytes;
                if (tm->screen_stride >= 256) {
                    if (no_mode) {
                        modex_blit_tile_interleaved_no_mode(dest_mirror, tile_src,
                                                            tm->screen_stride);
                    } else {
                        modex_blit_tile_interleaved(dest_mirror, tile_src,
                                                    tm->screen_stride);
                    }
                } else {
                    modex_blit_tile(dest_mirror, tile_src, tm->screen_stride);
                }
            }
        }
    } else {
        /* Linear mode: use batch blitter for speed (or tile-by-tile for interleaved) */
        for (y = 0; y < num_tiles; y++) {
            uint8_t tile_idx = tm->map_data[(top_tile + y) * tm->map_width + map_col];
            s_col_tile_offsets[y] = resolve_tile_source(tm, tile_idx);
        }
        
        dest_primary = base_x_offset + ((top_tile * tm->tile_size + tm->vram_row_offset) * tm->screen_stride);
        
        /* Batch the complete column when no circular split is required. */
        if (tm->screen_stride >= 256) {
            if (no_mode) {
                modex_blit_column_interleaved_no_mode(dest_primary,
                                                      s_col_tile_offsets,
                                                      num_tiles, tm->screen_stride);
            } else {
                modex_blit_column_interleaved(dest_primary, s_col_tile_offsets,
                                              num_tiles, tm->screen_stride);
            }
        } else {
            modex_blit_column(dest_primary, s_col_tile_offsets, num_tiles, tm->screen_stride);
        }
        
        /* Mirror region if configured */
        if (tm->primary_bytes < tm->screen_stride) {
            dest_mirror = dest_primary + tm->primary_bytes;
            if (tm->screen_stride >= 256) {
                if (no_mode) {
                    modex_blit_column_interleaved_no_mode(dest_mirror,
                                                          s_col_tile_offsets,
                                                          num_tiles,
                                                          tm->screen_stride);
                } else {
                    modex_blit_column_interleaved(dest_mirror,
                                                  s_col_tile_offsets,
                                                  num_tiles,
                                                  tm->screen_stride);
                }
            } else {
                modex_blit_column(dest_mirror, s_col_tile_offsets, num_tiles, tm->screen_stride);
            }
        }
    }
}

void retro_modex_tilemap_draw_initial(retro_modex_tilemap_t *tm)
{
    int y;
    int top_tile, bottom_tile;
    
    top_tile = tm->scroll_y >> 4;
    bottom_tile = (tm->scroll_y + tm->screen_height) >> 4;
    if (bottom_tile >= tm->map_height) bottom_tile = tm->map_height - 1;
    
    /* Update bottom tile tracker */
    tm->prev_bottom_tile = bottom_tile;
    
    /* Draw all visible rows */
    for (y = top_tile; y <= bottom_tile; y++) {
        draw_row_internal(tm, y, 0, 0);
    }
}

void retro_modex_tilemap_set_scroll(retro_modex_tilemap_t *tm,
                                     int16_t scroll_x, int16_t scroll_y)
{
    /* Clamp scroll values */
    if (scroll_x < 0) scroll_x = 0;
    if (scroll_x > tm->max_scroll_x) scroll_x = tm->max_scroll_x;
    if (scroll_y < 0) scroll_y = 0;
    if (scroll_y > tm->max_scroll_y) scroll_y = tm->max_scroll_y;
    
    tm->scroll_x = scroll_x;
    tm->scroll_y = scroll_y;
    
    /* Compute hardware scroll values */
    {
        int buf_pixel_x = scroll_x % (tm->buffer_tiles_x * tm->tile_size);
        uint16_t byte_x = buf_pixel_x >> 2;
        uint16_t buf_pixel_y;
        
        /* Wrap Y within circular buffer if configured */
        if (tm->buffer_pixel_rows > 0) {
            buf_pixel_y = scroll_y % tm->buffer_pixel_rows;
        } else {
            buf_pixel_y = scroll_y;  /* No wrap - linear mode */
        }
        
        tm->hw_pel_pan = buf_pixel_x & 3;
        tm->hw_start_addr = ((buf_pixel_y + tm->vram_row_offset) * tm->screen_stride) + byte_x;
    }
}

void retro_modex_tilemap_set_window_origin(retro_modex_tilemap_t *tm,
                                            int16_t origin_x,
                                            int16_t origin_y)
{
    if (!tm) return;
    tm->scroll_x = origin_x;
    tm->scroll_y = origin_y;
}

void retro_modex_tilemap_set_padding_tile(retro_modex_tilemap_t *tm,
                                           uint8_t tile_index)
{
    if (!tm) return;
    tm->padding_tile = tile_index;
}

void retro_modex_tilemap_set_scroll_fixed(retro_modex_tilemap_t *tm,
                                           int32_t scroll_x_fp, int32_t scroll_y_fp)
{
    int16_t scroll_x = (int16_t)(scroll_x_fp >> 8);
    int16_t scroll_y = (int16_t)(scroll_y_fp >> 8);
    int8_t subscroll_y = 0;

    if (scroll_x < 0) scroll_x = 0;
    if (scroll_y < 0) scroll_y = 0;

    retro_modex_tilemap_set_scroll(tm, scroll_x, scroll_y);

    /* Phase-aligned sprite sub-scroll: only when scroll didn't advance */
    if (scroll_y == tm->prev_scroll_y) {
        subscroll_y = -1;
    }

    /* Disable sub-scroll at bounds to prevent jitter */
    if (scroll_y <= 0 || scroll_y >= tm->max_scroll_y) {
        subscroll_y = 0;
    }

    tm->sprite_subscroll_y = subscroll_y;
}

void retro_modex_tilemap_set_sprite_subscroll(retro_modex_tilemap_t *tm,
                                               int8_t subscroll_y)
{
    tm->sprite_subscroll_y = subscroll_y;
}

void retro_modex_tilemap_get_scroll(const retro_modex_tilemap_t *tm,
                                     int16_t *scroll_x, int16_t *scroll_y)
{
    *scroll_x = tm->scroll_x;
    *scroll_y = tm->scroll_y;
}

void retro_modex_tilemap_get_max_scroll(const retro_modex_tilemap_t *tm,
                                         int16_t *max_x, int16_t *max_y)
{
    *max_x = tm->max_scroll_x;
    *max_y = tm->max_scroll_y;
}

void retro_modex_tilemap_apply_scroll(const retro_modex_tilemap_t *tm)
{
    retro_vga_set_scroll_modex(tm->hw_start_addr, tm->hw_pel_pan);
}

void retro_modex_tilemap_stream_tiles(retro_modex_tilemap_t *tm)
{
    int tile_x, tile_y;
    int right_tile, bottom_tile;
    
    tile_x = tm->scroll_x >> 4;
    tile_y = tm->scroll_y >> 4;
    right_tile = (tm->scroll_x + tm->screen_width) >> 4;
    bottom_tile = (tm->scroll_y + tm->screen_height) >> 4;
    
    /* Horizontal streaming */
    /* Scrolling right - new columns appear on right */
    while (tm->prev_right_tile < right_tile) {
        tm->prev_right_tile++;
        if (tm->prev_right_tile < tm->map_width) {
            int buf_col = tm->prev_right_tile % tm->buffer_tiles_x;
            draw_column_internal(tm, tm->prev_right_tile, buf_col, 0, 0);
            tm->tiles_streamed = 1;
        }
    }
    /* Scrolling left - new columns appear on left */
    while (tm->prev_tile_x > tile_x) {
        tm->prev_tile_x--;
        if (tm->prev_tile_x >= 0) {
            int buf_col = tm->prev_tile_x % tm->buffer_tiles_x;
            draw_column_internal(tm, tm->prev_tile_x, buf_col, 0, 0);
            tm->tiles_streamed = 1;
        }
    }
    /* Update trackers */
    if (tile_x > tm->prev_tile_x) tm->prev_tile_x = tile_x;
    if (right_tile < tm->prev_right_tile) tm->prev_right_tile = right_tile;
    
    /* Vertical streaming */
    /* Scrolling down - new rows appear at bottom */
    while (tm->prev_bottom_tile < bottom_tile) {
        tm->prev_bottom_tile++;
        if (tm->prev_bottom_tile < tm->map_height) {
            draw_row_internal(tm, tm->prev_bottom_tile, 0, 0);
            tm->tiles_streamed = 1;
        }
    }
    /* Scrolling up - new rows appear at top */
    while (tm->prev_tile_y > tile_y) {
        tm->prev_tile_y--;
        if (tm->prev_tile_y >= 0) {
            draw_row_internal(tm, tm->prev_tile_y, 0, 0);
            tm->tiles_streamed = 1;
        }
    }
    /* Update trackers */
    if (tile_y > tm->prev_tile_y) tm->prev_tile_y = tile_y;
    if (bottom_tile < tm->prev_bottom_tile) tm->prev_bottom_tile = bottom_tile;
}

void retro_modex_tilemap_update(retro_modex_tilemap_t *tm,
                                 int16_t scroll_x, int16_t scroll_y)
{
    retro_modex_tilemap_set_scroll(tm, scroll_x, scroll_y);
}

uint8_t retro_modex_tilemap_get_tile(const retro_modex_tilemap_t *tm,
                                      uint16_t tile_x, uint16_t tile_y)
{
    if (tile_x >= tm->map_width || tile_y >= tm->map_height) {
        return 0;
    }
    return tm->map_data[tile_y * tm->map_width + tile_x];
}

void retro_modex_tilemap_set_tile(retro_modex_tilemap_t *tm,
                                   uint16_t tile_x, uint16_t tile_y,
                                   uint8_t tile_index)
{
    if (tile_x >= tm->map_width || tile_y >= tm->map_height) {
        return;
    }
    /* Cast away const for dynamic map modification */
    ((uint8_t *)tm->map_data)[tile_y * tm->map_width + tile_x] = tile_index;
}

/*
 * Calculate VRAM address for a sprite at world position.
 * 
 * The tilemap uses a circular buffer with CRTC Start Address for scrolling.
 * With mirrored stride (168 bytes = 84 primary + 84 mirror), the VGA reads
 * linearly and can span both regions. Sprites must be drawn at the byte
 * position the VGA will actually READ for that screen position.
 */
uint16_t retro_modex_tilemap_calc_sprite_vram(const retro_modex_tilemap_t *tm,
                                               int16_t world_x, int16_t world_y,
                                               uint8_t *x_offset)
{
    int16_t screen_x;
    int16_t crtc_byte_x;
    int16_t sprite_byte;
    int16_t buffer_width_px;
    
    /* Screen position of sprite */
    screen_x = world_x - tm->scroll_x;
    
    /* Buffer width in pixels */
    buffer_width_px = tm->buffer_tiles_x * tm->tile_size;
    
    /* CRTC Start byte (same calculation as hw_start_addr) */
    crtc_byte_x = (tm->scroll_x % buffer_width_px) >> 2;
    
    /* 
     * Sprite position compensation for Hardware Pel Pan.
     * The hardware shifts the entire screen LEFT by hw_pel_pan (0-3 pixels).
     * To keep the sprite visually fixed on the screen pixels, we must 
     * draw it RIGHT by the same amount in the buffer.
     */
    screen_x += tm->hw_pel_pan;
    
    /* Sprite position = CRTC start + screen offset */
    sprite_byte = crtc_byte_x + (screen_x >> 2);
    
    /* No wrapping needed - VGA reads linearly across primary+mirror */
    /* sprite_byte can be 0-167 (full stride) */
    
    /* Sub-pixel offset within the 4-pixel group */
    *x_offset = screen_x & 3;
    
    /* Y uses world_y directly - apply sprite sub-scroll and vram_row_offset */
    {
        int32_t y = (int32_t)world_y + tm->sprite_subscroll_y + tm->vram_row_offset;
        if (y < tm->vram_row_offset) y = tm->vram_row_offset;
        return (uint16_t)(y * tm->screen_stride + sprite_byte);
    }
}

void retro_modex_tilemap_calc_sprite_vram_quads(const retro_modex_tilemap_t *tm,
                                                int16_t world_x, int16_t world_y,
                                                uint16_t vram_out[4],
                                                uint8_t x_offset_out[4])
{
    int q;
    for (q = 0; q < 4; q++) {
        int16_t qx = world_x + ((q & 1) * 16);
        int16_t qy = world_y + ((q >> 1) * 16);
        vram_out[q] = retro_modex_tilemap_calc_sprite_vram(tm, qx, qy, &x_offset_out[q]);
    }
}

uint16_t retro_modex_tilemap_calc_sprite_vram_screen(const retro_modex_tilemap_t *tm,
                                                      int16_t screen_x, int16_t screen_y,
                                                      uint8_t *x_offset)
{
    uint32_t vram_addr;
    uint16_t x_with_pan;

    /*
     * For screen-coordinate sprites, derive position from hw_start_addr.
     * hw_start_addr is the VRAM offset where the VGA begins reading the top-left
     * of the visible screen. We add screen offsets in VRAM space, including
     * horizontal pel pan, then wrap within the circular buffer.
     */

    /* Include pel pan so screen-aligned sprites stay stable during fine scroll */
    x_with_pan = (uint16_t)screen_x + tm->hw_pel_pan;

    /* Base address is current CRTC start */
    {
        int32_t y = (int32_t)screen_y + tm->sprite_subscroll_y;
        if (y < 0) y = 0;
        vram_addr = (uint32_t)tm->hw_start_addr
              + (uint32_t)y * tm->screen_stride
              + (uint32_t)(x_with_pan >> 2);
    }

    /* Wrap within scroll buffer if configured (offset-aware) */
    if (tm->buffer_pixel_rows > 0) {
        uint32_t buffer_start = (uint32_t)tm->vram_row_offset * tm->screen_stride;
        uint32_t buffer_bytes = (uint32_t)tm->buffer_pixel_rows * tm->screen_stride;
        if (buffer_bytes > 0) {
            vram_addr = buffer_start + ((vram_addr - buffer_start) % buffer_bytes);
        }
    }

    /* Sub-pixel offset (0-3) */
    *x_offset = x_with_pan & 3;

    return (uint16_t)vram_addr;
}

uint8_t retro_modex_tilemap_tiles_streamed(const retro_modex_tilemap_t *tm)
{
    return tm->tiles_streamed;
}

void retro_modex_tilemap_commit_frame(retro_modex_tilemap_t *tm)
{
    /* Save current scroll for next frame's comparison */
    tm->prev_scroll_x = tm->scroll_x;
    tm->prev_scroll_y = tm->scroll_y;
    
    /* Reset tiles_streamed flag for next frame */
    tm->tiles_streamed = 0;
}

/*============================================================================
 * PAGE-FLIP AWARE API
 *============================================================================*/

/*
 * Internal helper: Stream tiles using given trackers and page column offset.
 * 
 * This is the core streaming logic shared between single-page and pageflip modes.
 * It compares current scroll position against the given tracker state to determine
 * which tile rows/columns need drawing, and writes to the given page_col offset.
 */
static void stream_tiles_internal(retro_modex_tilemap_t *tm,
                                   uint16_t page_col,
                                   int16_t old_scroll_x, int16_t old_scroll_y,
                                   int16_t new_scroll_x, int16_t new_scroll_y,
                                   int16_t *p_prev_tile_x, int16_t *p_prev_right_tile,
                                   int16_t *p_prev_tile_y, int16_t *p_prev_bottom_tile,
                                   uint8_t *p_tiles_streamed,
                                   uint8_t no_mode)
{
    int tile_x, tile_y;
    int right_tile, bottom_tile;
    
    /* Temporarily set scroll for draw calculations */
    int16_t save_sx = tm->scroll_x;
    int16_t save_sy = tm->scroll_y;
    tm->scroll_x = new_scroll_x;
    tm->scroll_y = new_scroll_y;
    
    tile_x = new_scroll_x >> 4;
    tile_y = new_scroll_y >> 4;
    right_tile = (new_scroll_x + tm->screen_width) >> 4;
    bottom_tile = (new_scroll_y + tm->screen_height) >> 4;
    
    /* Horizontal streaming */
    while (*p_prev_right_tile < right_tile) {
        (*p_prev_right_tile)++;
        if (*p_prev_right_tile < tm->map_width) {
            int buf_col = *p_prev_right_tile % tm->buffer_tiles_x;
            draw_column_internal(tm, *p_prev_right_tile, buf_col,
                                 page_col, no_mode);
            *p_tiles_streamed = 1;
        }
    }
    while (*p_prev_tile_x > tile_x) {
        (*p_prev_tile_x)--;
        if (*p_prev_tile_x >= 0) {
            int buf_col = *p_prev_tile_x % tm->buffer_tiles_x;
            draw_column_internal(tm, *p_prev_tile_x, buf_col,
                                 page_col, no_mode);
            *p_tiles_streamed = 1;
        }
    }
    if (tile_x > *p_prev_tile_x) *p_prev_tile_x = tile_x;
    if (right_tile < *p_prev_right_tile) *p_prev_right_tile = right_tile;
    
    /* Vertical streaming */
    while (*p_prev_bottom_tile < bottom_tile) {
        (*p_prev_bottom_tile)++;
        if (*p_prev_bottom_tile < tm->map_height) {
            draw_row_internal(tm, *p_prev_bottom_tile, page_col, no_mode);
            *p_tiles_streamed = 1;
        }
    }
    while (*p_prev_tile_y > tile_y) {
        (*p_prev_tile_y)--;
        if (*p_prev_tile_y >= 0) {
            draw_row_internal(tm, *p_prev_tile_y, page_col, no_mode);
            *p_tiles_streamed = 1;
        }
    }
    if (tile_y > *p_prev_tile_y) *p_prev_tile_y = tile_y;
    if (bottom_tile < *p_prev_bottom_tile) *p_prev_bottom_tile = bottom_tile;
    
    /* Restore scroll (caller manages global scroll state) */
    tm->scroll_x = save_sx;
    tm->scroll_y = save_sy;
}

void retro_modex_tilemap_draw_initial_page(retro_modex_tilemap_t *tm,
                                            int page,
                                            const struct retro_pageflip_s *pf)
{
    int y;
    int top_tile, bottom_tile;
    uint16_t page_col = retro_pageflip_get_page_col(
        (const retro_pageflip_t *)pf, page);
    int p = page & 1;

    top_tile = tm->scroll_y >> 4;
    bottom_tile = (tm->scroll_y + tm->screen_height) >> 4;
    if (bottom_tile >= tm->map_height) bottom_tile = tm->map_height - 1;

    /* Draw all visible rows in one Write Mode 1 session. */
    modex_set_write_mode_1();
    for (y = top_tile; y <= bottom_tile; y++) {
        draw_row_internal(tm, y, page_col, 1);
    }
    modex_restore_write_mode_0();

    /* Initialize per-page trackers to current state */
    tm->prev_tile_x_page[p] = tm->scroll_x >> 4;
    tm->prev_right_tile_page[p] = (tm->scroll_x + tm->screen_width) >> 4;
    tm->prev_tile_y_page[p] = top_tile;
    tm->prev_bottom_tile_page[p] = bottom_tile;
    tm->prev_scroll_x_page[p] = tm->scroll_x;
    tm->prev_scroll_y_page[p] = tm->scroll_y;
    tm->tiles_streamed_page[p] = 0;
    tm->animation_dirty_page[p] = 0;
    tm->animation_page_generation[p] = tm->animation_generation;
}

uint8_t retro_modex_tilemap_draw_window_region_page(
    retro_modex_tilemap_t *tm,
    int page,
    const struct retro_pageflip_s *pf,
    int16_t map_tile_x,
    int16_t map_tile_y,
    uint16_t dest_x_bytes,
    uint16_t dest_y_rows,
    uint8_t tile_columns,
    uint8_t tile_rows)
{
    uint8_t local_row;
    uint8_t local_col;
    uint16_t primary_width;
    uint16_t region_width;
    uint16_t region_height;
    uint16_t page_col;
    uint16_t dest;

    if (!tm || !pf || !tm->map_data ||
        tm->tile_size != 16 || tm->screen_stride != pf->screen_stride ||
        pf->buffer_rows == 0 || tile_columns == 0 || tile_rows == 0 ||
        tile_columns > 32 || tile_rows > 32) {
        return 0;
    }

    primary_width = tm->primary_bytes;
    if (primary_width > pf->page_width) primary_width = pf->page_width;
    region_width = (uint16_t)tile_columns * 4;
    region_height = (uint16_t)tile_rows * 16;
    if (dest_x_bytes + region_width > primary_width ||
        (tm->primary_bytes < tm->screen_stride &&
         dest_x_bytes + region_width + tm->primary_bytes >
            pf->page_width) ||
        dest_y_rows + region_height > pf->buffer_rows) {
        return 0;
    }

    page_col = retro_pageflip_get_page_col(
        (const retro_pageflip_t *)pf, page);
    if ((uint32_t)page_col +
            (uint32_t)(pf->vram_row_offset + dest_y_rows +
                       region_height - 1) * tm->screen_stride +
            dest_x_bytes + region_width +
            (tm->primary_bytes < tm->screen_stride ?
                tm->primary_bytes : 0) > 65536UL) {
        return 0;
    }
    dest = page_col + dest_x_bytes +
        (uint16_t)(pf->vram_row_offset + dest_y_rows) * tm->screen_stride;

    if (tile_columns == 1) {
        for (local_row = 0; local_row < tile_rows; local_row++) {
            int map_row = map_tile_y + local_row;
            uint8_t tile_idx = tm->padding_tile;

            if (map_row >= 0 && map_row < tm->map_height &&
                map_tile_x >= 0 && map_tile_x < tm->map_width) {
                tile_idx = tm->map_data[map_row * tm->map_width +
                                        map_tile_x];
            }
            s_col_tile_offsets[local_row] =
                resolve_tile_source(tm, tile_idx);
        }
        if (tm->screen_stride >= 256) {
            modex_blit_column_interleaved(dest, s_col_tile_offsets,
                                          tile_rows, tm->screen_stride);
        } else {
            modex_blit_column(dest, s_col_tile_offsets,
                              tile_rows, tm->screen_stride);
        }
        if (tm->primary_bytes < tm->screen_stride) {
            modex_blit_column(dest + tm->primary_bytes,
                              s_col_tile_offsets,
                              tile_rows, tm->screen_stride);
        }
        return 1;
    }

    for (local_row = 0; local_row < tile_rows; local_row++) {
        int map_row = map_tile_y + local_row;

        for (local_col = 0; local_col < tile_columns; local_col++) {
            int map_col = map_tile_x + local_col;
            uint8_t tile_idx = tm->padding_tile;

            if (map_row >= 0 && map_row < tm->map_height &&
                map_col >= 0 && map_col < tm->map_width) {
                tile_idx = tm->map_data[map_row * tm->map_width + map_col];
            }
            s_row_tile_offsets[local_col] =
                resolve_tile_source(tm, tile_idx);
        }

        if (tm->screen_stride >= 256) {
            modex_blit_row_interleaved(dest, s_row_tile_offsets,
                                       tile_columns, tm->screen_stride);
        } else {
            modex_blit_row(dest, s_row_tile_offsets,
                           tile_columns, tm->screen_stride);
        }
        if (tm->primary_bytes < tm->screen_stride) {
            modex_blit_row(dest + tm->primary_bytes,
                           s_row_tile_offsets,
                           tile_columns, tm->screen_stride);
        }
        dest += (uint16_t)tm->tile_size * tm->screen_stride;
    }

    return 1;
}

uint8_t retro_modex_tilemap_draw_window_page(
    retro_modex_tilemap_t *tm,
    int page,
    const struct retro_pageflip_s *pf,
    uint16_t inset_x_bytes,
    uint16_t inset_y_rows)
{
    int top_tile;
    int left_tile;
    int tile_columns;
    int tile_rows;

    if (!tm || !pf || !tm->map_data || tm->screen_stride >= 256 ||
        tm->tile_size != 16 || tm->screen_stride != pf->screen_stride ||
        pf->buffer_rows == 0) {
        return 0;
    }

    left_tile = floor_tile_index(tm->scroll_x, tm->tile_size);
    top_tile = floor_tile_index(tm->scroll_y, tm->tile_size);
    tile_columns = (tm->screen_width + tm->tile_size - 1) / tm->tile_size + 1;
    tile_rows = (tm->screen_height + tm->tile_size - 1) / tm->tile_size + 1;
    if (tile_columns > 32 || tile_rows > 32 ||
        inset_x_bytes + (uint16_t)(tile_columns * 4) > pf->page_width ||
        inset_y_rows + (uint16_t)(tile_rows * 16) > pf->buffer_rows ||
        retro_pageflip_get_page_col((const retro_pageflip_t *)pf, page) +
            pf->page_width > pf->screen_stride) {
        return 0;
    }

    return retro_modex_tilemap_draw_window_region_page(
        tm, page, pf, (int16_t)left_tile, (int16_t)top_tile,
        inset_x_bytes, inset_y_rows,
        (uint8_t)tile_columns, (uint8_t)tile_rows);
}

static void stream_tiles_page_mode(retro_modex_tilemap_t *tm,
                                   int page,
                                   struct retro_pageflip_s *pf,
                                   uint8_t no_mode)
{
    int p = page & 1;
    uint16_t page_col = retro_pageflip_get_page_col(
        (const retro_pageflip_t *)pf, page);
    int16_t old_sx = tm->prev_scroll_x_page[p];
    int16_t old_sy = tm->prev_scroll_y_page[p];
    
    /* Reset streamed flag for this page */
    tm->tiles_streamed_page[p] = 0;
    
    stream_tiles_internal(tm, page_col,
                          old_sx, old_sy,
                          tm->scroll_x, tm->scroll_y,
                          &tm->prev_tile_x_page[p],
                          &tm->prev_right_tile_page[p],
                          &tm->prev_tile_y_page[p],
                          &tm->prev_bottom_tile_page[p],
                          &tm->tiles_streamed_page[p],
                          no_mode);
    
    /* Update per-page scroll tracking */
    retro_pageflip_set_page_scroll((retro_pageflip_t *)pf, page,
                                    tm->scroll_x, tm->scroll_y);
}

void retro_modex_tilemap_stream_tiles_page(retro_modex_tilemap_t *tm,
                                            int page,
                                            struct retro_pageflip_s *pf)
{
    stream_tiles_page_mode(tm, page, pf, 0);
}

void retro_modex_tilemap_stream_tiles_page_no_mode(
    retro_modex_tilemap_t *tm,
    int page,
    struct retro_pageflip_s *pf)
{
    stream_tiles_page_mode(tm, page, pf, 1);
}

uint16_t retro_modex_tilemap_redraw_animated_page_no_mode(
    retro_modex_tilemap_t *tm,
    int page,
    const struct retro_pageflip_s *pf)
{
    int map_x, map_y;
    int left_tile, right_tile, top_tile, bottom_tile;
    int p = page & 1;
    uint16_t page_col;
    uint16_t dirty;
    uint16_t batch_count = 0;
    uint16_t total_count = 0;

    dirty = tm->animation_dirty_page[p];
    if (dirty == 0 || tm->tile_animation_count == 0) {
        return 0;
    }

    page_col = retro_pageflip_get_page_col(
        (const retro_pageflip_t *)pf, page);
    left_tile = tm->scroll_x >> 4;
    right_tile = (tm->scroll_x + tm->screen_width) >> 4;
    top_tile = tm->scroll_y >> 4;
    bottom_tile = (tm->scroll_y + tm->screen_height) >> 4;

    if (right_tile >= tm->map_width) right_tile = tm->map_width - 1;
    if (bottom_tile >= tm->map_height) bottom_tile = tm->map_height - 1;

    for (map_y = top_tile; map_y <= bottom_tile; map_y++) {
        uint16_t buf_pixel_y;

        if (tm->buffer_pixel_rows > 0) {
            buf_pixel_y =
                (map_y * tm->tile_size) % tm->buffer_pixel_rows;
        } else {
            buf_pixel_y = map_y * tm->tile_size;
        }

        for (map_x = left_tile; map_x <= right_tile; map_x++) {
            uint8_t tile_index =
                tm->map_data[map_y * tm->map_width + map_x];
            uint8_t lookup = tm->tile_animation_lookup[tile_index];
            uint16_t dest;

            if (lookup == 0 ||
                (dirty & ((uint16_t)1 << (lookup - 1))) == 0) {
                continue;
            }

            dest = page_col +
                (uint16_t)(map_x % tm->buffer_tiles_x) * 4 +
                (uint16_t)(buf_pixel_y + tm->vram_row_offset) *
                    tm->screen_stride;
            s_animation_copy_descs[batch_count].dest_vram = dest;
            s_animation_copy_descs[batch_count].src_vram =
                resolve_tile_source(tm, tile_index);
            batch_count++;

            if (batch_count == ANIMATION_COPY_BATCH_SIZE) {
                modex_batch_copy_tiles_interleaved_no_mode(
                    s_animation_copy_descs, batch_count, tm->screen_stride);
                total_count += batch_count;
                batch_count = 0;
            }

            if (tm->primary_bytes < tm->screen_stride) {
                s_animation_copy_descs[batch_count].dest_vram =
                    dest + tm->primary_bytes;
                s_animation_copy_descs[batch_count].src_vram =
                    resolve_tile_source(tm, tile_index);
                batch_count++;

                if (batch_count == ANIMATION_COPY_BATCH_SIZE) {
                    modex_batch_copy_tiles_interleaved_no_mode(
                        s_animation_copy_descs, batch_count,
                        tm->screen_stride);
                    total_count += batch_count;
                    batch_count = 0;
                }
            }
        }
    }

    if (batch_count != 0) {
        modex_batch_copy_tiles_interleaved_no_mode(
            s_animation_copy_descs, batch_count, tm->screen_stride);
        total_count += batch_count;
    }

    tm->animation_dirty_page[p] = 0;
    tm->animation_page_generation[p] = tm->animation_generation;
    return total_count;
}

void retro_modex_tilemap_commit_frame_page(retro_modex_tilemap_t *tm,
                                            int page)
{
    int p = page & 1;
    tm->prev_scroll_x_page[p] = tm->scroll_x;
    tm->prev_scroll_y_page[p] = tm->scroll_y;
}

uint8_t retro_modex_tilemap_tiles_streamed_page(const retro_modex_tilemap_t *tm,
                                                 int page)
{
    return tm->tiles_streamed_page[page & 1];
}
