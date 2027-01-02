/*
 * Skipstone: a side-scrolling shooter.
 *
 *   Sky and ruins       ring-buffer hardware scroll, cleaned from a master copy.
 *                       Twelve chunks of 128 pixels make a stage of any length.
 *   Lake and causeway   one source row and pixel offset per screen line
 *   Everything else     compiled sprites in a single four-plane pass
 *
 * Arrows steer, Z fires, X changes the weapon, C throws a bomb.
 * Esc returns to the title. Press Esc again to quit.
 *
 *   SKIP                    play
 *   SKIP /N                 play without sound
 *   SKIP /T [first [n]]     time n frames from frame `first`, write SKIP.LOG
 *                           60000 is the title, 60001 to 60004 are the demos
 *                           60005 is the ending, 80000 starts the Moon Gate
 *   SKIP /P [first [n]]     the same, but music runs in the main loop, for the
 *                           timing model in tools
 */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <retro/compiled_sprite.h>
#include <retro/cpu.h>
#include <retro/keyboard.h>
#include <retro/line_scroll.h>
#include <retro/modex.h>
#include <retro/ring_strips.h>
#define ART_TABLES
#include "skip.h"

#define MAX_ITEMS     160
#define PIT_RATE      1193182UL
#define FRAME_CLOCKS  17025U        /* PIT clocks in one 70 Hz frame */
#define BUSY_CLOCKS   12500U        /* 10.5 ms of work: see g_crowded */
#define FULL_CLOCKS   12200U        /* 10.2 ms: no new enemies for now */
#define HEAVY_CLOCKS  14700U        /* 12.3 ms: the ship's mirror goes away */
/* The low word of the camera position is one turn of the floor:
 * 128 sky pixels, each with 9 fractional bits. */
#define SKY_SHIFT     9
#define FRONT_SPEED   (1U << SKY_SHIFT)
#define REEL_SPEED    (FRONT_SPEED / 8)
#define PLACES        16            /* of the chunk map: a power of 2 */

uint16_t g_time;

static retro_ring_t g_ring;
static uint8_t __far g_list[RETRO_DRAW_LIST_BYTES(MAX_ITEMS)];
static uint8_t g_map[PLACES];
static retro_line_t __far g_lines[ART_WATER_ROWS + ART_GROUND_MOST];
static uint32_t __far g_cells[ART_WATER_ROWS];
static int8_t g_wave[2][ART_WATER_ROWS];
static const uint8_t __far *g_palettes;
static uint32_t g_travel;
static uint16_t g_floor_origin;   /* retain the near bank across a change of sky */

/* Frames for which the lake stays calm and the colors wait, because there is
 * much to draw for this computer. */
static uint8_t g_crowded;
uint8_t g_heavy;                    /* frames without the ship's mirror */
uint8_t g_full;                     /* see FULL_CLOCKS */

/*--- clock ----------------------------------------------------------------*/

static void (__interrupt __far *g_old_timer)();
static volatile uint16_t g_periods;
static uint32_t g_period_clocks = 65536UL;

static void __interrupt __far timer_isr(void)
{
    g_periods++;
    _chain_intr(g_old_timer);
}

/* music_rate is the interrupt rate the music player uses, or 0. */
static void clock_start(uint16_t music_rate)
{
    uint16_t divisor = music_rate ? (uint16_t)(PIT_RATE / music_rate) : 0;

    g_period_clocks = divisor ? divisor : 65536UL;
    _disable();
    g_old_timer = _dos_getvect(0x08);
    _dos_setvect(0x08, timer_isr);
    outp(0x43, 0x34);               /* mode 2 counts single clocks */
    outp(0x40, divisor & 0xFF);
    outp(0x40, divisor >> 8);
    _enable();
}

static void clock_stop(void)
{
    if (!g_old_timer) return;
    _disable();
    _dos_setvect(0x08, g_old_timer);
    g_old_timer = 0;
    outp(0x43, 0x36);
    outp(0x40, 0);
    outp(0x40, 0);
    _enable();
}

/* Tunes may differ in the timer rate, so the clock stops for the change. */
void change_tune(const uint8_t __far *tune, uint16_t bytes)
{
    clock_stop();
    clock_start(sound_tune(tune, bytes));
}

static uint32_t clock_read(void)
{
    static uint16_t seen;
    static uint32_t wrapped;        /* the count wraps after 20 minutes */
    uint16_t periods, count;

    do {
        periods = g_periods;
        outp(0x43, 0);
        count = inp(0x40);
        count |= (uint16_t)inp(0x40) << 8;
    } while (periods != g_periods);
    if (periods < seen) wrapped += 65536UL;
    seen = periods;
    return (wrapped + periods) * g_period_clocks + (g_period_clocks - 1 - count);
}

#include "dive.inc"

/*--- sprites --------------------------------------------------------------*/

void put(uint16_t id, int16_t x, int16_t y)
{
    const sprite_t __far *s = g_sprites + id;

    if (!s->code) return;               /* it belongs to another stage */
    x -= s->origin_x;
    y -= s->origin_y;
    if (s->shape) {
        retro_ring_add_shaped(&g_ring, s->code, g_shapes + s->shape, x, y);
    } else {
        retro_ring_add(&g_ring, s->code, x, y);
    }
}

/* Auxiliary cels are wholly inside the parent's coverage, including
 * when the parent falls back to a clipped bounding rectangle. */
void put_part(uint16_t id, int16_t x, int16_t y)
{
    const sprite_t __far *s = g_sprites + id;
    if (s->code) retro_ring_add_part(&g_ring, s->code, x-s->origin_x, y-s->origin_y);
}

int mark_boss(uint8_t boss, int16_t x, int16_t y)
{
    const cover_t __far *whole = &g_scene->covers[boss];
    return whole->shape && retro_ring_mark_shape(&g_ring, g_shapes + whole->shape,
        x-whole->origin_x, y-whole->origin_y, whole->width);
}

void put_text(uint8_t text, int16_t x, int16_t y)
{
    const art_letter_t *letter = art_texts[text];

    for (; letter->sprite; letter++) put(letter->sprite, x + letter->x, y);
}

int16_t left_edge(uint16_t id)
{
    return -g_sprites[id].origin_x;
}

/* Announce a put() before the scroll, which then cleans less. */
void cover(uint16_t id, int16_t x, int16_t y)
{
    const sprite_t __far *s = g_sprites + id;

    if (!s->code) return;
    x -= s->origin_x;
    if (s->shape && x >= 0 && x + s->code->row_bytes * 4 <= 320) {
        y -= s->origin_y;
        retro_ring_cover(&g_ring, g_shapes + s->shape, x, y);
    }
}

/* The same for all parts of a boss together, one of BOSS_CRAB and so on. */
void cover_boss(uint8_t boss, int16_t x, int16_t y)
{
    const cover_t __far *whole = &g_scene->covers[boss];

    x -= whole->origin_x;
    if (whole->shape && x >= 0 && x + whole->width <= 320) {
        y -= whole->origin_y;
        retro_ring_cover(&g_ring, g_shapes + whole->shape, x, y);
    }
}

void clip_rows(int16_t top, int16_t bottom)
{
    g_ring.clip_top = top;
    g_ring.clip_bottom = bottom;
}

/*--- background -----------------------------------------------------------*/

/* A chunk fits a place when both leave the same remainder when divided by 4.
 * The digits are the picture to show at each of the four, from 0 to 2. */
static uint8_t choose_chunk(uint16_t place)
{
    static const uint8_t pictures[][4] = {
        { 0, 0, 0, 0 }, { 0, 2, 0, 1 }, { 2, 0, 1, 0 }, { 1, 0, 0, 2 },
        { 1, 1, 1, 1 }, { 0, 1, 2, 2 }, { 1, 2, 1, 1 }, { 2, 1, 0, 2 },
        { 2, 2, 2, 1 }, { 0, 2, 1, 2 }, { 1, 0, 2, 1 }
    };
    uint8_t row;

    if (stage_linear()) return (uint8_t)(place % REACH_CHUNKS);
    row = (uint8_t)((place >> 2) %
                            (sizeof(pictures) / sizeof(pictures[0])));

    return (uint8_t)((place & 3) + 4 * pictures[row][place & 3]);
}

/* lake.asm */
void mirror_pixels(const uint8_t __far * __far *rows, uint16_t column,
                   const uint8_t __far *tables, uint16_t x, uint8_t __far *out,
                   uint16_t twice);
#pragma aux mirror_pixels parm caller [] modify [ax bx cx dx si di es]

/* One column of the lake: each row mirrors a sky row, with ripples. */
static void mirror_column(uint16_t x)
{
    uint16_t place = (x & (LAKE_WIDTH - 1)) >> 2;

    mirror_pixels(g_mirror_rows + g_map[(x / CHUNK_WIDTH) & (PLACES - 1)] *
                      (uint16_t)ART_WATER_ROWS,
                  (x & 3) * ART_CHUNK_BYTES + ((x >> 2) & (ART_CHUNK_BYTES - 1)),
                  g_water, x, g_lake + (x & 3) * LAKE_PITCH + place,
                  place < ART_LINE_EXTRA);
}

/* The lake needs random access to its source rows. The remaining rows
 * are cached in VGA and streamed by the engine's generated strip source. */
#if ART_SKY_ROWS != ART_WATER_ROWS + 4 * SKY_STEP
#error Sky layout disagrees with the pack
#endif
#if FRONT_SPEED != 512
#error A floor turn must span 128 sky pixels
#endif
#if SKY_TILE_BASE < (2 * (ROWS + 1) + ART_SKY_ROWS) * RETRO_RING_STRIDE + 1 + SKY_STEP
#error No room between the master and the rolling sky cache
#endif
RETRO_RING_DEFINE_STRIPS(sky, ART_CHUNK_BYTES, ART_WATER_ROWS, SKY_STEP,
                         g_map, g_mirror_rows, g_strips)

static void init_floor(void);

static void init_background(uint16_t cache_bytes)
{
    uint16_t r, c;
    int16_t x;

    g_palettes = g_scene->colors;
    init_floor();
    RETRO_RING_STRIPS_RESET(sky, SKY_TILE_BASE, cache_bytes);
    for (c = 0; c < PLACES; c++) g_map[c] = choose_chunk(c);
    for (x = LAKE_AHEAD - LAKE_WIDTH + 1; x <= LAKE_AHEAD; x++) {
        mirror_column((uint16_t)x);
    }
    for (r = 0; r < ART_WATER_ROWS; r++) {
        g_lines[r].row = g_lake + r * 4 * LAKE_PITCH;
        g_lines[r].plane_pitch = LAKE_PITCH;
        g_wave[0][r] = g_wave[1][r] = 0;
    }
}

static void init_floor(void)
{
    const uint8_t __far *row = g_palettes + g_scene->palettes * 768U;
    uint16_t r;
    for (r = 0; r < g_scene->ground_count; r++) {
        uint16_t period = g_scene->ground_rows[r];
        g_lines[ART_WATER_ROWS + r].row = row;
        g_lines[ART_WATER_ROWS + r].x = period - 164;
        g_lines[ART_WATER_ROWS + r].plane_pitch = period / 4 + ART_LINE_EXTRA;
        row += 4 * (period / 4 + ART_LINE_EXTRA);
    }
}

/* Both pages start on dword boundaries, one VGA byte before the view.
 * The first two pans change the pel offset but not this source column.
 * Fill the flat reflection during blackout. The usual dirty masks then
 * redraw just the moving waves on the opening frames of the fight. */
static void prime_water(uint16_t start)
{
    uint16_t r, page;
    for (r = 0; r < ART_WATER_ROWS; r++) g_lines[r].x = start;
    for (page = 0; page < 2; page++) {
        modex_draw_lines(g_lines, NULL, ART_WATER_ROWS,
                         g_ring.page_base[page] + WATER_TOP * RETRO_RING_STRIDE,
                         RETRO_RING_STRIDE);
        memset(&g_ring.dirty[page][WATER_TOP / RETRO_RING_CELL_ROWS], 0,
               ART_WATER_ROWS / RETRO_RING_CELL_ROWS * sizeof(uint32_t));
    }
}

static void scroll_background(uint16_t x)
{
    /* With one pixel of travel per frame, the map changes once per chunk
     * and the master advances one address every fourth frame. */
    if (!(x % CHUNK_WIDTH)) {
        uint16_t place = x / CHUNK_WIDTH + 5;
        g_map[place & (PLACES - 1)] = choose_chunk(place);
    }
    RETRO_RING_STRIPS_STEP(sky, x);
    retro_ring_scroll(&g_ring, g_travel >> SKY_SHIFT);
    mirror_column(x + LAKE_AHEAD);
}

/* lake.asm: the start and the stale cells of each line, for lines that keep
 * their wave. `rows` is a multiple of 4. */
void still_lines(retro_line_t __far *lines, uint32_t __far *cells,
                 const uint32_t __far *stale, const int8_t __far *waves,
                 uint16_t start, uint16_t rows);
#pragma aux still_lines parm caller [] modify [ax bx cx dx si di es]

/* lake.asm: project the same fractional camera position onto every row. */
void move_floor(retro_line_t __far *lines, const uint16_t __far *periods,
                uint16_t phase, uint16_t lead, uint16_t rows);
#pragma aux move_floor parm caller [] modify [ax bx cx dx si di es]

/* Only every fourth lake line may move per frame; see demos/dragon_lake. In
 * a crowded scene the waves take twice as long and only every eighth line may
 * move. */
static uint8_t g_sea = 0xFF;

void set_lake(uint8_t kind)
{
    static int8_t __far *cached;
    uint16_t phase, r;
    uint8_t rebuild = cached != g_swell || g_sea == 0xFF ||
                      (g_sea == HIGH_SEA) != (kind == HIGH_SEA);

    g_sea = kind;
    if (!rebuild) return;
    cached = g_swell;
    /* The lake and lava share displacements but advance at different rates.
     * Cache one complete period, retaining the original integer rounding. */
    for (r = 0; r < ART_WATER_ROWS; r++) {
        uint8_t ripple = (uint8_t)(((r * r) >> 3) - r * 23);
        for (phase = 0; phase < 256; phase++) {
            int16_t swell = SIN(phase + ripple) * (int16_t)((r >> 1) + 8) +
                            SIN(phase + r * 9) * (int16_t)((r >> 1) + 3);
            if (kind == HIGH_SEA) swell += swell >> 1;
            g_swell[phase * ART_WATER_ROWS + r] = (int8_t)(swell >> 10);
        }
    }
}

static void update_lake(uint16_t sky_x)
{
    static uint8_t frame;
    static uint16_t waves;
    int8_t *drawn = g_wave[g_ring.hidden];
    uint8_t calm = g_crowded != 0;
    int16_t start = (int16_t)(sky_x - g_ring.lead);
    uint8_t r;
    const int8_t __far *next;

    frame++;
    waves += calm || g_sea == LAVA ? 1 : 2 + g_sea;
    still_lines(g_lines, g_cells,
                g_ring.stale + WATER_TOP / RETRO_RING_CELL_ROWS, drawn, start,
                ART_WATER_ROWS);
    /* Two frames of four draw the strip that scrolls in at the right. In a
     * crowded scene the waves are left to the other two. */
    if (calm) {
        if (!(sky_x & 2)) return;
        r = (uint8_t)(sky_x >> 2) & 3;
    } else {
        r = (frame >> 1) & 3;
    }
    next = g_swell + (uint8_t)(waves >> 1) * ART_WATER_ROWS;
    for (; r < ART_WATER_ROWS; r += 4) {
        int8_t wave = next[r];
        if (wave != drawn[r]) {
            drawn[r] = wave;
            g_cells[r] = RETRO_RING_ALL_CELLS;
            g_lines[r].x = (start + wave) & (LAKE_WIDTH - 1);
        }
    }
}

/* The first row on the screen. Waves near the viewer rise and fall. */
static uint8_t floor_top(void)
{
    uint8_t spare = g_scene->ground_count - ART_GROUND_ROWS;

    return (uint8_t)(((SIN(g_time) + 128) * spare + 128) >> 8);
}

static void update_floor(void)
{
    move_floor(g_lines + ART_WATER_ROWS, g_scene->ground_rows,
               g_floor_origin + (uint16_t)g_travel, g_ring.lead, g_scene->ground_count);
}

/*--- time of day ----------------------------------------------------------*/

#define BLEND_STEPS   64
#define CHUNK         16            /* colors sent per frame */
#define SCENERY       8             /* chunks that change with the time */

static uint8_t g_colors[CHUNK * 3];
static uint8_t g_day, g_next_day;
static uint8_t g_blend, g_fade, g_chunk;
static uint8_t g_busy = 1;
static uint8_t g_mist;               /* 1..12 departing, 13..24 arriving */

static uint8_t g_dim;
static uint8_t g_wanted;            /* waits until a change is complete */

void set_time_of_day(uint8_t palette)
{
    g_wanted = palette;
    if (palette == g_next_day || g_blend || g_day != g_next_day) return;
    g_next_day = palette;
    g_busy = 1;
}

/* Lightning goes on at once and fades with a flicker, while the time of day
 * waits. Its light is the palette after those of the four times. */
#define FLASH_LIGHT   4
#define FLASH_CHUNKS  2             /* sent per frame, one in a crowded scene, but
                                     * twice as many first */

static const uint8_t g_flicker[] = { 64, 64, 28, 54, 40, 28, 18, 10, 4, 0 };
static uint8_t g_flash;             /* the step, from 1 on */

/* Reuse the score-table lighting for the continue prompt. The mist owns
 * the palette on the last few frames before the lift changes scenery. */
void continue_dim(uint8_t dim)
{
    if (g_mist) return;
    g_dim = dim;
    if (!g_flash) g_chunk = 0;
    g_busy = 1;
}

void lightning(void)
{
    if (!g_sea || g_busy || g_flash || g_crowded) return;
    g_flash = 1;
    g_chunk = 0;
}

static uint8_t g_flash_count;
static uint8_t g_flash_colors[FLASH_CHUNKS * CHUNK * 3];

static void flash_colors(void)
{
    const uint8_t __far *day = g_scene->colors + g_day * 768U + g_chunk * 48U;
    const uint8_t __far *flash = g_scene->colors + FLASH_LIGHT * 768U +
                                 g_chunk * 48U;
    uint8_t part = g_flicker[g_flash - 1];
    uint8_t i;

    if (g_flash == 1) return;
    g_flash_count = g_crowded || (g_chunk & 1) ? 1 : FLASH_CHUNKS;
    for (i = 0; i < g_flash_count * CHUNK * 3; i++) {
        g_flash_colors[i] = (uint8_t)((day[i] * (uint16_t)(64 - part) +
                                       flash[i] * (uint16_t)part) >> 6);
    }
}

/* Call it in the retrace. */
static void send_flash(void)
{
    if (g_flash == 1) {
        retro_modex_palette_set_range(g_chunk * CHUNK, 2 * FLASH_CHUNKS * CHUNK,
                                      g_scene->colors + FLASH_LIGHT * 768U +
                                      g_chunk * 48U);
        g_chunk += 2 * FLASH_CHUNKS;
    } else {
        retro_modex_palette_set_range(g_chunk * CHUNK, g_flash_count * CHUNK,
                                      g_flash_colors);
        g_chunk += g_flash_count;
    }
    if (g_chunk < SCENERY) return;
    g_chunk = 0;
    if (++g_flash > sizeof(g_flicker)) g_flash = 0;
}

static void send_black(void)
{
    static uint8_t black[96];
    uint8_t i;

    for (i = 0; i < 8; i++) {
        retro_modex_palette_set_range((uint8_t)(i * 32), 32, black);
    }
}

/* Takes effect at once and lasts until the next frame at least. */
void blackout(uint8_t palette, uint8_t dim)
{
    g_dim = dim;
    while (inp(0x3DA) & 8) {}
    while (!(inp(0x3DA) & 8)) {}
    send_black();
    g_day = g_next_day = g_wanted = palette;
    g_chunk = g_blend = g_flash = g_mist = 0;
    g_fade = 16;              /* black is already on the DAC */
    g_busy = 1;
}

/* Cross between two locations in the same palette. Bring the scenery
 * inks (0..127) to one-eighth contrast over 48 ticks. Keep the ship, HUD and
 * lettering lit through the read. The lightning buffer is idle here. */
#define MIST_STEPS 12
void stage_depart(void)
{
    g_flash = g_blend = g_fade = g_chunk = 0;
    g_day = g_next_day = g_wanted;
    g_mist = g_busy = 1;
}

static void mist_colors(void)
{
    static const uint8_t light[MIST_STEPS] = { 64,61,57,51,44,37,29,22,16,12,9,8 };
    uint8_t k = light[g_mist <= MIST_STEPS ? g_mist - 1 : 2 * MIST_STEPS - g_mist];
    uint8_t fog = BLEND_STEPS - k;
    const uint8_t __far *ink = g_palettes + g_day * 768U + g_chunk * 48U;
    uint8_t i;
    for (i = 0; i < sizeof(g_flash_colors); i += 3) {
        g_flash_colors[i]   = (ink[i]   * k +  4 * fog) >> 6;
        g_flash_colors[i+1] = (ink[i+1] * k +  8 * fog) >> 6;
        g_flash_colors[i+2] = (ink[i+2] * k + 16 * fog) >> 6;
    }
}

static void blend_colors(void)
{
    const uint8_t __far *from = g_palettes + g_day * 768U + g_chunk * 48U;
    const uint8_t __far *to;
    uint8_t light = g_fade ? g_fade : BLEND_STEPS;
    uint8_t i;

    if (g_mist) {
        mist_colors();
        return;
    }
    if (g_dim && g_chunk < SCENERY) light >>= 1;
    /* A fade only scales one palette. Leave room for the first music
     * row and the warning siren when a fight opens from black. */
    if (!g_blend) {
        for (i = 0; i < CHUNK * 3; i++)
            g_colors[i] = (uint8_t)((from[i] * (uint16_t)light) >> 6);
        return;
    }
    to = g_palettes + g_next_day * 768U + g_chunk * 48U;
    for (i = 0; i < CHUNK * 3; i++) {
        uint16_t color = (from[i] * (uint16_t)(BLEND_STEPS - g_blend) +
                          to[i] * (uint16_t)g_blend) >> 6;
        g_colors[i] = (uint8_t)((color * light) >> 6);
    }
}

/* Call it in the retrace. */
static void send_colors(void)
{
    if (g_mist) {
        retro_modex_palette_set_range(g_chunk * CHUNK, 2 * CHUNK, g_flash_colors);
        g_chunk += 2;
        if (g_chunk < SCENERY) return;
        g_chunk = 0;
        if (g_mist == MIST_STEPS) return;   /* wait for stage_cross */
        if (++g_mist > 2 * MIST_STEPS) g_mist = g_busy = 0;
        return;
    }
    retro_modex_palette_set_range(g_chunk * CHUNK, CHUNK, g_colors);
    /* Finish all 256 colours at full brightness before restricting
     * subsequent time-of-day changes to the first half of the palette. */
    if (++g_chunk < (g_fade ? 16 : SCENERY)) return;
    g_chunk = 0;
    if (g_fade) {
        if (g_fade < BLEND_STEPS) {
            g_fade += 16;
            return;
        }
        g_fade = 0;
    }
    if (g_day == g_next_day) {
        g_busy = 0;
    } else if (++g_blend > BLEND_STEPS) {
        g_blend = 0;
        g_day = g_next_day;
        g_next_day = g_wanted;
    }
}

/* Cycle the two eight-colour reflections after dawn. */
static void shimmer(void)
{
    const uint8_t __far *ink = g_palettes + 768 + 104 * 3;
    uint8_t i, phase = (g_time >> 3) & 7;
    for (i = 0; i < 16; i++) {
        uint8_t k = ((i & 8) | ((i + phase) & 7)) * 3;
        g_colors[3*i] = ink[k];
        g_colors[3*i+1] = ink[k+1];
        g_colors[3*i+2] = ink[k+2];
    }
}

/* Keep both arenas resident. Only the first shot reads from disk. */
void reel_enter(uint8_t reel, uint8_t second)
{
    retro_ring_source_t source;
    uint16_t r;
    dive_reset();
    g_travel = g_floor_origin = 0;
    if (!second) {
        g_palettes = load_reel(reel);
        g_sea = 0xFF;           /* each reel borrows a new table */
        set_lake(STILL);
    }
    send_black();
    blackout(second, 0);
    source.columns = REEL_SKY / 4;
    source.rows = g_mirror_rows + second * ROWS;
    retro_ring_init(&g_ring, &source, WATER_TOP, ROWS, g_list, MAX_ITEMS);
    retro_ring_prime_pages(&g_ring);
    for (r = 0; r < ART_WATER_ROWS; r++) {
        g_lines[r].row = source.rows[WATER_TOP + r];
        g_lines[r].plane_pitch = REEL_WATER / 4;
        g_wave[0][r] = g_wave[1][r] = 0;
    }
    init_floor();
    prime_water(REEL_MARGIN - 4);
    game_reel(reel, second);
}

/* One last pass over the harbour. The panorama uses the ordinary full-height
 * ring. Its two palettes share the flight and lettering inks. */
void ending_draw(uint16_t frame, uint32_t score)
{
    static const uint8_t wing[] = { 0, 1, 2, 1 };
    uint16_t camera = frame < 576 ? frame / 3 : 192;
    uint8_t i;

    if (frame == 1) {
        retro_ring_source_t source;
        dive_reset();
        send_black();
        blackout(0, 0);
        g_sea = 0xFF;
        g_palettes = load_ending();
        source.columns = 512 / 4;
        source.rows = g_mirror_rows;
        retro_ring_init(&g_ring, &source, ROWS, ROWS, g_list, MAX_ITEMS);
        retro_ring_prime_pages(&g_ring);
    }
    if (frame == 88) set_time_of_day(1);
    retro_ring_scroll(&g_ring, camera);
    for (i = 0; i < 5; i++) {
        int16_t x = 440 - camera - (frame >> 1) + i * 18;
        int16_t y = 55 + (SIN(frame + i * 12) >> 4) + (i & 1 ? 7 : -4);
        if (x > -8 && x < 328)
            put(SPR_GULL + wing[((frame + i * 7) >> 3) & 3], x, y);
    }
    /* Descend, skim the water and climb over the light. */
    if (frame >= 64 && frame < 548) {
        int16_t t = frame - 64;
        int16_t x = -38 + t - (t >> 2);
        int16_t y;
        uint8_t pose;
        if (t <= 192) {
            uint8_t angle = (uint16_t)t * 2 / 3;
            y = 95 - (SIN(angle + 64) * 41 >> 7);
            pose = 4 + (SIN(angle) >> 5);
        } else {
            int16_t rise = t - 192;
            uint8_t angle = rise > 256 ? 128 : rise >> 1;
            x += (uint16_t)(rise >> 1) * (rise >> 1) >> 8;
            y = 76 + (SIN(angle + 64) * 60 >> 7);
            pose = 4 - ((SIN(angle) + 1) >> 5);
        }
        if (y > 100)
            put(SPR_HERO_MIRROR + pose, x + (SIN(frame * 4) >> 6), 210 - y / 2);
        if (y >= 130) {
            put(SPR_SPLASH + ((frame >> 2) & 3), x - 23, 147);
            if (t == 176) effect(FX_SPLASH);
        }
        put(SPR_FLAME + 4 + ((frame >> 1) & 1), x - 21, y);
        put(SPR_HERO + pose, x, y);
        put(SPR_GUN, x + 1, y + 4);
    }
    /* The lamp, sun path and polished lettering catch the light in turn. */
    if ((frame & 127) < 16)
        put(SPR_GLINT + ((frame >> 2) & 3), 442 - camera, 54);
    for (i = 0; i < 4; i++) {
        uint8_t turn = (frame + 19 * i) & 63;
        if (turn < 16)
            put(SPR_GLINT + (turn >> 2), 322 - camera + i * 11, 130 + (i * 13) % 31);
    }
    if (frame >= 530) {
        int16_t dy = frame < 600 ? 600 - frame : 0;
        put(SPR_END_TITLE, 160, 30 - ((dy * dy) >> 6));
    }
    if (frame >= 610) {
        uint16_t shine = (frame - 610) & 255;
        if (shine < 16) put(SPR_GLINT + (shine >> 2), 104, 20);
        if (shine >= 32 && shine < 48) put(SPR_GLINT + ((shine - 32) >> 2), 215, 36);
        put_string("WELCOME HOME", 160, 55, 1);
    }
    if (frame >= 670) {
        put_string("FINAL SCORE", 101, 190, 0);
        put_number(score / 10, 209, 186);
    }
}

/*--- main loop ------------------------------------------------------------*/

static uint32_t flip(uint32_t last)
{
    uint16_t periods = g_periods;
    uint32_t next = FRAME_CLOCKS;
    uint32_t elapsed = clock_read() - last;
    uint32_t now;

    while (next <= elapsed) next += FRAME_CLOCKS;
    retro_ring_queue_flip(&g_ring);
    for (;;) {
        if (inp(0x3DA) & 8) {
            retro_ring_finish_flip(&g_ring);
            now = clock_read();
            break;
        }
        if (periods != g_periods) {
            periods = g_periods;
            if (clock_read() - last >= next) {
                retro_ring_finish_flip(&g_ring);
                now = last + next;
                break;
            }
        }
    }
    return now;
}


static char g_log[128];

static void note(uint32_t number, const char *text)
{
    ultoa(number, g_log + strlen(g_log), 10);
    strcat(g_log, text);
}

static void run(uint16_t limit)
{
    uint32_t last = clock_read(), total = 0, longest = 0;
    uint16_t frames = 0, late = 0, worst = 0;

    for (;;) {
        uint32_t work, shown;
        uint8_t blending, screen, reflections;

        retro_keyboard_update();
        screen = front_step();
        if (screen == FRONT_STOP) break;
        if (!g_ship_lost) {
            g_time++;
            if (screen != FRONT_ENDING)
                g_travel += screen == FRONT_REEL ? REEL_SPEED : FRONT_SPEED;
        }
        if (screen != FRONT_ENDING) {
            game_step();
            game_cover();
        }
        sound_tick();
        sound_frame();
        if (screen != FRONT_ENDING) {
            uint16_t x = (uint16_t)(g_travel >> SKY_SHIFT);
            if (g_dive) {
                draw_lift();
            } else {
                if (screen == FRONT_REEL) {
                    retro_ring_scroll(&g_ring, x);
                    x += REEL_MARGIN;
                } else {
                    scroll_background(x);
                }
                update_lake(x & (LAKE_WIDTH - 1));
                modex_draw_lines(g_lines, g_cells, ART_WATER_ROWS,
                                 RETRO_RING_LINES(&g_ring, WATER_TOP),
                                 RETRO_RING_STRIDE);
                update_floor();
                modex_draw_lines(g_lines + ART_WATER_ROWS + floor_top(), NULL, ART_GROUND_ROWS,
                                 RETRO_RING_LINES(&g_ring, GROUND_TOP),
                                 RETRO_RING_STRIDE);
            }
            game_draw();
        }
        retro_ring_draw(&g_ring);
        blending = g_busy && (g_mist || !g_crowded) && !g_flash;
        reflections = screen == FRONT_ENDING && !g_busy && g_day && !(g_time & 7);
        if (g_dive && screen == FRONT_PLAY && !g_busy && !g_crowded && !g_dim && !(g_time & 7))
            reflections = 2;
        if (blending) blend_colors();
        else if (g_flash) flash_colors();
        else if (reflections == 2) dive_shimmer(g_colors, g_day);
        else if (reflections) shimmer();
        work = clock_read() - last;
        g_full = work > FULL_CLOCKS;
        if (work > HEAVY_CLOCKS) g_heavy = 60;
        else if (g_heavy) g_heavy--;
        if (work > BUSY_CLOCKS) g_crowded = 40;
        else if (g_crowded) g_crowded--;
        shown = flip(last);
        if (blending) send_colors();
        else if (g_flash) send_flash();
        else if (reflections == 2) retro_modex_palette_set_range(97, 8, g_colors);
        else if (reflections) retro_modex_palette_set_range(104, 16, g_colors);
        if (!limit) {
            last = shown;
            continue;
        }
        if (frames && shown - last > FRAME_CLOCKS + FRAME_CLOCKS / 2) late++;
        last = shown;
        total += work;
        if (work > longest) {
            longest = work;
            worst = frames;
        }
        if (++frames == limit) break;
    }
    if (limit) {
        unsigned free_memory = 0, done;
        int file;
        _dos_allocmem(0xFFFF, &free_memory);
        g_log[0] = 0;
        note(frames, " frames, ");
        note(late, " late, average ");
        note(total / frames * 838 / 1000, " us, longest ");
        note(longest * 838 / 1000, " us in frame ");
        note(worst, ", scene ");
        note(game_scene(), ", ");
        note(free_memory >> 6, " KB left\r\n");
        if (_dos_creat("SKIP.LOG", _A_NORMAL, &file)) return;
        _dos_write(file, g_log, strlen(g_log), &done);
        _dos_close(file);
    }
}

/* Initialization writes only the master and the strip cache. Both
 * pages are dirty. On a crossing the first flip retires the held page
 * before the second draw can touch it. */
static void stage_background(void)
{
    uint16_t cache_bytes;
    g_travel = 0;
    if (game_passage() == SHAFT) {
        dive_enter();
        return;
    }
    dive_reset();
    cache_bytes = load_strips();
    init_background(cache_bytes);
    retro_ring_init_stream(&g_ring, PLACES * ART_CHUNK_BYTES, sky_stream,
                           ART_SKY_ROWS, ROWS, g_list, MAX_ITEMS);
}

void stage_cross(uint8_t palette)
{
    g_floor_origin = g_dive ? 0 : (uint16_t)g_travel;
    retro_ring_hold(&g_ring);
    stage_background();
    g_day = g_next_day = g_wanted = palette;
    g_chunk = g_blend = g_flash = g_fade = 0;
    g_mist = MIST_STEPS + 1;
    g_busy = 1;
}

void stage_enter(void)
{
    g_floor_origin = 0;
    send_black();
    while (inp(0x3DA) & 8) {}
    while (!(inp(0x3DA) & 8)) {}
    stage_background();
    retro_ring_prime_pages(&g_ring);
    if (!g_dive) prime_water(LAKE_WIDTH - 4);
}

static int leave(int ready)
{
    clock_stop();
    sound_stop();
    retro_modex_shutdown();
    pack_close();
    if (ready) return 0;
    cputs("Skipstone cannot read its disk, or needs more free memory.\r\n");
    return 1;
}

void fail(void)
{
    retro_keyboard_shutdown();
    exit(leave(0));
}

int main(int argc, char **argv)
{
    retro_modex_state_t state;
    char option = 0;
    uint32_t first = 0;
    uint16_t limit = 0;
    int ready;

    if (!retro_require_386()) return 1;
    if (argc > 1 && argv[1][0] == '/') option = argv[1][1] | 32;
    if (option == 't' || option == 'p') {
        if (argc > 2) first = strtoul(argv[2], 0, 10);
        if (first >= (STAGES + 1) * STAGE_SCENE ||
            (first > ENDING_SCENE && first < MOON_SCENE)) return 1;
        limit = argc > 3 ? (uint16_t)strtoul(argv[3], 0, 10) : 2400;
    }
    if (!pack_open(argv[0])) {
        cputs("Not enough memory, or SKIP.EXE is incomplete.\r\n");
        return 1;
    }
    if (retro_modex_init_ex(ROWS, RETRO_RING_STRIDE, &state) != RETRO_MODEX_OK)
        return 1;
    send_black();
    retro_keyboard_init();
    sound_start(option == 'n', option == 'p');
    ready = limit || load_title();
    if (ready && !limit) label_open();
    if (ready) ready = shared_load() && stage_load(1);
    if (ready) {
        set_lake(STILL);
        if (!limit) label_close();
        stage_enter();
        if (limit && (first < FRONT_SCENE || first >= MOON_SCENE)) game_start(1, first);
        else {
            if (limit && first == FRONT_SCENE) music(TUNE_TITLE);
            front_start(limit ? (uint8_t)(first - FRONT_SCENE) : 0);
        }
        run(limit);
    }
    retro_keyboard_shutdown();
    return leave(ready);
}
