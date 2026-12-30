/*
 * Checks the ring scroll, line scroll and draw list against a software model.
 *
 * Scrolls through more than one full 64 KB wrap with random sprites, and
 * compares every visible pixel of the hidden page on many frames. Results go
 * to RINGTEST.LOG.
 */

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <retro/cpu.h>
#include <retro/line_scroll.h>
#include <retro/modex.h>
#include <retro/modex_sprite_blit.h>
#include <retro/ring_scroll.h>

#define SKY_ROWS    108
#define ROWS        200
#define SRC_COLUMNS 100
#define SPRITES     24
#define DRIFT_ROWS  44              /* lines that drift with the sky */
#define KINDS       5

static retro_ring_t g_ring;
static uint8_t __far g_list[RETRO_DRAW_LIST_BYTES(SPRITES)];
static const uint8_t __far * __far g_rows[SKY_ROWS];
static retro_line_t __far g_lines[ROWS - SKY_ROWS];
static uint32_t __far g_cells[DRIFT_ROWS];
static uint16_t g_wave[DRIFT_ROWS], g_drawn_wave[2][DRIFT_ROWS];
static uint8_t __far g_texture[4 * (SRC_COLUMNS + 85)];
static uint8_t __far g_expect[ROWS][320];
static uint8_t __far *g_pixels[KINDS];
static const uint8_t g_size[KINDS][2] = {
    { 16, 16 }, { 8, 8 }, { 32, 32 }, { 5, 11 }, { 48, 40 }
};

static uint8_t sky_pixel(uint16_t x, uint16_t y)
{
    return (uint8_t)(1 + (x * 7 + y * 13 + ((x * y) >> 5)) % 250);
}

static uint8_t sprite_pixel(uint8_t kind, uint16_t x, uint16_t y)
{
    uint8_t row_bytes = (uint8_t)((g_size[kind][0] + 3) >> 2);
    return g_pixels[kind][(y * 4 + (x & 3)) * row_bytes + (x >> 2)];
}

int main(void)
{
    retro_modex_state_t state;
    retro_ring_source_t source;
    retro_sprite_pool_t pool;
    retro_compiled_sprite_t __far *sprites[KINDS];
    uint8_t __far *vram = (uint8_t __far *)0xA0000000UL;
    uint32_t scroll = 0;
    uint32_t bad = 0;
    uint16_t checked = 0;
    uint16_t frame, i, x, y;
    FILE *log;

    retro_require_386();
    for (y = 0; y < SKY_ROWS; y++) {
        uint8_t __far *row = (uint8_t __far *)_fmalloc(SRC_COLUMNS * 4);
        if (!row) return 2;
        g_rows[y] = row;
        for (x = 0; x < SRC_COLUMNS * 4; x++) {
            row[(x & 3) * SRC_COLUMNS + (x >> 2)] = sky_pixel(x, y);
        }
    }
    for (x = 0; x < (SRC_COLUMNS + 85) * 4; x++) {
        g_texture[(x & 3) * (SRC_COLUMNS + 85) + (x >> 2)] =
            sky_pixel(x % (SRC_COLUMNS * 4), 500);
    }
    retro_sprite_pool_init(&pool, 0xF000);
    for (i = 0; i < KINDS; i++) {
        uint16_t bytes = (uint16_t)((g_size[i][0] + 3) & ~3) * g_size[i][1];
        uint8_t row_bytes = (uint8_t)((g_size[i][0] + 3) >> 2);
        g_pixels[i] = (uint8_t __far *)_fmalloc(bytes);
        if (!g_pixels[i]) return 2;
        _fmemset(g_pixels[i], 0, bytes);
        for (y = 0; y < g_size[i][1]; y++) {
            for (x = 0; x < g_size[i][0]; x++) {
                if (rand() % 5) {
                    g_pixels[i][(y * 4 + (x & 3)) * row_bytes + (x >> 2)] =
                        (uint8_t)(1 + rand() % 255);
                }
            }
        }
        sprites[i] = retro_sprite_pool_compile(
            &pool, g_pixels[i], g_size[i][0], g_size[i][1],
            RETRO_RING_STRIDE);
        if (!sprites[i]) return 3;
    }

    if (retro_modex_init_ex(ROWS, RETRO_RING_STRIDE, &state)
        != RETRO_MODEX_OK) return 1;
    source.rows = g_rows;
    source.columns = SRC_COLUMNS;
    retro_ring_init(&g_ring, &source, SKY_ROWS, ROWS, g_list, SPRITES);

    for (frame = 0; frame < 9000; frame++) {
        uint8_t check = frame % 97 < 3 || (g_ring.page > 0xBE00 &&
                                           frame % 11 == 0);

        /* Mostly normal speeds, sometimes a jump, sometimes standing still. */
        scroll += frame % 50 == 0 ? rand() % 300 : rand() % 60;
        retro_ring_scroll(&g_ring, scroll);
        for (y = SKY_ROWS; y < ROWS; y++) {
            retro_line_t __far *line = &g_lines[y - SKY_ROWS];
            line->row = g_texture;
            line->plane_pitch = SRC_COLUMNS + 85;
            line->x = rand() % (SRC_COLUMNS * 4);
        }
        /* The first ones drift with the sky, and now and then one of them
         * moves by itself. Only what changed is drawn. */
        for (y = 0; y < DRIFT_ROWS; y++) {
            uint16_t *drawn = &g_drawn_wave[g_ring.hidden][y];
            if (rand() % 8 == 0) g_wave[y] = rand() % 13;
            g_cells[y] = g_ring.stale[(SKY_ROWS + y) >> 2];
            if (*drawn != g_wave[y]) g_cells[y] = RETRO_RING_ALL_CELLS;
            *drawn = g_wave[y];
            g_lines[y].x = (uint16_t)((scroll + g_wave[y] + SRC_COLUMNS * 4 -
                                       g_ring.lead) % (SRC_COLUMNS * 4));
        }
        modex_draw_lines(g_lines, g_cells, DRIFT_ROWS,
                         RETRO_RING_LINES(&g_ring, SKY_ROWS),
                         RETRO_RING_STRIDE);
        modex_draw_lines(g_lines + DRIFT_ROWS, NULL,
                         ROWS - SKY_ROWS - DRIFT_ROWS,
                         RETRO_RING_LINES(&g_ring, SKY_ROWS + DRIFT_ROWS),
                         RETRO_RING_STRIDE);
        if (check) {
            for (y = 0; y < ROWS; y++) {
                for (x = 0; x < 320; x++) {
                    g_expect[y][x] = y < SKY_ROWS
                        ? sky_pixel((uint16_t)((scroll + x) %
                                    (SRC_COLUMNS * 4)), y)
                        : sky_pixel((g_lines[y - SKY_ROWS].x + g_ring.lead +
                                     x) % (SRC_COLUMNS * 4), 500);
                }
            }
        }
        g_ring.clip_top = frame % 3 ? 0 : 50;
        g_ring.clip_bottom = frame % 5 ? ROWS : 150;
        for (i = 0; i < SPRITES; i++) {
            uint8_t kind = (uint8_t)(rand() % KINDS);
            int16_t sx = rand() % 400 - 50;
            int16_t sy = rand() % 260 - 40;

            retro_ring_add(&g_ring, sprites[kind], sx, sy);
            if (!check) continue;
            for (y = 0; y < g_size[kind][1]; y++) {
                int16_t py = sy + y;
                if (py < g_ring.clip_top || py >= g_ring.clip_bottom) continue;
                for (x = 0; x < g_size[kind][0]; x++) {
                    int16_t px = sx + x;
                    uint8_t c = sprite_pixel(kind, x, y);
                    if (c && px >= 0 && px < 320) g_expect[py][px] = c;
                }
            }
        }
        retro_ring_draw(&g_ring);
        if (check) {
            uint16_t start = RETRO_RING_ADDRESS(&g_ring, 0);
            checked++;
            for (x = 0; x < 320; x++) {
                uint16_t column = (x + g_ring.pan) >> 2;
                modex_set_plane_read_write((uint8_t)((x + g_ring.pan) & 3));
                for (y = 0; y < ROWS; y++) {
                    uint16_t at = start + y * RETRO_RING_STRIDE + column;
                    if (vram[at] != g_expect[y][x]) bad++;
                }
            }
            modex_restore_all_planes();
        }
        /* The real flip waits for the retrace, which this test does not need. */
        if (frame % 100 == 0) {
            retro_ring_flip(&g_ring);
        } else {
            g_ring.hidden ^= 1;
        }
        if (bad) break;
    }
    retro_modex_shutdown();
    log = fopen("RINGTEST.LOG", "w");
    if (log) {
        fprintf(log, "%s: frame %u, %u pages compared, %lu wrong pixels, "
                     "scroll %lu, pan %u, page %04X\n", bad ? "FAIL" : "PASS",
                frame, checked, bad, scroll, g_ring.pan, g_ring.page);
        fclose(log);
    }
    return bad != 0;
}
