/*
 * VGA masked blit test - calling ASM blitter with simple local data.
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>

#include "retro/vga.h"
#include "retro/debug.h"
#include "retro/sprite_blitter.h"

#define SCREEN_STRIDE   40  /* 320 pixels / 8 = 40 bytes per scanline */

/* Simple 16x16 ball mask and plane data - marked far so segment is valid */
static const uint8_t __far g_mask[32] = {
    0x07, 0xE0, 0x1F, 0xF8, 0x3F, 0xFC, 0x7F, 0xFE,
    0x7F, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFE,
    0x7F, 0xFE, 0x3F, 0xFC, 0x1F, 0xF8, 0x07, 0xE0
};

/* Plane 0 + 2 = magenta ball */
static const uint8_t __far g_plane0[32] = {
    0x07, 0xE0, 0x1F, 0xF8, 0x3F, 0xFC, 0x7F, 0xFE,
    0x7F, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFE,
    0x7F, 0xFE, 0x3F, 0xFC, 0x1F, 0xF8, 0x07, 0xE0
};

static const uint8_t __far g_plane1[32] = {0};

static const uint8_t __far g_plane2[32] = {
    0x07, 0xE0, 0x1F, 0xF8, 0x3F, 0xFC, 0x7F, 0xFE,
    0x7F, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFE,
    0x7F, 0xFE, 0x3F, 0xFC, 0x1F, 0xF8, 0x07, 0xE0
};

static const uint8_t __far g_plane3[32] = {0};

/* Draw a marker at (x, y) to show progress - pure C, no blitter */
static void draw_marker(uint16_t x, uint16_t y, uint8_t color)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t offset = (uint16_t)(y * SCREEN_STRIDE + (x / 8));
    
    /* Enable planes based on color */
    outp(0x03C4, 0x02);
    outp(0x03C5, color & 0x0F);
    
    vram[offset] = 0xFF;
    vram[offset + SCREEN_STRIDE] = 0xFF;
}

int main(void)
{
    RetroSpriteBlitCommand cmd;

    retro_debug_serial_init(RETRO_DEBUG_SERIAL_DIV_9600);
    retro_debug_serial_write("blit_smoketest: start\n");

    retro_vga_set_mode(VGA_MODE_0DH);
    retro_vga_clear_screen(0x01);  /* blue background */
    
    /* Marker 1: white block at top-left = mode set OK */
    draw_marker(8, 8, 0x0F);
    
    retro_debug_serial_write("blit_smoketest: mode set, screen cleared\n");

    /* Build command struct */
    memset(&cmd, 0, sizeof(cmd));
    cmd.width_bytes = 2;
    cmd.height_lines = 16;
    cmd.dest_stride_bytes = SCREEN_STRIDE;
    cmd.dest_segment = 0xA000;
    cmd.dest_offset = (uint16_t)(50 * SCREEN_STRIDE + (100 / 8));
    cmd.mask = g_mask;
    cmd.planes[0] = g_plane0;
    cmd.planes[1] = g_plane1;
    cmd.planes[2] = g_plane2;
    cmd.planes[3] = g_plane3;

    /* Marker 2: green block = about to call blitter */
    draw_marker(24, 8, 0x02);
    
    retro_debug_serial_write("blit_smoketest: cmd built, calling blitter\n");
    retro_sprite_masked_blit_planar(&cmd);
    
    /* Marker 3: red block = blitter returned */
    draw_marker(40, 8, 0x04);
    
    retro_debug_serial_write("blit_smoketest: blitter returned\n");

    retro_debug_serial_write("blit_smoketest: waiting for key\n");
    while (!kbhit()) {
        /* wait */
    }
    getch();

    retro_vga_set_mode(VGA_MODE_TEXT);
    retro_debug_serial_write("blit_smoketest: done\n");
    return 0;
}
