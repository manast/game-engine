/*
 * RINGVERT checks the rolling vertical ring against a chunky software image.
 * Read every newly uploaded tile row including margins, then every displayed
 * pixel from the actual CRTC start address after the flip. See RINGTEST.LOG.
 */
#include <conio.h>
#include <stdio.h>
#include <string.h>
#include <retro/cpu.h>
#include <retro/line_scroll.h>
#include <retro/modex.h>
#include <retro/modex_sprite_blit.h>
#include <retro/ring_scroll.h>

#define WIDTH      320
#define HEIGHT     200
#define SPLIT      124
#define STRIDE     RETRO_RING_STRIDE
#define TILE_COLS  (STRIDE / 2)
#define TILE_ROWS  19
#define PERIOD     (TILE_ROWS * 8)
#define SW         32
#define SH         16

static retro_ring_t g_ring;
static uint8_t __far g_list[RETRO_DRAW_LIST_BYTES(4)];
static retro_compiled_sprite_t __far *g_sprite;
static uint8_t __far g_pixels[SH][SW];
static uint8_t __far g_world[PERIOD][STRIDE * 4];
static uint8_t __far g_screen[HEIGHT][WIDTH];
static uint16_t __far g_map[TILE_ROWS][TILE_COLS];
static uint8_t __far g_tiles[TILE_ROWS * TILE_COLS * 64U];
static retro_line_t __far g_lines[HEIGHT - SPLIT];
static uint8_t __far g_floor[STRIDE * 4];
static volatile uint8_t __far * const vram = (uint8_t __far *)0xA0000000UL;

static uint16_t g_next, g_uploads, g_crossings, g_frame, g_pages, g_top;
static uint32_t g_bad;
static const char *g_error;
static uint16_t g_x, g_y, g_want, g_got;

static void mismatch(const char *error, uint16_t x, uint16_t y,
                     uint16_t want, uint16_t got)
{
    if (!g_bad++) {
        g_error = error;
        g_x = x;
        g_y = y;
        g_want = want;
        g_got = got;
    }
}

static uint8_t pixel(unsigned x, unsigned y)
{
    return (uint8_t)((x + 3*y) % 7 ? 97 + x*11 + y*17 : 0);
}

/* Permute all tile addresses, including offsets above 32767. The reference
 * keeps a linear image and never decodes the map or any of the VGA planes. */
static void prepare(void)
{
    unsigned x, y;
    for (y = 0; y < TILE_ROWS; y++)
        for (x = 0; x < TILE_COLS; x++)
            g_map[y][x] = ((y*TILE_COLS + x)*5 + 13) % (TILE_ROWS*TILE_COLS) * 64;
    for (y = 0; y < PERIOD; y++) {
        for (x = 0; x < STRIDE * 4; x++) {
            uint16_t at = g_map[y/8][x/8] + (y&7)*8 + (x&3)*2 + ((x>>2)&1);
            g_tiles[at] = g_world[y][x] = (uint8_t)(x*17 + y*31 + ((x*y)>>4));
        }
    }
    for (y = 0; y < SH; y++)
        for (x = 0; x < SW; x++)
            g_pixels[y][(x&3)*(SW/4) + x/4] = pixel(x,y);
    for (x = 0; x < STRIDE * 4; x++)
        g_floor[(x&3)*STRIDE + x/4] = (uint8_t)(x*7 + 3);
    for (y = 0; y < HEIGHT - SPLIT; y++) {
        g_lines[y].row = g_floor;
        g_lines[y].plane_pitch = STRIDE;
        g_lines[y].x = 0;
    }
}

static void upload(uint16_t y, uint16_t dest)
{
    unsigned p, x, row = y % PERIOD;
    if (y != g_next) mismatch("upload y", 0, y, g_next, y);
    if (dest & 3) mismatch("alignment", 0, y, 0, dest & 3);
    g_next++;
    g_uploads++;
    if (dest > 0xFFFFU - (STRIDE - 1)) g_crossings++;
    modex_ring_upload_tiles8(g_map[row/8], g_tiles + (row&7)*8, dest);
    outp(0x3C4, 2);
    if ((inp(0x3C5) & 15) != 15) mismatch("plane mask", 0, y, 15, inp(0x3C5));
    for (p = 0; p < 4; p++) {
        modex_set_plane_read_write(p);
        for (x = p; x < 4*STRIDE; x += 4) {
            uint8_t got = vram[(uint16_t)(dest + x/4)];
            if (got != g_world[row][x])
                mismatch("tile", x, y, g_world[row][x], got);
        }
    }
    modex_restore_all_planes();
}

static void background(uint16_t rows)
{
    unsigned y, x;
    for (y = 0; y < rows; y++)
        _fmemcpy(g_screen[y], g_world[(uint16_t)(g_top+y) % PERIOD] + 4, WIDTH);
    for (; y < HEIGHT; y++)
        for (x = 0; x < WIDTH; x++)
            g_screen[y][x] = (uint8_t)((x+4)*7 + 3);
}

static void sprite(int sx, int sy)
{
    int x, y;
    retro_ring_add(&g_ring, g_sprite, sx, sy);
    for (y = 0; y < SH; y++) {
        if (sy+y < g_ring.clip_top || sy+y >= g_ring.clip_bottom) continue;
        for (x = 0; x < SW; x++) {
            uint8_t c = pixel(x,y);
            if (c && sx+x >= 0 && sx+x < WIDTH) g_screen[sy+y][sx+x] = c;
        }
    }
}

static void compare(const char *phase, uint16_t start, uint16_t rows)
{
    unsigned p, x, y;
    for (p = 0; p < 4; p++) {
        modex_set_plane_read_write(p);
        for (y = 0; y < rows; y++) {
            uint16_t at = start + y*STRIDE;
            for (x = p; x < WIDTH; x += 4) {
                uint8_t got = vram[at++];
                if (got != g_screen[y][x])
                    mismatch(phase, x, y, g_screen[y][x], got);
            }
        }
    }
    modex_restore_all_planes();
    g_pages++;
}

static uint16_t displayed(void)
{
    uint16_t start;
    outp(0x3D4, 0x0C);
    start = (uint16_t)inp(0x3D5) << 8;
    outp(0x3D4, 0x0D);
    return start | inp(0x3D5);
}

static void travel(uint16_t rows, int direction, uint16_t distance)
{
    uint16_t i, initial = 65120, before = g_uploads;
    g_next = g_top = initial;
    retro_ring_init_vertical(&g_ring, g_top, upload, rows, HEIGHT, g_list, 4);
    if (g_uploads - before != rows)
        mismatch("priming", 0, 0, rows, g_uploads - before);
    retro_ring_prime_pages(&g_ring);
    background(rows);
    compare("prime A", g_ring.page_base[0]+1, rows);
    compare("prime B", g_ring.page_base[1]+1, rows);

    /* Each hidden page can be zero, one or two rows behind. Reverse
     * immediately, pause and reverse again around the long runs. */
    for (i = 0; i < distance*2 + 12 && !g_bad; i++) {
        static const int8_t turns[] = { 0, 1, -1, 0, 0, 1, 0, -1, 1, -1, 0, 0 };
        int step = direction * (i < 6 ? turns[i] : i < distance+6 ? 1 :
                   i < distance*2+6 ? -1 : turns[i-distance*2]);
        uint16_t start, page = g_ring.hidden, seam;
        int x = (int)(i*13 % 339) - 13, y = (int)(i*17 % 209) - 8;
        g_top += step;
        g_next = g_top + (step > 0 ? rows - 1 : 0);
        before = g_uploads;
        retro_ring_scroll_y(&g_ring, g_top, upload);
        if (g_uploads - before != (step != 0))
            mismatch("upload count", 0, 0, step != 0, g_uploads - before);
        if (g_ring.pan || g_ring.lead != 4 || g_ring.left != 4)
            mismatch("offset", 0, 0, 4, g_ring.lead);
        start = g_ring.page_base[page] + (g_top - initial)*STRIDE + 1;
        if (rows < HEIGHT)
            modex_draw_lines(g_lines, NULL, HEIGHT - rows,
                             RETRO_RING_LINES(&g_ring, rows), STRIDE);
        background(rows);
        if (i % 31 == 0) compare("restore", start, HEIGHT);

        g_ring.clip_top = i%5 ? 0 : 7;
        g_ring.clip_bottom = i%3 ? HEIGHT : HEIGHT - 11;
        /* Place one sprite across the wrap itself whenever it is on screen.
         * Leave the list empty regularly to expose all previous dirty cells. */
        if (i%11 < 9) {
            seam = 1U - start;
            if (seam < HEIGHT*STRIDE)
                sprite((int)(seam%STRIDE)*4 - 4 - SW/2, seam/STRIDE - SH/2);
            sprite(x,y);
            sprite(x+9,y-5);
            sprite(i&1 ? -5 : WIDTH-11, rows - SH/2);
        }
        retro_ring_draw(&g_ring);
        retro_ring_flip(&g_ring);
        if (g_ring.hidden != (page ^ 1))
            mismatch("flip", 0, 0, page ^ 1, g_ring.hidden);
        if (displayed() != start)
            mismatch("CRTC", 0, 0, start, displayed());
        compare("display", displayed(), HEIGHT);
        if (!g_bad) g_frame++;
    }
    retro_ring_hold(&g_ring);
    if (displayed() != 1) mismatch("held CRTC", 0, 0, 1, displayed());
    compare("held frame", displayed(), HEIGHT);
}

/* Retire B directly, then A overlapping the beginning and the end
 * of the aperture. Each new master must leave the held picture intact. */
static void handoff(int direction, uint16_t frames)
{
    uint16_t i;
    g_next = g_top = 400;
    retro_ring_init_vertical(&g_ring, g_top, upload, HEIGHT, HEIGHT, g_list, 4);
    compare("hold during init", 1, HEIGHT);
    for (i = 0; i < frames; i++) {
        g_top += direction;
        g_next = g_top + (direction > 0 ? HEIGHT - 1 : 0);
        retro_ring_scroll_y(&g_ring, g_top, upload);
        if (!i) compare("hold during first draw", 1, HEIGHT);
        background(HEIGHT);
        sprite(58+i, 66);
        retro_ring_draw(&g_ring);
        retro_ring_flip(&g_ring);
        g_frame++;
        compare("new page", displayed(), HEIGHT);
    }
    retro_ring_hold(&g_ring);
    if (displayed() != 1) mismatch("held CRTC", 0, 0, 1, displayed());
    compare("moved frame", displayed(), HEIGHT);
}

int main(void)
{
    retro_modex_state_t state;
    retro_sprite_pool_t pool;
    FILE *log;
    if (!retro_require_386()) return 1;
    prepare();
    retro_sprite_pool_init(&pool, 0xF000);
    g_sprite = retro_sprite_pool_compile(&pool, &g_pixels[0][0], SW, SH, STRIDE);
    if (!g_sprite) return 2;
    g_sprite->pixels = 0; /* also exercise the compiled-only clipping path */
    if (retro_modex_init_ex(HEIGHT, STRIDE, &state) != RETRO_MODEX_OK) return 3;
    travel(HEIGHT, 1, 810);
    if (!g_bad) travel(SPLIT, -1, 96);
    if (!g_bad) handoff(1, 1);
    if (!g_bad) handoff(1, 2);
    if (!g_bad) handoff(-1, 2);
    retro_modex_shutdown();
    log = fopen("RINGTEST.LOG", "w");
    if (!log) return 4;
    fprintf(log, "%s: %u flips, %u pages compared, %u tile rows, %u uploads "
            "across FFFFh, %lu errors\n", g_bad ? "FAIL" : "PASS", g_frame,
            g_pages, g_uploads, g_crossings, g_bad);
    if (g_bad)
        fprintf(log, "%s at top %u (%u,%u), expected %u got %u\n",
                g_error, g_top, g_x, g_y, g_want, g_got);
    fclose(log);
    return g_bad != 0;
}
