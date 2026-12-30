/*
 * Mode X VGA Implementation
 * 
 * Core initialization, page flipping, and utility functions.
 */
#include <dos.h>
#include <conio.h>
#include <string.h>
#include "retro/modex.h"
#include "retro/sprite_batch.h"
#include "retro/vga.h"

extern void modex_copy_rect_vram(uint16_t dest_offset,
                                 uint16_t src_offset,
                                 uint16_t width_bytes,
                                 uint16_t height_rows,
                                 uint16_t dest_stride,
                                 uint16_t src_stride);
#pragma aux modex_copy_rect_vram parm caller [] modify [ax bx cx dx si di es ds]

/* ============================================================================
 * VGA REGISTER CONSTANTS
 * ============================================================================ */

#define VGA_SEQ_RESET       0x00
#define VGA_SEQ_CLOCK       0x01
#define VGA_SEQ_MAP_MASK    0x02
#define VGA_SEQ_CHARMAP     0x03
#define VGA_SEQ_MEMORY      0x04

#define VGA_GC_INDEX        0x3CE
#define VGA_GC_DATA         0x3CF
#define VGA_GC_SET_RESET    0x00
#define VGA_GC_ENABLE_SR    0x01
#define VGA_GC_COLOR_CMP    0x02
#define VGA_GC_DATA_ROT     0x03
#define VGA_GC_READ_MAP     0x04
#define VGA_GC_MODE         0x05
#define VGA_GC_MISC         0x06
#define VGA_GC_COLOR_DONT   0x07
#define VGA_GC_BIT_MASK     0x08

#define VGA_CRTC_H_TOTAL    0x00
#define VGA_CRTC_H_DISP_END 0x01
#define VGA_CRTC_START_HI   0x0C
#define VGA_CRTC_START_LO   0x0D
#define VGA_CRTC_UNDERLINE  0x14
#define VGA_CRTC_MODE       0x17

#define VGA_MISC_READ       0x3CC
#define VGA_MISC_WRITE      0x3C2
#define VGA_INPUT_STATUS    0x3DA

#define VGA_DAC_WRITE_ADDR  0x3C8
#define VGA_DAC_DATA        0x3C9

/* ============================================================================
 * GLOBAL STATE
 * ============================================================================ */

static retro_modex_state_t g_state;
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/* Simple sprite table (fixed size for simplicity) */
#define MAX_SPRITES 256
static retro_modex_sprite_def_t g_sprites[MAX_SPRITES];

/* ============================================================================
 * VGA HELPERS
 * ============================================================================ */

/* Select write plane(s) via Sequencer Map Mask */
static void select_write_planes(uint8_t mask)
{
    outp(VGA_SEQ_INDEX, VGA_SEQ_MAP_MASK);
    outp(VGA_SEQ_DATA, mask);
}

/* Select read plane via GC Read Map Select */
static void select_read_plane(uint8_t plane)
{
    outp(VGA_GC_INDEX, VGA_GC_READ_MAP);
    outp(VGA_GC_DATA, plane);
}

/* ============================================================================
 * MODE X INITIALIZATION
 * ============================================================================ */

retro_modex_error_t retro_modex_init(uint16_t height, retro_modex_state_t *state)
{
    union REGS regs;
    
    if (height != 200 && height != 240) {
        return RETRO_MODEX_ERROR_INVALID_HEIGHT;
    }
    
    /* Start with standard Mode 13h (320x200x256, linear) */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Convert to Mode X (unchained, planar) */
    
    /* Turn off Chain-4 in Sequencer Memory Mode register */
    outp(VGA_SEQ_INDEX, VGA_SEQ_MEMORY);
    outp(VGA_SEQ_DATA, 0x06);  /* Disable Chain-4, enable extended memory */
    
    /* CRITICAL: Turn off odd/even mode in Graphics Controller */
    /* This is required for proper planar access! */
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x40);   /* Bit 6=1 (256-color shift), Write/Read Mode 0 */
    outp(VGA_GC_INDEX, VGA_GC_MISC);
    outp(VGA_GC_DATA, 0x05);   /* Map A000-BFFF, disable odd/even, disable chain */
    
    /* Turn off doubleword mode in CRTC Underline Location */
    outp(VGA_CRTC_INDEX, VGA_CRTC_UNDERLINE);
    outp(VGA_CRTC_DATA, 0x00);
    
    /* Turn on byte mode in CRTC Mode Control */
    outp(VGA_CRTC_INDEX, VGA_CRTC_MODE);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Clear all of VRAM (256KB) */
    select_write_planes(0x0F);  /* All 4 planes */
    _fmemset(g_vram, 0, 0xFFFF);
    
    if (height == 240) {
        /* Reprogram CRTC for 240 lines (480 scanlines with double-scan) */
        uint8_t misc = inp(VGA_MISC_READ);
        outp(VGA_MISC_WRITE, (misc & 0x3F) | 0xC0);  /* 480 scanlines */
        
        /* Vertical timing registers for 240 lines */
        outp(VGA_CRTC_INDEX, 0x06); outp(VGA_CRTC_DATA, 0x0D);  /* V Total */
        outp(VGA_CRTC_INDEX, 0x07); outp(VGA_CRTC_DATA, 0x3E);  /* Overflow */
        outp(VGA_CRTC_INDEX, 0x09); outp(VGA_CRTC_DATA, 0x41);  /* Max Scanline */
        outp(VGA_CRTC_INDEX, 0x10); outp(VGA_CRTC_DATA, 0xEA);  /* V Retrace Start */
        outp(VGA_CRTC_INDEX, 0x11); outp(VGA_CRTC_DATA, 0xAC);  /* V Retrace End */
        outp(VGA_CRTC_INDEX, 0x12); outp(VGA_CRTC_DATA, 0xDF);  /* V Display End */
        outp(VGA_CRTC_INDEX, 0x15); outp(VGA_CRTC_DATA, 0xE7);  /* V Blank Start */
        outp(VGA_CRTC_INDEX, 0x16); outp(VGA_CRTC_DATA, 0x06);  /* V Blank End */
    }
    
    /* Initialize state */
    g_state.height = height;
    
    if (height == 200) {
        g_state.page_size = 16000;  /* 320 * 200 / 4 */
        g_state.visible_page = MODEX_PAGE0_200;
        g_state.draw_page = MODEX_PAGE1_200;
        g_state.cache_base = MODEX_CACHE_200;
        g_state.cache_size = 0xFFFF - MODEX_CACHE_200;
    } else {
        g_state.page_size = 19200;  /* 320 * 240 / 4 */
        g_state.visible_page = MODEX_PAGE0_240;
        g_state.draw_page = MODEX_PAGE1_240;
        g_state.cache_base = MODEX_CACHE_240;
        g_state.cache_size = 0xFFFF - MODEX_CACHE_240;
    }
    
    g_state.cache_used = 0;
    g_state.sprite_count = 0;
    
    /* Clear sprite table */
    _fmemset(g_sprites, 0, sizeof(g_sprites));
    
    if (state) {
        *state = g_state;
    }
    
    return RETRO_MODEX_OK;
}

retro_modex_error_t retro_modex_init_ex(uint16_t height, uint16_t stride, retro_modex_state_t *state)
{
    union REGS regs;
    
    if (height != 200 && height != 240) {
        return RETRO_MODEX_ERROR_INVALID_HEIGHT;
    }
    
    /* Start with standard Mode 13h (320x200x256, linear) */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Convert to Mode X (unchained, planar) */
    
    /* Turn off Chain-4 in Sequencer Memory Mode register */
    outp(VGA_SEQ_INDEX, VGA_SEQ_MEMORY);
    outp(VGA_SEQ_DATA, 0x06);  /* Disable Chain-4, enable extended memory */
    
    /* CRITICAL: Turn off odd/even mode in Graphics Controller */
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x40);   /* Bit 6=1 (256-color shift), Write/Read Mode 0 */
    outp(VGA_GC_INDEX, VGA_GC_MISC);
    outp(VGA_GC_DATA, 0x05);   /* Map A000-BFFF, disable odd/even, disable chain */
    
    /* Turn off doubleword mode in CRTC Underline Location - CRITICAL for wide stride! */
    outp(VGA_CRTC_INDEX, VGA_CRTC_UNDERLINE);
    outp(VGA_CRTC_DATA, 0x00);
    
    /* Turn on byte mode in CRTC Mode Control - CRITICAL for correct addressing! */
    outp(VGA_CRTC_INDEX, VGA_CRTC_MODE);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Set custom stride (CRTC Offset register stores stride/2) */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, stride / 2);
    
    /* Clear all of VRAM (256KB) */
    select_write_planes(0x0F);  /* All 4 planes */
    _fmemset(g_vram, 0, 0xFFFF);
    
    if (height == 240) {
        /* Reprogram CRTC for 240 lines */
        uint8_t misc = inp(VGA_MISC_READ);
        outp(VGA_MISC_WRITE, (misc & 0x3F) | 0xC0);  /* 480 scanlines */
        
        outp(VGA_CRTC_INDEX, 0x06); outp(VGA_CRTC_DATA, 0x0D);  /* V Total */
        outp(VGA_CRTC_INDEX, 0x07); outp(VGA_CRTC_DATA, 0x3E);  /* Overflow */
        outp(VGA_CRTC_INDEX, 0x09); outp(VGA_CRTC_DATA, 0x41);  /* Max Scanline */
        outp(VGA_CRTC_INDEX, 0x10); outp(VGA_CRTC_DATA, 0xEA);  /* V Retrace Start */
        outp(VGA_CRTC_INDEX, 0x11); outp(VGA_CRTC_DATA, 0xAC);  /* V Retrace End */
        outp(VGA_CRTC_INDEX, 0x12); outp(VGA_CRTC_DATA, 0xDF);  /* V Display End */
        outp(VGA_CRTC_INDEX, 0x15); outp(VGA_CRTC_DATA, 0xE7);  /* V Blank Start */
        outp(VGA_CRTC_INDEX, 0x16); outp(VGA_CRTC_DATA, 0x06);  /* V Blank End */
    }
    
    /* Initialize state with custom stride values */
    g_state.height = height;
    
    /* For wide stride modes, page management is typically handled by the caller,
     * so we set minimal state. Cache starts after one page (stride * height). */
    g_state.page_size = stride * height;
    g_state.visible_page = 0;
    g_state.draw_page = 0;  /* Single-page by default; caller manages pages */
    g_state.cache_base = stride * height;
    g_state.cache_size = 0xFFFF - g_state.cache_base;
    g_state.cache_used = 0;
    g_state.sprite_count = 0;
    
    /* Clear sprite table */
    _fmemset(g_sprites, 0, sizeof(g_sprites));
    
    if (state) {
        *state = g_state;
    }
    
    return RETRO_MODEX_OK;
}

void retro_modex_set_stride(uint16_t stride)
{
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, stride / 2);
}

void retro_modex_set_display_enabled(uint8_t enabled)
{
    uint8_t clock_mode;

    outp(VGA_SEQ_INDEX, VGA_SEQ_CLOCK);
    clock_mode = inp(VGA_SEQ_DATA);
    if (enabled) clock_mode &= (uint8_t)~0x20;
    else clock_mode |= 0x20;
    outp(VGA_SEQ_DATA, clock_mode);
}

void retro_modex_clear_vram(uint8_t color)
{
    select_write_planes(0x0F);
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x40);
    outp(VGA_GC_INDEX, 0x01);
    outp(VGA_GC_DATA, 0x00);
    outp(VGA_GC_INDEX, 0x08);
    outp(VGA_GC_DATA, 0xFF);
    _fmemset(g_vram, color, 0xFFFF);
    g_vram[0xFFFF] = color;
}

void retro_modex_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;  /* Text mode */
    int86(0x10, &regs, &regs);
}

const retro_modex_state_t *retro_modex_get_state(void)
{
    return &g_state;
}

/* ============================================================================
 * PAGE MANAGEMENT
 * ============================================================================ */

uint16_t retro_modex_get_draw_page(void)
{
    return g_state.draw_page;
}

uint16_t retro_modex_get_visible_page(void)
{
    return g_state.visible_page;
}

void retro_modex_wait_vblank(void)
{
    /* Wait for any current retrace to end */
    while (inp(VGA_INPUT_STATUS) & 0x08);
    /* Wait for retrace to start */
    while (!(inp(VGA_INPUT_STATUS) & 0x08));
}

void retro_modex_flip_nosync(void)
{
    uint16_t temp;
    
    /* Set CRTC start address to new visible page */
    outp(VGA_CRTC_INDEX, VGA_CRTC_START_HI);
    outp(VGA_CRTC_DATA, g_state.draw_page >> 8);
    outp(VGA_CRTC_INDEX, VGA_CRTC_START_LO);
    outp(VGA_CRTC_DATA, g_state.draw_page & 0xFF);
    
    /* Swap pages */
    temp = g_state.visible_page;
    g_state.visible_page = g_state.draw_page;
    g_state.draw_page = temp;
}

void retro_modex_flip(void)
{
    uint16_t temp;
    
    /* Use the shared flip function with correct CRTC latching timing */
    retro_vga_flip_to_page(g_state.draw_page);
    
    /* Swap the page pointers - the display is now showing the old draw_page */
    temp = g_state.visible_page;
    g_state.visible_page = g_state.draw_page;
    g_state.draw_page = temp;
}

void retro_modex_clear(uint8_t color)
{
    select_write_planes(0x0F);  /* All planes */
    _fmemset(g_vram + g_state.draw_page, color, g_state.page_size);
}

/* ============================================================================
 * SPRITE MANAGEMENT
 * ============================================================================ */

/*
 * Convert linear sprite data to Mode X planar format
 */
static void linear_to_planar(const uint8_t *linear, uint8_t *planar,
                              uint8_t width, uint8_t height)
{
    uint8_t plane, row, col;
    uint8_t width_bytes = width >> 2;
    uint8_t plane_size = width_bytes * height;
    
    for (plane = 0; plane < 4; plane++) {
        uint8_t *dest = planar + plane * plane_size;
        for (row = 0; row < height; row++) {
            for (col = 0; col < width_bytes; col++) {
                /* Column in linear = plane + col*4 */
                dest[row * width_bytes + col] = 
                    linear[row * width + plane + col * 4];
            }
        }
    }
}

retro_modex_error_t retro_modex_sprite_upload(
    uint16_t sprite_id,
    const uint8_t *linear_data,
    uint8_t width,
    uint8_t height)
{
    uint8_t planar_buffer[1024];  /* Max 32x32 sprite */
    uint16_t sprite_size;
    uint16_t cache_offset;
    uint8_t width_bytes;
    uint8_t plane_size;
    uint8_t plane;
    
    /* Validate width is multiple of 4 */
    if ((width & 3) != 0) {
        return RETRO_MODEX_ERROR_INVALID_SPRITE_SIZE;
    }
    
    if (sprite_id >= MAX_SPRITES) {
        return RETRO_MODEX_ERROR_SPRITE_NOT_FOUND;
    }
    
    width_bytes = width >> 2;
    plane_size = width_bytes * height;
    sprite_size = plane_size * 4;
    
    /* Check cache space */
    if (g_state.cache_used + sprite_size > g_state.cache_size) {
        return RETRO_MODEX_ERROR_CACHE_FULL;
    }
    
    /* Convert to planar format */
    linear_to_planar(linear_data, planar_buffer, width, height);
    
    /* Upload to VRAM cache (one plane at a time) */
    cache_offset = g_state.cache_base + g_state.cache_used;
    
    for (plane = 0; plane < 4; plane++) {
        select_write_planes(1 << plane);
        _fmemcpy(g_vram + cache_offset, 
                 planar_buffer + plane * plane_size,
                 plane_size);
    }
    
    /* Register sprite */
    g_sprites[sprite_id].cache_offset = cache_offset;
    g_sprites[sprite_id].width = width;
    g_sprites[sprite_id].height = height;
    g_sprites[sprite_id].width_bytes = width_bytes;
    g_sprites[sprite_id].plane_size = plane_size;
    
    g_state.cache_used += sprite_size;
    g_state.sprite_count++;
    
    /* Restore all planes */
    select_write_planes(0x0F);
    
    return RETRO_MODEX_OK;
}

retro_modex_error_t retro_modex_sprite_upload_planar(
    uint16_t sprite_id,
    const uint8_t *planar_data,
    uint8_t width,
    uint8_t height)
{
    uint16_t sprite_size;
    uint16_t cache_offset;
    uint8_t width_bytes;
    uint8_t plane_size;
    uint8_t plane;
    
    if ((width & 3) != 0) {
        return RETRO_MODEX_ERROR_INVALID_SPRITE_SIZE;
    }
    
    if (sprite_id >= MAX_SPRITES) {
        return RETRO_MODEX_ERROR_SPRITE_NOT_FOUND;
    }
    
    width_bytes = width >> 2;
    plane_size = width_bytes * height;
    sprite_size = plane_size * 4;
    
    if (g_state.cache_used + sprite_size > g_state.cache_size) {
        return RETRO_MODEX_ERROR_CACHE_FULL;
    }
    
    cache_offset = g_state.cache_base + g_state.cache_used;
    
    for (plane = 0; plane < 4; plane++) {
        select_write_planes(1 << plane);
        _fmemcpy(g_vram + cache_offset,
                 planar_data + plane * plane_size,
                 plane_size);
    }
    
    g_sprites[sprite_id].cache_offset = cache_offset;
    g_sprites[sprite_id].width = width;
    g_sprites[sprite_id].height = height;
    g_sprites[sprite_id].width_bytes = width_bytes;
    g_sprites[sprite_id].plane_size = plane_size;
    
    g_state.cache_used += sprite_size;
    g_state.sprite_count++;
    
    select_write_planes(0x0F);
    
    return RETRO_MODEX_OK;
}

const retro_modex_sprite_def_t *retro_modex_sprite_get(uint16_t sprite_id)
{
    if (sprite_id >= MAX_SPRITES || g_sprites[sprite_id].width == 0) {
        return (const retro_modex_sprite_def_t *)0;
    }
    return &g_sprites[sprite_id];
}

void retro_modex_sprite_clear_cache(void)
{
    g_state.cache_used = 0;
    g_state.sprite_count = 0;
    _fmemset(g_sprites, 0, sizeof(g_sprites));
}

/* ============================================================================
 * SPRITE RENDERING
 * ============================================================================ */

void retro_modex_sprite_blit(int16_t x, int16_t y, uint16_t sprite_id, uint8_t flags)
{
    const retro_modex_sprite_def_t *spr;
    const uint8_t __far *src;
    uint8_t __far *dst;
    uint8_t start_plane;
    uint8_t src_plane, dest_plane;
    uint16_t dest_offset;
    uint8_t row;
    
    (void)flags;  /* TODO: implement flipping */
    
    spr = &g_sprites[sprite_id];
    if (spr->width == 0) return;
    
    /* Clipping (simple version - skip if partially off-screen) */
    if (x < 0 || x + spr->width > MODEX_WIDTH) return;
    if (y < 0 || y + spr->height > (int16_t)g_state.height) return;
    
    /* Calculate starting plane based on X position */
    start_plane = x & 3;
    dest_offset = g_state.draw_page + (y * MODEX_STRIDE) + (x >> 2);
    
    /* For each destination plane, copy from rotated source plane */
    for (dest_plane = 0; dest_plane < 4; dest_plane++) {
        /* Which source plane maps to this dest plane? */
        src_plane = (dest_plane + 4 - start_plane) & 3;
        
        /* Select destination plane */
        select_write_planes(1 << dest_plane);
        
        /* Select source plane for reading */
        select_read_plane(src_plane);
        
        /* Copy rows */
        src = g_vram + spr->cache_offset + src_plane * spr->plane_size;
        dst = g_vram + dest_offset;
        
        /* Handle case where sprite spans extra byte due to plane rotation */
        if (start_plane + spr->width_bytes > spr->width_bytes) {
            /* Need to handle wrap - simplified: just copy row by row */
            for (row = 0; row < spr->height; row++) {
                _fmemcpy(dst, src, spr->width_bytes);
                src += spr->width_bytes;
                dst += MODEX_STRIDE;
            }
        } else {
            /* Simple case: direct copy */
            for (row = 0; row < spr->height; row++) {
                _fmemcpy(dst, src, spr->width_bytes);
                src += spr->width_bytes;
                dst += MODEX_STRIDE;
            }
        }
    }
    
    /* Restore all planes */
    select_write_planes(0x0F);
}

void retro_modex_sprite_blit_masked(int16_t x, int16_t y, 
                                     uint16_t sprite_id, uint8_t flags)
{
    const retro_modex_sprite_def_t *spr;
    const uint8_t __far *src;
    uint8_t __far *dst;
    uint8_t start_plane;
    uint8_t src_plane, dest_plane;
    uint16_t dest_offset;
    uint8_t row, col;
    uint8_t pixel;
    
    (void)flags;  /* TODO: implement flipping */
    
    spr = &g_sprites[sprite_id];
    if (spr->width == 0) return;
    
    if (x < 0 || x + spr->width > MODEX_WIDTH) return;
    if (y < 0 || y + spr->height > (int16_t)g_state.height) return;
    
    start_plane = x & 3;
    dest_offset = g_state.draw_page + (y * MODEX_STRIDE) + (x >> 2);
    
    for (dest_plane = 0; dest_plane < 4; dest_plane++) {
        src_plane = (dest_plane + 4 - start_plane) & 3;
        
        select_write_planes(1 << dest_plane);
        select_read_plane(src_plane);
        
        src = g_vram + spr->cache_offset + src_plane * spr->plane_size;
        dst = g_vram + dest_offset;
        
        for (row = 0; row < spr->height; row++) {
            for (col = 0; col < spr->width_bytes; col++) {
                pixel = src[col];
                if (pixel != 0) {  /* Color 0 = transparent */
                    dst[col] = pixel;
                }
            }
            src += spr->width_bytes;
            dst += MODEX_STRIDE;
        }
    }
    
    select_write_planes(0x0F);
}

void retro_modex_sprite_batch(const retro_modex_sprite_t *sprites, uint16_t count)
{
    uint16_t i;
    
    /* Simple implementation: draw each sprite */
    /* TODO: optimize by batching plane switches */
    for (i = 0; i < count; i++) {
        if (sprites[i].flags & MODEX_TRANSPARENT) {
            retro_modex_sprite_blit_masked(
                sprites[i].x, sprites[i].y,
                sprites[i].sprite_id,
                sprites[i].flags
            );
        } else {
            retro_modex_sprite_blit(
                sprites[i].x, sprites[i].y,
                sprites[i].sprite_id,
                sprites[i].flags
            );
        }
    }
}

/* ============================================================================
 * DRAWING PRIMITIVES
 * ============================================================================ */

void retro_modex_pixel(int16_t x, int16_t y, uint8_t color)
{
    uint16_t offset;
    
    if (x < 0 || x >= MODEX_WIDTH) return;
    if (y < 0 || y >= (int16_t)g_state.height) return;
    
    select_write_planes(1 << (x & 3));
    offset = g_state.draw_page + (y * MODEX_STRIDE) + (x >> 2);
    g_vram[offset] = color;
    select_write_planes(0x0F);
}

uint8_t retro_modex_get_pixel(int16_t x, int16_t y)
{
    uint16_t offset;
    
    if (x < 0 || x >= MODEX_WIDTH) return 0;
    if (y < 0 || y >= (int16_t)g_state.height) return 0;
    
    select_read_plane(x & 3);
    offset = g_state.draw_page + (y * MODEX_STRIDE) + (x >> 2);
    return g_vram[offset];
}

void retro_modex_hline(int16_t x1, int16_t x2, int16_t y, uint8_t color)
{
    int16_t temp;
    uint16_t offset;
    uint8_t start_plane, end_plane;
    uint8_t plane;
    
    if (y < 0 || y >= (int16_t)g_state.height) return;
    
    if (x1 > x2) { temp = x1; x1 = x2; x2 = temp; }
    if (x1 < 0) x1 = 0;
    if (x2 >= MODEX_WIDTH) x2 = MODEX_WIDTH - 1;
    if (x1 > x2) return;
    
    offset = g_state.draw_page + (y * MODEX_STRIDE);
    start_plane = x1 & 3;
    end_plane = x2 & 3;
    
    /* Handle each pixel - could be optimized with byte fills */
    for (plane = 0; plane < 4; plane++) {
        int16_t px1 = (x1 & ~3) + plane;
        if (px1 < x1) px1 += 4;
        
        select_write_planes(1 << plane);
        
        while (px1 <= x2) {
            g_vram[offset + (px1 >> 2)] = color;
            px1 += 4;
        }
    }
    
    select_write_planes(0x0F);
}

void retro_modex_vline(int16_t x, int16_t y1, int16_t y2, uint8_t color)
{
    int16_t temp, y;
    uint16_t offset;
    
    if (x < 0 || x >= MODEX_WIDTH) return;
    
    if (y1 > y2) { temp = y1; y1 = y2; y2 = temp; }
    if (y1 < 0) y1 = 0;
    if (y2 >= (int16_t)g_state.height) y2 = g_state.height - 1;
    if (y1 > y2) return;
    
    select_write_planes(1 << (x & 3));
    offset = g_state.draw_page + (y1 * MODEX_STRIDE) + (x >> 2);
    
    for (y = y1; y <= y2; y++) {
        g_vram[offset] = color;
        offset += MODEX_STRIDE;
    }
    
    select_write_planes(0x0F);
}

void retro_modex_fill_rect(int16_t x, int16_t y,
                            int16_t width, int16_t height,
                            uint8_t color)
{
    int16_t row;
    
    for (row = 0; row < height; row++) {
        retro_modex_hline(x, x + width - 1, y + row, color);
    }
}

/* ============================================================================
 * PALETTE
 * ============================================================================ */

void retro_modex_palette_set(uint8_t index, uint8_t r, uint8_t g, uint8_t b)
{
    outp(VGA_DAC_WRITE_ADDR, index);
    outp(VGA_DAC_DATA, r);
    outp(VGA_DAC_DATA, g);
    outp(VGA_DAC_DATA, b);
}

void retro_modex_palette_set_range(uint8_t start, uint8_t count,
                                    const uint8_t *rgb_data)
{
    uint16_t i;
    
    outp(VGA_DAC_WRITE_ADDR, start);
    for (i = 0; i < (uint16_t)count * 3; i++) {
        outp(VGA_DAC_DATA, rgb_data[i]);
    }
}

void retro_modex_palette_load(const uint8_t *palette)
{
    uint16_t i;

    outp(VGA_DAC_WRITE_ADDR, 0);
    for (i = 0; i < 768; i++) {
        outp(VGA_DAC_DATA, palette[i]);
    }
}

/* Static palette buffer for fade effects */
static uint8_t g_palette_buffer[768];

void retro_modex_palette_fade_out(uint8_t steps, uint8_t delay_ms)
{
    uint8_t current[768];
    int i, step;
    
    /* Read current palette */
    outp(0x3C7, 0);  /* DAC read address */
    for (i = 0; i < 768; i++) {
        current[i] = inp(VGA_DAC_DATA);
    }
    
    /* Fade to black in steps */
    for (step = steps; step > 0; step--) {
        /* Wait for VBLANK to avoid snow */
        while ((inp(VGA_INPUT_STATUS) & 0x08) == 0);
        
        /* Set scaled palette */
        outp(VGA_DAC_WRITE_ADDR, 0);
        for (i = 0; i < 768; i++) {
            outp(VGA_DAC_DATA, (current[i] * step) / steps);
        }
        
        /* Simple delay */
        if (delay_ms > 0) {
            delay(delay_ms);
        }
    }
    
    /* Ensure fully black */
    outp(VGA_DAC_WRITE_ADDR, 0);
    for (i = 0; i < 768; i++) {
        outp(VGA_DAC_DATA, 0);
    }
}

void retro_modex_palette_fade_in(const uint8_t *target_palette,
                                  uint8_t steps, uint8_t delay_ms)
{
    int i, step;
    
    /* Fade from black to target in steps */
    for (step = 1; step <= steps; step++) {
        /* Wait for VBLANK to avoid snow */
        while ((inp(VGA_INPUT_STATUS) & 0x08) == 0);
        
        /* Set scaled palette */
        outp(VGA_DAC_WRITE_ADDR, 0);
        for (i = 0; i < 768; i++) {
            outp(VGA_DAC_DATA, (target_palette[i] * step) / steps);
        }
        
        /* Simple delay */
        if (delay_ms > 0) {
            delay(delay_ms);
        }
    }
    
    /* Ensure exact target palette */
    retro_modex_palette_load(target_palette);
}

/* ============================================================================
 * VRAM DIRECT ACCESS
 * ============================================================================ */

void retro_modex_vram_write(uint16_t dest_offset, uint8_t plane_mask,
                             const uint8_t *data, uint16_t count)
{
    select_write_planes(plane_mask);
    _fmemcpy(g_vram + dest_offset, data, count);
    select_write_planes(0x0F);
}

void retro_modex_vram_write_rect_planar(uint16_t dest_offset,
                                         const uint8_t *plane_major_data,
                                         uint16_t width_bytes,
                                         uint16_t height_rows,
                                         uint16_t dest_stride,
                                         uint16_t source_stride,
                                         uint16_t source_plane_stride)
{
    uint32_t source_span;
    uint16_t row;
    uint8_t plane;

    source_span = (uint32_t)source_stride * height_rows;
    if (!plane_major_data || !width_bytes || !height_rows ||
        width_bytes > source_stride ||
        source_span > source_plane_stride) return;

    if (source_stride == width_bytes &&
        source_span == source_plane_stride) {
        modex_restore_bg_ram_rect(
            dest_offset, (uint8_t __far *)plane_major_data,
            width_bytes, height_rows, dest_stride);
        return;
    }

    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x40);
    for (plane = 0; plane < 4; plane++) {
        const uint8_t *source = plane_major_data +
            (uint32_t)plane * source_plane_stride;

        select_write_planes((uint8_t)(1u << plane));
        for (row = 0; row < height_rows; row++) {
            _fmemcpy(g_vram + dest_offset + row * dest_stride,
                     source + row * source_stride, width_bytes);
        }
    }
    select_write_planes(0x0F);
}

void retro_modex_vram_read(uint16_t src_offset, uint8_t plane,
                            uint8_t *data, uint16_t count)
{
    select_read_plane(plane);
    _fmemcpy(data, g_vram + src_offset, count);
}

void retro_modex_vram_copy(uint16_t dest_offset, uint16_t src_offset,
                            uint16_t count)
{
    /* Use VGA latches for fast 4-plane copy */
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x01);  /* Write Mode 1 */
    
    select_write_planes(0x0F);
    
    /* Read-modify-write: read loads latches, write copies them */
    while (count--) {
        volatile uint8_t temp = g_vram[src_offset++];
        g_vram[dest_offset++] = temp;
    }
    
    /* Back to Write Mode 0 */
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x00);
}

void retro_modex_vram_copy_rect(uint16_t dest_offset,
                                uint16_t src_offset,
                                uint16_t width_bytes,
                                uint16_t height_rows,
                                uint16_t dest_stride,
                                uint16_t src_stride)
{
    if (!width_bytes || !height_rows) return;
    modex_copy_rect_vram(dest_offset, src_offset,
                         width_bytes, height_rows,
                         dest_stride, src_stride);
}

void retro_modex_vram_copy_rect_unpanned(uint16_t dest_offset,
                                         uint16_t src_offset,
                                         uint16_t width_bytes,
                                         uint16_t height_rows,
                                         uint16_t dest_stride,
                                         uint16_t src_stride,
                                         uint8_t pel_pan)
{
    uint16_t row;
    uint16_t column;
    uint8_t dest_plane;

    pel_pan &= 3;
    if (!pel_pan) {
        retro_modex_vram_copy_rect(
            dest_offset, src_offset, width_bytes, height_rows,
            dest_stride, src_stride);
        return;
    }
    if (!width_bytes || !height_rows) return;

    outp(VGA_GC_INDEX, VGA_GC_ENABLE_SR);
    outp(VGA_GC_DATA, 0x00);
    outp(VGA_GC_INDEX, VGA_GC_DATA_ROT);
    outp(VGA_GC_DATA, 0x00);
    outp(VGA_GC_INDEX, VGA_GC_BIT_MASK);
    outp(VGA_GC_DATA, 0xFF);
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x40);

    for (dest_plane = 0; dest_plane < 4; dest_plane++) {
        uint8_t source_pixel = (uint8_t)(dest_plane + pel_pan);
        uint8_t source_plane = (uint8_t)(source_pixel & 3);
        uint8_t source_byte = (uint8_t)(source_pixel >> 2);

        select_read_plane(source_plane);
        select_write_planes((uint8_t)(1u << dest_plane));
        for (row = 0; row < height_rows; row++) {
            uint16_t src = (uint16_t)(
                src_offset + row * src_stride + source_byte);
            uint16_t dest = (uint16_t)(
                dest_offset + row * dest_stride);

            for (column = 0; column < width_bytes; column++) {
                volatile uint8_t value = g_vram[src + column];
                g_vram[dest + column] = value;
            }
        }
    }

    select_read_plane(0);
    select_write_planes(0x0F);
}
