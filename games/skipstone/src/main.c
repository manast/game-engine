/*
 * Skipstone: a side-scrolling shooter.
 *
 *   Sky and ruins       ring-buffer hardware scroll, cleaned from a master copy.
 *                       Twelve chunks of 128 pixels make a stage of any length.
 *   Lake and causeway   one source row and pixel offset per screen line
 *   Everything else     compiled sprites in a single four-plane pass
 *
 * Arrows steer, Z fires, X changes the weapon, Esc quits. front.c has the title
 * screens that run until fire is pressed.
 *
 *   SKIP                    play
 *   SKIP /N                 play without sound
 *   SKIP /T [first [n]]     time n frames from frame `first`, write SKIP.LOG
 *                           64000 is the title, 64001 to 64004 are the demos
 *   SKIP /P [first [n]]     the same, but music runs in the main loop, for the
 *                           timing model in tools
 */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <retro/compiled_sprite.h>
#include <retro/cpu.h>
#include <retro/keyboard.h>
#include <retro/line_scroll.h>
#include <retro/modex.h>
#include <retro/ring_scroll.h>
#define ART_TABLES
#include "skip.h"

#define MAX_ITEMS     160
#define PIT_RATE      1193182UL
#define FRAME_CLOCKS  17025U        /* PIT clocks in one 70 Hz frame */
#define BUSY_CLOCKS   12500U        /* 10.5 ms of work: see g_crowded */
#define FULL_CLOCKS   12200U        /* 10.2 ms: no new enemies for now */
#define HEAVY_CLOCKS  14700U        /* 12.3 ms: the ship's mirror goes away */
#define FRONT_SPEED   (4 * 256)
#define SKY_SHIFT     10
#define FRONT_SCENE   64000U        /* for /T and /P: the title screens */
#define PLACES        16            /* of the chunk map: a power of 2 */

uint16_t g_time;

static retro_ring_t g_ring;
static uint8_t __far g_list[RETRO_DRAW_LIST_BYTES(MAX_ITEMS)];
static const uint8_t __far * __far g_mirror_rows[ART_CHUNKS * ART_WATER_ROWS];
static uint8_t g_map[PLACES];
static retro_line_t __far g_lines[ART_WATER_ROWS + ART_GROUND_MOST];
static uint32_t __far g_cells[ART_WATER_ROWS];
static int8_t g_wave[2][ART_WATER_ROWS];
static uint8_t g_ripple[ART_WATER_ROWS];
static uint32_t __far g_floor[ART_GROUND_MOST];     /* 1/65536 pixels */
static const uint8_t __far *g_palettes;
static uint32_t g_travel;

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
        retro_ring_cover(&g_ring, g_shapes + s->shape, x, y - s->origin_y);
    }
}

/* The same for all parts of a boss together, one of BOSS_CRAB and so on. */
void cover_boss(uint8_t boss, int16_t x, int16_t y)
{
    const cover_t __far *whole = &g_scene->covers[boss];

    x -= whole->origin_x;
    if (whole->shape && x >= 0 && x + whole->width <= 320) {
        retro_ring_cover(&g_ring, g_shapes + whole->shape, x,
                         y - whole->origin_y);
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
    uint8_t row = (uint8_t)((place >> 2) %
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
                  g_scene->water, x, g_lake + (x & 3) * LAKE_PITCH + place,
                  place < ART_LINE_EXTRA);
}

static void init_background(void)
{
    const uint8_t __far *row;
    uint16_t r, c;
    int16_t x;

    g_palettes = g_scene->colors;
    row = g_palettes + g_scene->palettes * 768U;
    for (c = 0; c < ART_CHUNKS; c++) {
        for (r = 0; r < ART_WATER_ROWS; r++) {
            g_mirror_rows[c * ART_WATER_ROWS + r] =
                g_sky_rows[c * ART_SKY_ROWS + g_scene->mirror_rows[r]];
        }
    }
    for (c = 0; c < PLACES; c++) g_map[c] = choose_chunk(c);
    for (x = LAKE_AHEAD - LAKE_WIDTH + 1; x <= LAKE_AHEAD; x++) {
        mirror_column((uint16_t)x);
    }
    for (r = 0; r < ART_WATER_ROWS; r++) {
        g_lines[r].row = g_lake + r * 4 * LAKE_PITCH;
        g_lines[r].plane_pitch = LAKE_PITCH;
        g_wave[0][r] = g_wave[1][r] = 0;
        g_ripple[r] = (uint8_t)(((r * r) >> 3) - r * 23);
    }
    for (r = 0; r < g_scene->ground_count; r++) {
        uint16_t period = g_scene->ground_rows[r];
        g_lines[ART_WATER_ROWS + r].row = row;
        g_lines[ART_WATER_ROWS + r].plane_pitch = period / 4 + ART_LINE_EXTRA;
        row += 4 * (period / 4 + ART_LINE_EXTRA);
        g_floor[r] = (uint32_t)((period * 2 - 160) % period) << 16;
    }
}

static void scroll_background(uint16_t x)
{
    uint16_t place = x / CHUNK_WIDTH + 5;

    /* The view needs the next three places. */
    g_map[place & (PLACES - 1)] = choose_chunk(place);
    retro_ring_scroll(&g_ring, g_travel >> SKY_SHIFT);
    mirror_column(x + LAKE_AHEAD);
}

/* lake.asm: the start and the stale cells of each line, for lines that keep
 * their wave. `rows` is a multiple of 4. */
void still_lines(retro_line_t __far *lines, uint32_t __far *cells,
                 const uint32_t __far *stale, const int8_t __far *waves,
                 uint16_t start, uint16_t rows);
#pragma aux still_lines parm caller [] modify [ax bx cx dx si di es]

/* lake.asm: move each floor line by period / 128 pixels. */
void move_floor(retro_line_t __far *lines, uint32_t __far *places,
                const uint16_t __far *periods, uint16_t lead, uint16_t rows);
#pragma aux move_floor parm caller [] modify [ax bx cx dx si di es]

/* Only every fourth lake line may move per frame; see demos/dragon_lake. In
 * a crowded scene the waves take twice as long and only every eighth line may
 * move. */
static uint8_t g_sea;

void set_lake(uint8_t kind)
{
    g_sea = kind;
}

static void update_lake(uint16_t sky_x)
{
    static uint8_t frame;
    static uint16_t waves;
    int8_t *drawn = g_wave[g_ring.hidden];
    uint8_t calm = g_crowded != 0;
    int16_t start = (int16_t)(sky_x - g_ring.lead);
    uint8_t phase, r;

    frame++;
    waves += calm || g_sea >= LAVA ? 1 : 2 + g_sea;
    phase = (uint8_t)(waves >> 1);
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
    for (; r < ART_WATER_ROWS; r += 4) {
        int16_t swell = SIN(phase + g_ripple[r]) * (int16_t)((r >> 1) + 8) +
                        SIN(phase + r * 9) * (int16_t)((r >> 1) + 3);
        int8_t wave = (int8_t)((g_sea == HIGH_SEA ? swell + (swell >> 1) : swell) >> 10);
        if (g_sea == MIRROR) wave = (int8_t)((swell + 4096) >> 13);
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

/* All rows are back in place together after 128 frames. */
static void update_floor(void)
{
    move_floor(g_lines + ART_WATER_ROWS, g_floor, g_scene->ground_rows, g_ring.lead,
               g_scene->ground_count);
}

/*--- time of day ----------------------------------------------------------*/

#define BLEND_STEPS   64
#define CHUNK         16            /* colors sent per frame */
#define SCENERY       8             /* chunks that change with the time */

static uint8_t g_colors[CHUNK * 3];
static uint8_t g_day, g_next_day;
static uint8_t g_blend, g_fade, g_chunk;
static uint8_t g_busy = 1;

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
    g_fade = g_chunk = g_blend = g_flash = 0;
    g_busy = 1;
}

static void blend_colors(void)
{
    const uint8_t __far *from = g_palettes + g_day * 768U + g_chunk * 48U;
    const uint8_t __far *to = g_palettes + g_next_day * 768U + g_chunk * 48U;
    uint8_t light = g_dim && g_chunk < SCENERY ? g_fade >> 1 : g_fade;
    uint8_t i;

    for (i = 0; i < CHUNK * 3; i++) {
        uint16_t color = (from[i] * (uint16_t)(BLEND_STEPS - g_blend) +
                          to[i] * (uint16_t)g_blend) >> 6;
        g_colors[i] = (uint8_t)((color * light) >> 6);
    }
}

/* Call it in the retrace. */
static void send_colors(void)
{
    retro_modex_palette_set_range(g_chunk * CHUNK, CHUNK, g_colors);
    if (++g_chunk < (g_fade < BLEND_STEPS ? 16 : SCENERY)) return;
    g_chunk = 0;
    if (g_fade < BLEND_STEPS) {
        g_fade += 16;
        return;
    }
    if (g_day == g_next_day) {
        g_busy = 0;
    } else if (++g_blend > BLEND_STEPS) {
        g_blend = 0;
        g_day = g_next_day;
        g_next_day = g_wanted;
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
        uint16_t x;
        uint8_t blending;

        retro_keyboard_update();
        if (!front_step()) break;
        g_time++;
        g_travel += FRONT_SPEED;
        x = (uint16_t)(g_travel >> SKY_SHIFT);
        game_step();
        game_cover();
        sound_tick();
        sound_frame();
        scroll_background(x);
        update_lake(x & (LAKE_WIDTH - 1));
        modex_draw_lines(g_lines, g_cells, ART_WATER_ROWS,
                         RETRO_RING_LINES(&g_ring, WATER_TOP),
                         RETRO_RING_STRIDE);
        update_floor();
        modex_draw_lines(g_lines + ART_WATER_ROWS + floor_top(), NULL, ART_GROUND_ROWS,
                         RETRO_RING_LINES(&g_ring, GROUND_TOP),
                         RETRO_RING_STRIDE);
        game_draw();
        retro_ring_draw(&g_ring);
        blending = g_busy && !g_crowded && !g_flash;
        if (blending) blend_colors();
        else if (g_flash) flash_colors();
        work = clock_read() - last;
        g_full = work > FULL_CLOCKS;
        if (work > HEAVY_CLOCKS) g_heavy = 60;
        else if (g_heavy) g_heavy--;
        if (work > BUSY_CLOCKS) g_crowded = 40;
        else if (g_crowded) g_crowded--;
        shown = flip(last);
        if (blending) send_colors();
        else if (g_flash) send_flash();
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

void stage_enter(void)
{
    static retro_ring_chunks_t chunks;

    send_black();
    g_travel = 0;
    init_background();
    chunks.rows = g_sky_rows;
    chunks.columns = ART_CHUNK_BYTES;
    chunks.map = g_map;
    chunks.places = PLACES;
    retro_ring_init_chunks(&g_ring, &chunks, ART_SKY_ROWS, ROWS, g_list,
                           MAX_ITEMS);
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
    uint16_t first = 0, limit = 0;
    int ready;

    if (!retro_require_386()) return 1;
    if (argc > 1 && argv[1][0] == '/') option = argv[1][1] | 32;
    if (option == 't' || option == 'p') {
        if (argc > 2) first = (uint16_t)strtoul(argv[2], 0, 10);
        limit = argc > 3 ? (uint16_t)strtoul(argv[3], 0, 10) : 2400;
    }
    _nheapshrink();         /* the C library takes 48 KB that nobody uses */
    if (!pack_open(argv[0])) {
        cputs("Not enough memory, or SKIP.EXE is incomplete.\r\n");
        return 1;
    }
    if (retro_modex_init_ex(ROWS, RETRO_RING_STRIDE, &state) != RETRO_MODEX_OK)
        return 1;
    send_black();
    if (!limit) label_open();
    ready = shared_load();
    if (ready) {
        sound_start(option == 'n', option == 'p');
        ready = stage_load(1);
    }
    if (ready && !limit) {
        music(TUNE_TITLE);
        label_close();
    }
    if (ready) {
        stage_enter();
        retro_keyboard_init();
        if (limit && first < FRONT_SCENE) game_start(1, first);
        else front_start(limit ? (uint8_t)(first - FRONT_SCENE) : 0);
        run(limit);
        retro_keyboard_shutdown();
    }
    return leave(ready);
}
