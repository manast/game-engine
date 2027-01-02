/* The Drowned Bell. A camera study for Skipstone, built separately.
 * The 200-row window follows the tunnel. Arrows trim the pilot's course. */
#include <conio.h>
#include <malloc.h>
#include <stdio.h>
#include <retro/cpu.h>
#include <retro/keyboard.h>
#include <retro/modex.h>
#include <retro/ring_scroll.h>
#include "../src/art.h"

#define HEIGHT 252
#define WIDTH 512
#define CENTER 96
#define DUST 80                 /* private indices used only in this study */
#define CAPACITY 16
#define WATER 85               /* two eight-ink waterfall cycles */

#if HEIGHT != RETRO_RING_MAX_ROWS
#error Build the cavern and the ring with the same page height
#endif

static retro_ring_t ring;
static const uint8_t __far * __far rows[HEIGHT];
static uint8_t __far list[RETRO_DRAW_LIST_BYTES(CAPACITY)];
static uint8_t palette[768], camera[WIDTH], course[WIDTH], tilt[WIDTH], sparkle[WIDTH];
static uint8_t cycle[8][48];
static retro_sprite_pool_t pool;
static struct {
    retro_compiled_sprite_t __far *code;
    int8_t x, y;
} parts[DUST + 4];

static void put(unsigned id, int x, int y)
{
    retro_ring_add(&ring, parts[id].code, x - parts[id].x, y - parts[id].y);
}

/* The study uses one small, uncompressed overlay. Row and sprite bytes are
 * already planar. The final dword is the size of the appended data. */
static int load(FILE *file)
{
    int i, j, k;
    long size;
    if (fseek(file, -4L, SEEK_END) || !fread(&size, 4, 1, file) ||
        size < WIDTH * (long)HEIGHT || size > 200000L ||
        fseek(file, -4L - size, SEEK_END)) return 0;
    if (!fread(palette, sizeof(palette), 1, file) || !fread(camera, WIDTH, 1, file) ||
        !fread(course, WIDTH, 1, file) || !fread(tilt, WIDTH, 1, file) ||
        !fread(sparkle, WIDTH, 1, file)) return 0;
    for (i = 0; i < WIDTH; i++) {
        if (camera[i] > HEIGHT - 200 || tilt[i] > 8) return 0;
    }
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 16; j++) {
            for (k = 0; k < 3; k++) {
                cycle[i][3*j+k] = palette[3*(WATER + (j & 8) + ((j-i) & 7)) + k];
            }
        }
    }
    for (i = 0; i < HEIGHT; i++) {
        uint8_t __far *row = _fmalloc(WIDTH);
        if (!row || !fread(row, WIDTH, 1, file)) return 0;
        rows[i] = row;
    }
    retro_sprite_pool_init(&pool, 0x4000);
    for (;;) {
        int id = fgetc(file), w, h;
        uint8_t __far *pixels;
        if (id == 255) break;
        if (id < 0 || id >= DUST + 4) return 0;
        w = fgetc(file);
        h = fgetc(file);
        if (w < 4 || (w & 3) || w > 64 || h < 1 || h > 64) return 0;
        parts[id].x = (int8_t)fgetc(file);
        parts[id].y = (int8_t)fgetc(file);
        pixels = _fmalloc(w*h);
        if (!pixels || !fread(pixels, w*h, 1, file)) return 0;
        parts[id].code = retro_sprite_pool_compile(&pool, pixels, w, h, RETRO_RING_STRIDE);
        if (!parts[id].code) return 0;
    }
    for (i = 0; i < 9; i++) if (!parts[SPR_HERO + i].code) return 0;
    for (i = 0; i < 4; i++) if (!parts[DUST + i].code) return 0;
    return parts[SPR_FLAME + 4].code && parts[SPR_FLAME + 5].code && parts[SPR_GUN].code;
}

static void fly(void)
{
    uint32_t frame;
    int x = CENTER, offset = 0, pose = 4;
    for (frame = 0; ; frame++) {
        int i = (uint16_t)frame & (WIDTH - 1), top = camera[i], k, y, bank;
        retro_keyboard_update();
        if (retro_key_down(KEY_ESC)) return;
        if (retro_key_down(KEY_UP) && offset > -26) offset--;
        if (retro_key_down(KEY_DOWN) && offset < 26) offset++;
        if (retro_key_down(KEY_LEFT) && x > 46) x--;
        if (retro_key_down(KEY_RIGHT) && x < 256) x++;
        k = (i + x - CENTER) & (WIDTH - 1);
        y = course[k] + offset;
        if (y < top + 12) y = top + 12;
        if (y > top + 188) y = top + 188;
        bank = retro_key_down(KEY_UP) ? 0 : retro_key_down(KEY_DOWN) ? 8 : tilt[k];
        if (!(i & 3)) pose += (bank > pose) - (bank < pose);

        ring.clip_top = top;
        ring.clip_bottom = top + 200;
        retro_ring_scroll(&ring, frame);
        /* Faint flecks of dust cross the view twice as fast as the rock. */
        for (k = 0; k < 12; k++) {
            int t = (k * 43 + (i >> 1)) & (WIDTH - 1);
            int dx = ((k * 137 - i * 2) & (WIDTH - 1)) - 4;
            int dy = course[(i + dx - CENTER) & (WIDTH - 1)] + (k * 23 % 79) - 39 + sparkle[t];
            if (dx < 324) put(DUST + ((t >> 4) & 3), dx, dy);
        }
        put(SPR_FLAME + 4 + ((i >> 1) & 1), x - 21, y);
        put(SPR_HERO + pose, x, y);
        put(SPR_GUN, x + 1, y + 4);
        retro_ring_draw(&ring);
        RETRO_RING_QUEUE_VIEW(&ring, top);
        while (!(inp(0x3DA) & 8)) {}
        retro_ring_finish_flip(&ring);
        if (!(i & 3)) retro_modex_palette_set_range(WATER, 16, cycle[(i >> 2) & 7]);
    }
}

int main(int argc, char **argv)
{
    retro_modex_state_t state;
    retro_ring_source_t source;
    FILE *file;
    int ok;

    if (!retro_require_386()) return 1;
    file = argc ? fopen(argv[0], "rb") : NULL;
    if (!file) return 2;
    ok = load(file);
    fclose(file);
    if (!ok) return 2;
    source.rows = rows;
    source.columns = WIDTH / 4;
    if (retro_modex_init_ex(200, RETRO_RING_STRIDE, &state) != RETRO_MODEX_OK) return 3;
    retro_ring_init(&ring, &source, HEIGHT, HEIGHT, list, CAPACITY);
    retro_ring_prime_pages(&ring);
    retro_modex_palette_load(palette);
    retro_keyboard_init();
    fly();
    retro_keyboard_shutdown();
    retro_modex_shutdown();
    return 0;
}
