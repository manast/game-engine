/*
 * modex_tilemap.c - Mode X tilemap implementation
 */

#include "retro/modex_tilemap.h"
#include <conio.h>

/* VGA Ports */
#define VGA_SEQ_INDEX     0x3C4
#define VGA_SEQ_DATA      0x3C5
#define VGA_CRTC_INDEX    0x3D4
#define VGA_CRTC_DATA     0x3D5
#define VGA_AC_INDEX      0x3C0
#define VGA_INPUT_STATUS  0x3DA

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/* ASM tile blitters - declared in modex_blit.h but we declare locally for now */
#pragma aux modex_blit_tile parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_tile_interleaved parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_column parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_row parm caller [] modify [ax bx cx dx si di es ds]
extern void modex_blit_tile(uint16_t dest, uint16_t src, uint16_t stride);
extern void modex_blit_tile_interleaved(uint16_t dest, uint16_t src, uint16_t stride);
extern void modex_blit_column(uint16_t dest, const uint16_t __far *tile_offsets,
                              uint16_t num_tiles, uint16_t stride);
extern void modex_blit_row(uint16_t dest, const uint16_t __far *tile_offsets,
                           uint16_t num_tiles, uint16_t stride);

/* Temporary tile offset arrays (static to avoid stack allocation) */
static uint16_t s_row_tile_offsets[32];    /* Up to 32 tiles per row */
static uint16_t s_col_tile_offsets[32];    /* Up to 32 tiles per column */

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
    tm->buffer_tiles_x = config->buffer_tiles_x;
    tm->primary_bytes = config->primary_bytes;
    tm->buffer_pixel_rows = config->buffer_pixel_rows;
    tm->map_data = config->map_data;
    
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
    tm->max_scroll_x = (config->map_width - (config->screen_width / config->tile_size)) * config->tile_size;
    tm->max_scroll_y = (config->map_height * config->tile_size) - config->screen_height;
    
    /* Initialize hardware scroll values */
    tm->hw_start_addr = 0;
    tm->hw_pel_pan = 0;
    
    /* No tiles streamed yet */
    tm->tiles_streamed = 0;
}

void retro_modex_tilemap_upload_tile(retro_modex_tilemap_t *tm,
                                      uint8_t tile_index,
                                      const uint8_t tile_data[16][16])
{
    uint16_t cache_offset;
    uint16_t row, col;
    uint16_t row_stride;
    
    /* 
     * Tile storage depends on scroll mode:
     * - Interleaved cache (screen_stride >= 256): tiles use screen_stride for rows
     *   Tiles are placed side-by-side in cache region, each using 4 columns
     * - Packed cache (screen_stride < 256): tiles use packed 4-byte rows
     *   Tiles stored consecutively at tile_cache_addr
     */
    if (tm->screen_stride >= 256) {
        /* Interleaved: tiles at cache_addr + tile_index*4, rows at screen_stride */
        cache_offset = tm->tile_cache_addr + (tile_index * 4);
        row_stride = tm->screen_stride;
    } else {
        /* Packed: tiles at cache_addr + tile_index*tile_stride, rows at 4 bytes */
        cache_offset = tm->tile_cache_addr + tile_index * tm->tile_stride;
        row_stride = 4;
    }
    
    for (row = 0; row < 16; row++) {
        for (col = 0; col < 16; col++) {
            uint8_t plane = col & 3;
            uint16_t byte_x = col >> 2;
            uint16_t addr = cache_offset + (row * row_stride) + byte_x;
            
            /* Select single plane for writing */
            outp(VGA_SEQ_INDEX, 0x02);
            outp(VGA_SEQ_DATA, 1 << plane);
            
            g_vram[addr] = tile_data[row][col];
        }
    }
    
    /* Restore all planes enabled */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

/* Internal: Draw a single row of tiles */
static void draw_row_internal(retro_modex_tilemap_t *tm, int map_row)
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
        /* Interleaved: tile_idx * 4, Packed: tile_idx * tile_stride */
        if (tm->screen_stride >= 256) {
            s_row_tile_offsets[x] = tm->tile_cache_addr + tile_idx * 4;
        } else {
            s_row_tile_offsets[x] = tm->tile_cache_addr + tile_idx * tm->tile_stride;
        }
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
    
        /* Draw to primary region */
        dest_primary = buf_col * 4 + (buf_pixel_y * tm->screen_stride);
    }
    
    /* For interleaved mode, use tile-by-tile blitting (batch blitter expects packed) */
    if (tm->screen_stride >= 256) {
        int i;
        uint16_t tile_dest = dest_primary;
        for (i = 0; i < num_tiles; i++) {
            modex_blit_tile_interleaved(tile_dest, s_row_tile_offsets[i], tm->screen_stride);
            tile_dest += 4;  /* Next tile column */
        }
    } else {
        modex_blit_row(dest_primary, s_row_tile_offsets, num_tiles, tm->screen_stride);
    }
    
    /* Draw to horizontal mirror region only if configured (horizontal scroll mode) */
    if (tm->primary_bytes < tm->screen_stride) {
        dest_mirror = dest_primary + tm->primary_bytes;
        if (tm->screen_stride >= 256) {
            int i;
            uint16_t tile_dest = dest_mirror;
            for (i = 0; i < num_tiles; i++) {
                modex_blit_tile_interleaved(tile_dest, s_row_tile_offsets[i], tm->screen_stride);
                tile_dest += 4;
            }
        } else {
            modex_blit_row(dest_mirror, s_row_tile_offsets, num_tiles, tm->screen_stride);
        }
    }
}

/* Internal: Draw a single column of tiles */
static void draw_column_internal(retro_modex_tilemap_t *tm, int map_col, int buf_col)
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
    base_x_offset = buf_col * 4;
    
    /* Circular buffer mode: draw tiles one-by-one with wrap */
    if (tm->buffer_pixel_rows > 0) {
        for (y = 0; y < num_tiles; y++) {
            int map_row = top_tile + y;
            uint8_t tile_idx = tm->map_data[map_row * tm->map_width + map_col];
            uint16_t tile_src;
            uint16_t buf_pixel_y;
            
            /* Interleaved: tile_idx * 4, Packed: tile_idx * tile_stride */
            if (tm->screen_stride >= 256) {
                tile_src = tm->tile_cache_addr + tile_idx * 4;
            } else {
                tile_src = tm->tile_cache_addr + tile_idx * tm->tile_stride;
            }
            
            /* Calculate wrapped Y position for this tile */
            buf_pixel_y = (map_row * tm->tile_size) % tm->buffer_pixel_rows;
            dest_primary = base_x_offset + (buf_pixel_y * tm->screen_stride);
            
            /* Draw single tile - use interleaved blitter for wide stride */
            if (tm->screen_stride >= 256) {
                modex_blit_tile_interleaved(dest_primary, tile_src, tm->screen_stride);
            } else {
                modex_blit_tile(dest_primary, tile_src, tm->screen_stride);
            }
            
            /* Horizontal mirror region if configured */
            if (tm->primary_bytes < tm->screen_stride) {
                dest_mirror = dest_primary + tm->primary_bytes;
                if (tm->screen_stride >= 256) {
                    modex_blit_tile_interleaved(dest_mirror, tile_src, tm->screen_stride);
                } else {
                    modex_blit_tile(dest_mirror, tile_src, tm->screen_stride);
                }
            }
        }
    } else {
        /* Linear mode: use batch blitter for speed (or tile-by-tile for interleaved) */
        for (y = 0; y < num_tiles; y++) {
            uint8_t tile_idx = tm->map_data[(top_tile + y) * tm->map_width + map_col];
            /* Interleaved: tile_idx * 4, Packed: tile_idx * tile_stride */
            if (tm->screen_stride >= 256) {
                s_col_tile_offsets[y] = tm->tile_cache_addr + tile_idx * 4;
            } else {
                s_col_tile_offsets[y] = tm->tile_cache_addr + tile_idx * tm->tile_stride;
            }
        }
        
        dest_primary = base_x_offset + (top_tile * tm->tile_size * tm->screen_stride);
        
        /* For interleaved mode, use tile-by-tile blitting */
        if (tm->screen_stride >= 256) {
            uint16_t tile_dest = dest_primary;
            for (y = 0; y < num_tiles; y++) {
                modex_blit_tile_interleaved(tile_dest, s_col_tile_offsets[y], tm->screen_stride);
                tile_dest += tm->tile_size * tm->screen_stride;  /* Next tile row */
            }
        } else {
            modex_blit_column(dest_primary, s_col_tile_offsets, num_tiles, tm->screen_stride);
        }
        
        /* Mirror region if configured */
        if (tm->primary_bytes < tm->screen_stride) {
            dest_mirror = dest_primary + tm->primary_bytes;
            if (tm->screen_stride >= 256) {
                uint16_t tile_dest = dest_mirror;
                for (y = 0; y < num_tiles; y++) {
                    modex_blit_tile_interleaved(tile_dest, s_col_tile_offsets[y], tm->screen_stride);
                    tile_dest += tm->tile_size * tm->screen_stride;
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
        draw_row_internal(tm, y);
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
        tm->hw_start_addr = (buf_pixel_y * tm->screen_stride) + byte_x;
    }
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
    /* Set CRTC Start Address (high and low bytes) */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, tm->hw_start_addr >> 8);
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, tm->hw_start_addr & 0xFF);
    
    /* Set Pel Pan via Attribute Controller */
    /* Read Input Status to reset AC flip-flop */
    (void)inp(VGA_INPUT_STATUS);
    
    /* AC index 0x13 = Horizontal Pel Panning, with bit 5 set to keep palette enabled */
    outp(VGA_AC_INDEX, 0x13 | 0x20);
    outp(VGA_AC_INDEX, tm->hw_pel_pan);
}

void retro_modex_tilemap_stream_tiles(retro_modex_tilemap_t *tm)
{
    int tile_x, tile_y;
    int right_tile, bottom_tile;
    
    /* Check if scroll changed - if so, tiles might be streamed */
    if (tm->scroll_x != tm->prev_scroll_x || tm->scroll_y != tm->prev_scroll_y) {
        tm->tiles_streamed = 1;
    }
    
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
            draw_column_internal(tm, tm->prev_right_tile, buf_col);
        }
    }
    /* Scrolling left - new columns appear on left */
    while (tm->prev_tile_x > tile_x) {
        tm->prev_tile_x--;
        if (tm->prev_tile_x >= 0) {
            int buf_col = tm->prev_tile_x % tm->buffer_tiles_x;
            draw_column_internal(tm, tm->prev_tile_x, buf_col);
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
            draw_row_internal(tm, tm->prev_bottom_tile);
        }
    }
    /* Scrolling up - new rows appear at top */
    while (tm->prev_tile_y > tile_y) {
        tm->prev_tile_y--;
        if (tm->prev_tile_y >= 0) {
            draw_row_internal(tm, tm->prev_tile_y);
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
    
    /* Sprite position = CRTC start + screen offset */
    sprite_byte = crtc_byte_x + (screen_x >> 2);
    
    /* No wrapping needed - VGA reads linearly across primary+mirror */
    /* sprite_byte can be 0-167 (full stride) */
    
    /* Sub-pixel offset within the 4-pixel group */
    *x_offset = screen_x & 3;
    
    /* Y uses world_y directly - tiles are at world row positions in VRAM */
    return (uint16_t)world_y * tm->screen_stride + sprite_byte;
}

uint16_t retro_modex_tilemap_calc_sprite_vram_screen(const retro_modex_tilemap_t *tm,
                                                      int16_t screen_x, int16_t screen_y,
                                                      uint8_t *x_offset)
{
    int16_t buffer_width_px;
    int16_t buf_origin_x;     /* Where VGA starts reading horizontally */
    int16_t buf_origin_y;     /* Where VGA starts reading vertically */
    int16_t sprite_buf_x;     /* Sprite's X position in buffer */
    int16_t sprite_buf_y;     /* Sprite's Y position in buffer */
    int16_t sprite_byte_x;
    
    /* Buffer dimensions in pixels */
    buffer_width_px = tm->buffer_tiles_x * tm->tile_size;
    
    /* Buffer origin (where screen starts in the circular buffer) */
    buf_origin_x = tm->scroll_x % buffer_width_px;
    buf_origin_y = tm->scroll_y % tm->buffer_pixel_rows;
    
    /* Sprite's buffer position = origin + screen position */
    sprite_buf_x = buf_origin_x + screen_x;
    sprite_buf_y = (buf_origin_y + screen_y) % tm->buffer_pixel_rows;
    
    /* Convert X to byte offset (4 pixels per byte in Mode X) */
    sprite_byte_x = sprite_buf_x >> 2;
    
    /* Sub-pixel offset (0-3) */
    *x_offset = sprite_buf_x & 3;
    
    return (uint16_t)sprite_buf_y * tm->screen_stride + sprite_byte_x;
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
