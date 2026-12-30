#include <retro/modex_surface.h>
#include <retro/modex_blit.h>

#include <conio.h>
#include <dos.h>

#define VGA_SEQ_INDEX 0x3C4
#define VGA_SEQ_DATA  0x3C5
#define VGA_MAP_MASK  0x02
#define VGA_GC_INDEX  0x3CE
#define VGA_GC_DATA   0x3CF

static uint8_t __far *s_vram = (uint8_t __far *)0xA0000000L;

void retro_modex_surface_init(retro_modex_surface_t *surface,
                              uint16_t base, uint16_t stride,
                              uint16_t width, uint16_t height)
{
    if (!surface) return;

    surface->base = base;
    surface->stride = stride;
    surface->width = width;
    surface->height = height;
}


void retro_modex_surface_fill_rect(const retro_modex_surface_t *surface,
                                   int16_t x, int16_t y,
                                   int16_t width, int16_t height,
                                   uint8_t color)
{
    int16_t x_end;
    int16_t y_end;
    int16_t first_x;
    int16_t pixel_x;
    int16_t row;
    uint8_t plane;

    if (!surface || width <= 0 || height <= 0) return;

    x_end = x + width;
    y_end = y + height;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x_end > (int16_t)surface->width) x_end = surface->width;
    if (y_end > (int16_t)surface->height) y_end = surface->height;
    if (x >= x_end || y >= y_end) return;

    outp(VGA_GC_INDEX, 0x01); outp(VGA_GC_DATA, 0x00);
    outp(VGA_GC_INDEX, 0x03); outp(VGA_GC_DATA, 0x00);
    outp(VGA_GC_INDEX, 0x05); outp(VGA_GC_DATA, 0x40);
    outp(VGA_GC_INDEX, 0x08); outp(VGA_GC_DATA, 0xFF);
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    for (plane = 0; plane < 4; plane++) {
        first_x = x;
        while (first_x < x_end && (first_x & 3) != plane) first_x++;
        if (first_x >= x_end) continue;

        outp(VGA_SEQ_DATA, 1 << plane);
        for (row = y; row < y_end; row++) {
            uint16_t offset = surface->base + row * surface->stride;
            for (pixel_x = first_x; pixel_x < x_end; pixel_x += 4)
                s_vram[offset + (pixel_x >> 2)] = color;
        }
    }
    outp(VGA_SEQ_DATA, 0x0F);
}

int retro_modex_surface_draw_tile(const retro_modex_surface_t *surface,
                                  int16_t x, int16_t y,
                                  uint16_t source_vram,
                                  uint16_t source_stride)
{
    uint16_t dest_vram;

    if (!surface || x < 0 || y < 0 || (x & 3) != 0 ||
        surface->width < RETRO_MODEX_SURFACE_TILE_SIZE ||
        surface->height < RETRO_MODEX_SURFACE_TILE_SIZE ||
        x > (int16_t)(surface->width - RETRO_MODEX_SURFACE_TILE_SIZE) ||
        y > (int16_t)(surface->height - RETRO_MODEX_SURFACE_TILE_SIZE))
        return 0;

    dest_vram = surface->base + y * surface->stride + (x >> 2);
    if (source_stride == RETRO_MODEX_SURFACE_PACKED_TILE_STRIDE) {
        modex_blit_tile(dest_vram, source_vram, surface->stride);
    } else if (source_stride == surface->stride) {
        modex_blit_tile_interleaved(dest_vram, source_vram, surface->stride);
    } else {
        return 0;
    }

    return 1;
}
