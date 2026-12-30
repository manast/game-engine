/*
 * Dragon Lake: a showcase of the Mode X engine.
 *
 *   Sky and mountains   ring-buffer hardware scroll, cleaned from a master copy
 *   Lake and terrace    one source row and pixel offset per screen line
 *   Everything else     compiled sprites in a single four-plane pass
 *
 * Keys: arrows steer the dragon, Space breathes fire, + and - change the
 * number of balls, T moves on to the next time of day, H changes the counters,
 * Esc quits. Without input the demo flies by itself.
 *
 *   DRAGON [song.rad]     default song: ASSETS\GRID.RAD
 *   DRAGON /Q             no music
 *   DRAGON /T             no music, times 2400 steps and writes DRAGON.LOG
 */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdio.h>
#include <string.h>
#include <retro/compiled_sprite.h>
#include <retro/cpu.h>
#include <retro/keyboard.h>
#include <retro/line_scroll.h>
#include <retro/modex.h>
#include <retro/rad_player.h>
#include <retro/ring_scroll.h>

#define ART_TABLES
#include "art.h"

#define ROWS          200
#define WATER_TOP     ART_SKY_ROWS
#define GROUND_TOP    (ART_SKY_ROWS + ART_WATER_ROWS)
#define WATER_LINE    144           /* where the dragon meets the lake */
#define MAX_ITEMS     360
#define MAX_STEPS     8

#define PIT_RATE      1193182UL
#define FRAME_CLOCKS  17025U        /* PIT clocks in one 70 Hz frame */

extern const uint8_t __far art_sky0[];
extern const uint8_t __far art_sky1[];
extern const uint8_t __far art_water[];
extern const uint8_t __far art_ground[];
extern const uint8_t __far art_sprite0[];
extern const uint8_t __far art_sprite1[];
extern const uint8_t __far art_palette[];

static retro_ring_t g_ring;
static uint8_t __far g_list[RETRO_DRAW_LIST_BYTES(MAX_ITEMS)];
static const uint8_t __far * __far g_sky_rows[ART_SKY_ROWS];
static retro_line_t __far g_lines[ART_WATER_ROWS + ART_GROUND_ROWS];
static uint32_t __far g_cells[ART_WATER_ROWS];
static int8_t g_wave[2][ART_WATER_ROWS];   /* as last drawn on each page */
static uint16_t g_ground_center[ART_GROUND_ROWS];
static retro_sprite_pool_t g_pool;
static const retro_compiled_sprite_t __far *g_sprites[ART_SPRITE_COUNT];

static uint16_t g_time;             /* 70 Hz steps since the start */
static uint32_t g_travel;           /* front of the terrace, 1/256 pixels */

/* The front moves 4 pixels per step. The mountains and the lake move exactly
 * one, so they advance on every frame. */
#define FRONT_SPEED   (4 * 256)
#define SKY_SHIFT     10

#define SIN(a) (art_sine[(uint8_t)(a)])
#define COS(a) (art_sine[(uint8_t)((a) + 64)])

static uint16_t g_seed = 0xACE1;

static uint16_t random16(void)
{
    g_seed ^= g_seed << 7;
    g_seed ^= g_seed >> 9;
    g_seed ^= g_seed << 8;
    return g_seed;
}

/*----------------------------------------------------------------------------
 * Clock: the timer interrupt counts periods, the PIT gives the fraction
 *--------------------------------------------------------------------------*/

static void (__interrupt __far *g_old_timer)();
static volatile uint16_t g_periods;
static uint32_t g_period_clocks;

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
    _disable();
    _dos_setvect(0x08, g_old_timer);
    outp(0x43, 0x36);
    outp(0x40, 0);
    outp(0x40, 0);
    _enable();
}

static uint32_t clock_read(void)
{
    uint16_t periods;
    uint16_t count;

    do {
        periods = g_periods;
        outp(0x43, 0x00);
        count = inp(0x40);
        count |= (uint16_t)inp(0x40) << 8;
    } while (periods != g_periods);
    return periods * g_period_clocks + (g_period_clocks - 1 - count);
}

/* Time spent per part of a frame, for DRAGON /T. */
enum { T_LOGIC, T_SCROLL, T_LINES, T_LIST, T_SPRITES, T_WAIT, T_PARTS };
static uint8_t g_timing;
static uint32_t g_spent[T_PARTS];
static uint32_t g_mark;

static void spent_on(uint8_t part)
{
    uint32_t now;

    if (!g_timing) return;
    now = clock_read();
    g_spent[part] += now - g_mark;
    g_mark = now;
}

static void write_timing(uint16_t frames, uint32_t sprites)
{
    static const char *names[T_PARTS] = {
        "logic", "scroll and restore", "lake and floor", "sprite list",
        "sprite drawing", "palette and waiting for the retrace"
    };
    FILE *log = fopen("DRAGON.LOG", "w");
    uint32_t total = 0;
    uint8_t i;

    if (!log) return;
    for (i = 0; i < T_PARTS; i++) total += g_spent[i];
    fprintf(log, "%u frames, %lu.%lu per second, %lu sprites per frame\n\n",
            frames, frames * 1193UL / (total / 1000),
            frames * 11930UL / (total / 1000) % 10, sprites / frames);
    for (i = 0; i < T_PARTS; i++) {
        uint32_t us = g_spent[i] / frames * 838 / 1000;
        fprintf(log, "%6lu us  %s\n", us, names[i]);
    }
    fclose(log);
}

/*----------------------------------------------------------------------------
 * Detail: the only smooth motion is one frame per retrace, so every frame has
 * to fit. The show opens with the scene that a 386DX-33 with a 16-bit VGA card
 * should draw in time, measures how long it takes, and then adds what the
 * machine has room for during the rest of the show.
 *--------------------------------------------------------------------------*/

typedef struct {
    uint8_t balls;
    uint8_t take_turns;             /* the balls and the text do not overlap */
    uint8_t ball_mirrors;
    uint8_t mirror_step;            /* every n-th body segment reflects,
                                     * 0 for none */
    uint8_t flame_mask;             /* a flame when (time & mask) is 0 */
    uint8_t pillars;                /* rows of them */
    uint8_t wave_mask;              /* a lake row may move every 2 (1) or
                                     * 4 (3) drawings of a page */
    uint16_t cost;                  /* longest frame of the show against the
                                     * average measured one, in 1/64 */
} detail_t;

/* The costs were worked out with a model of the 386, the 486 and ISA cards. */
static const detail_t g_details[] = {
    {  0, 1, 0, 0, 7, 0, 3,  74 },
    {  6, 1, 0, 0, 7, 0, 3,  84 },         /* the show opens with this one */
    {  8, 1, 0, 4, 7, 1, 1,  96 },
    { 16, 0, 0, 2, 3, 1, 1, 132 },
    { 24, 0, 0, 2, 1, 2, 1, 220 },
    { 40, 0, 1, 1, 1, 2, 1, 265 },
    { 64, 0, 1, 1, 1, 2, 1, 300 },
};
#define DETAILS       (sizeof(g_details) / sizeof(g_details[0]))
#define WORK_LIMIT    (FRAME_CLOCKS - 1300U)    /* some time to spare */
#define MEASURE_FROM  200           /* the logo is complete */
#define MEASURE_FRAMES 192

static const detail_t *g_detail = g_details + 1;
/* Balls and text take turns where both would not fit in a frame: the one
 * whose turn is over slides out, the balls up and the text down. */
#define AWAY        128

static uint8_t g_text_away = AWAY;
static uint8_t g_balls_away = AWAY;

static uint8_t g_auto = 1;          /* 0 once the user picks the balls */

static void set_ball_count(uint8_t count);

static void govern(uint32_t work)
{
    static uint32_t total;
    static uint16_t frames;
    static uint8_t late;

    if (!g_auto) return;
    if (g_time < MEASURE_FROM) return;
    if (frames < MEASURE_FRAMES) {
        total += work;
        if (++frames < MEASURE_FRAMES) return;
        total /= MEASURE_FRAMES;
        if (total * g_detail->cost / 64 > FRAME_CLOCKS) g_detail--;
        while (g_detail < g_details + DETAILS - 1 &&
               total * g_detail[1].cost / 64 < WORK_LIMIT) {
            g_detail++;
        }
    } else {
        /* Late frames now and then can come from anywhere. Several of them
         * mean that there is too much on the screen. */
        if (++frames == MEASURE_FRAMES + 128) {
            frames = MEASURE_FRAMES;
            late = 0;
        }
        if (work <= FRAME_CLOCKS || ++late < 4) return;
        late = 0;
        if (g_detail > g_details) g_detail--;
    }
    set_ball_count(g_detail->balls);
}

/*----------------------------------------------------------------------------
 * Sprites
 *--------------------------------------------------------------------------*/

static int load_sprites(void)
{
    uint16_t i;

    retro_sprite_pool_init(&g_pool, 0x6000);
    for (i = 0; i < ART_SPRITE_COUNT; i++) {
        const art_sprite_t *art = &art_sprites[i];
        const uint8_t __far *pixels =
            (art->segment ? art_sprite1 : art_sprite0) + art->offset;
        g_sprites[i] = retro_sprite_pool_compile(
            &g_pool, pixels, art->width, art->height, RETRO_RING_STRIDE);
        if (!g_sprites[i]) return 0;
    }
    retro_sprite_pool_trim(&g_pool);
    return 1;
}

static void put(uint16_t id, int16_t x, int16_t y)
{
    retro_ring_add(&g_ring, g_sprites[id], x - art_sprites[id].origin_x,
                   y - art_sprites[id].origin_y);
}

/* Letters keep their advance where other sprites keep origin_y. */
static uint8_t put_letter(uint16_t id, int16_t x, int16_t y)
{
    if (x > -40 && x < 320) retro_ring_add(&g_ring, g_sprites[id], x, y);
    return art_sprites[id].origin_y;
}

static int16_t find_letter(const char *set, char c)
{
    const char *p = strchr(set, c);
    return p && c ? (int16_t)(p - set) : -1;
}

/* Sprite of each character, 0 for none, so drawing text needs no search. */
static uint8_t g_scroll_font[96], g_small_font[96];

static void init_fonts(void)
{
    uint8_t c;

    for (c = 0; c < 96; c++) {
        int16_t i = find_letter(ART_SCROLL_CHARS, (char)(c + 32));
        if (i >= 0) g_scroll_font[c] = (uint8_t)(SPR_SCROLL + i);
        i = find_letter(ART_SMALL_CHARS, (char)(c + 32));
        if (i >= 0) g_small_font[c] = (uint8_t)(SPR_SMALL + i);
    }
}

static void put_text(int16_t x, int16_t y, const char *text)
{
    for (; *text; text++) {
        uint8_t id = g_small_font[*text - 32];
        x += id ? put_letter(id, x, y) : 4;
    }
}

/*----------------------------------------------------------------------------
 * Lake and terrace: one line table entry per screen row
 *--------------------------------------------------------------------------*/

static uint8_t g_ripple[ART_WATER_ROWS];

static void init_lines(void)
{
    const uint8_t __far *row = art_water;
    uint16_t r;

    for (r = 0; r < ART_WATER_ROWS; r++) {
        g_lines[r].row = row;
        g_lines[r].plane_pitch = ART_WORLD_WIDTH / 4 + ART_LINE_EXTRA;
        g_ripple[r] = (uint8_t)(((r * r) >> 3) - r * 23);
        row += 4 * (ART_WORLD_WIDTH / 4 + ART_LINE_EXTRA);
    }
    row = art_ground;
    for (r = 0; r < ART_GROUND_ROWS; r++) {
        uint16_t period = art_ground_rows[r][0];
        retro_line_t __far *line = &g_lines[ART_WATER_ROWS + r];

        line->row = row;
        line->plane_pitch = period / 4 + ART_LINE_EXTRA;
        row += 4 * (period / 4 + ART_LINE_EXTRA);
        g_ground_center[r] = (period * 2 - 160) % period;
    }
}

/* The lake drifts with the mountains, so a page keeps most of it. A line is
 * drawn again only when its wave has moved it, and other lines only where
 * sprites were or where the scroll shows a new column. Only every
 * second or fourth line may move per frame, which nobody sees and saves most
 * of the work of a wave. */
static void update_lake(uint16_t sky_x)
{
    uint8_t phase = (uint8_t)g_time;
    uint8_t slow = (uint8_t)g_time;
    int8_t *drawn = g_wave[g_ring.hidden];
    const uint32_t *stale = g_ring.stale + WATER_TOP / RETRO_RING_CELL_ROWS;
    static uint8_t frame;
    uint8_t r;
    int16_t start = (int16_t)(sky_x - g_ring.lead);

    frame++;
    for (r = 0; r < ART_WATER_ROWS; r++) {
        int16_t x;

        g_cells[r] = stale[r >> 2];
        if (((r ^ (frame >> 1)) & g_detail->wave_mask) == 0) {
            /* Waves get wider and stronger toward the viewer. */
            int8_t wave = (int8_t)(
                (SIN(phase + g_ripple[r]) * (int16_t)(r + 8) +
                 SIN(slow + r * 9) * (int16_t)(r + 4)) >> 10);
            if (wave != drawn[r]) {
                drawn[r] = wave;
                g_cells[r] = RETRO_RING_ALL_CELLS;
            }
        }
        x = start + drawn[r];
        if (x < 0) x += ART_WORLD_WIDTH;
        else if (x >= ART_WORLD_WIDTH) x -= ART_WORLD_WIDTH;
        g_lines[r].x = x;
    }
}

static void update_floor(void)
{
    /* Terrace position inside its 512-pixel tile period, 17 bits. */
    uint32_t inside = g_travel & 0x1FFFFUL;
    uint16_t r;
    retro_line_t __far *line = g_lines + ART_WATER_ROWS;

    for (r = 0; r < ART_GROUND_ROWS; r++, line++) {
        uint16_t period = art_ground_rows[r][0];
        int16_t x = (int16_t)((inside * period) >> 17) + g_ground_center[r] -
                    g_ring.lead;
        if (x < 0) x += period;
        else if (x >= (int16_t)period) x -= period;
        line->x = x;
    }
}

/*----------------------------------------------------------------------------
 * Time of day: 16 colors are blended and sent per frame
 *--------------------------------------------------------------------------*/

#define BLEND_STEPS  64
#define HOLD_FRAMES  900

#define CHUNK 16
#define CHUNKS (256 / CHUNK)

static uint8_t g_palette[CHUNK * 3];
static uint8_t g_day;               /* palette we come from */
static uint8_t g_blend;             /* 0 to BLEND_STEPS */
static uint8_t g_chunk;
static uint16_t g_hold = HOLD_FRAMES;
static uint8_t g_fade;              /* start-up fade, 0 to BLEND_STEPS */
static uint8_t g_colors_left = CHUNKS;  /* chunks still to be sent */

static void palette_blend(void)
{
    const uint8_t __far *from = art_palette + g_day * 768U +
        g_chunk * (CHUNK * 3U);
    const uint8_t __far *to = art_palette +
        ((g_day + 1) % ART_PALETTE_COUNT) * 768U +
        g_chunk * (CHUNK * 3U);
    uint8_t i;

    for (i = 0; i < CHUNK * 3; i++) {
        uint16_t color = (from[i] * (uint16_t)(BLEND_STEPS - g_blend) +
                          to[i] * (uint16_t)g_blend) >> 6;
        g_palette[i] = (uint8_t)((color * g_fade) >> 6);
    }
}

static void palette_step(uint8_t steps)
{
    if (g_hold > steps) {
        g_hold -= steps;
    } else {
        g_hold = 0;
    }
    if (g_colors_left) g_colors_left--;
    if (++g_chunk < CHUNKS) return;
    g_chunk = 0;
    if (g_fade < BLEND_STEPS) {
        g_fade += 16;
        g_colors_left = CHUNKS;
    } else if (g_hold == 0) {
        g_colors_left = CHUNKS;
        g_blend++;
        if (g_blend >= BLEND_STEPS) {
            g_blend = 0;
            g_day = (g_day + 1) % ART_PALETTE_COUNT;
            g_hold = HOLD_FRAMES;
        }
    }
}

/*----------------------------------------------------------------------------
 * Particles: fire and spray
 *--------------------------------------------------------------------------*/

#define MAX_PARTICLES 56
enum { P_NONE, P_FIRE, P_SPRAY };

typedef struct {
    int16_t x, y, vx, vy;           /* 1/16 pixels */
    uint8_t kind;
    uint8_t age;
} particle_t;

static particle_t g_particles[MAX_PARTICLES];
static uint8_t g_next_particle;

static void spawn(uint8_t kind, int16_t x, int16_t y, int16_t vx, int16_t vy)
{
    particle_t *p = &g_particles[g_next_particle];

    if (++g_next_particle == MAX_PARTICLES) g_next_particle = 0;
    p->kind = kind;
    p->age = 0;
    p->x = x;
    p->y = y;
    p->vx = vx;
    p->vy = vy;
}

static void step_particles(void)
{
    uint8_t i;
    particle_t *p = g_particles;

    for (i = 0; i < MAX_PARTICLES; i++, p++) {
        if (!p->kind) continue;
        p->x += p->vx;
        p->y += p->vy;
        p->age++;
        if (p->kind == P_FIRE) {
            p->vy -= p->age & 1;
            if (p->age > 48) p->kind = P_NONE;
        } else {
            p->vy += 2;
            if (p->y > (WATER_LINE + 4) * 16) p->kind = P_NONE;
        }
    }
}

static void draw_particles(void)
{
    static const uint8_t frames[13] = {
        4, 3, 2, 1, 0, 0, 1, 1, 2, 2, 3, 4, 5
    };
    uint8_t i;
    particle_t *p = g_particles;

    for (i = 0; i < MAX_PARTICLES; i++, p++) {
        if (p->kind == P_FIRE) {
            put(SPR_FLAME + frames[p->age >> 2], p->x >> 4, p->y >> 4);
        } else if (p->kind == P_SPRAY) {
            put(p->age < 14 ? SPR_FOAM : SPR_FOAM + 1,
                p->x >> 4, p->y >> 4);
        }
    }
}

/*----------------------------------------------------------------------------
 * The dragon: the body follows the path of the head through the air
 *--------------------------------------------------------------------------*/

#define SEGMENTS    16
#define TRAIL       128             /* power of two */
#define TRAIL_STEP  48              /* 3 pixels */
#define AIR_SPEED   26              /* 1/16 pixels per step */

static int16_t g_trail_x[TRAIL];    /* air coordinates, 1/16 pixels */
static int16_t g_trail_y[TRAIL];
static uint8_t g_trail_head;
static int16_t g_air;               /* how far the air has moved */
static int16_t g_head_x = -70 * 16; /* screen position, 1/16 pixels */
static int16_t g_head_y = 60 * 16;
static int16_t g_aim_x = -70 * 16;
static int16_t g_aim_y = 60 * 16;
static uint8_t g_head_angle;
static uint8_t g_fire;
static uint8_t g_wet[SEGMENTS];
static uint16_t g_manual;           /* steps left under user control */

static const uint8_t g_body_size[SEGMENTS] = {
    2, 1, 1, 0, 0, 0, 1, 1, 1, 2, 2, 3, 3, 3, 4, 4
};
/* Distance along the trail, in 1/16 pixels. */
static int16_t g_body_distance[SEGMENTS];

static int16_t length(int16_t dx, int16_t dy)
{
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return dx > dy ? dx + (dy * 3 >> 3) : dy + (dx * 3 >> 3);
}

/* Direction in twelfths of a turn, counterclockwise from the right. */
static uint8_t direction(int16_t dx, int16_t dy)
{
    int16_t ax = dx < 0 ? -dx : dx;
    int16_t ay = dy < 0 ? -dy : dy;
    uint8_t q;

    if (ay * 4 < ax) q = 0;
    else if (ay < ax) q = 1;
    else if (ay < ax * 4) q = 2;
    else q = 3;
    if (dx < 0) return dy <= 0 ? 6 - q : 6 + q;
    if (dy <= 0) return q;
    return q ? 12 - q : 0;
}

static void init_dragon(void)
{
    static const uint8_t spacing[] = ART_SPACING;
    int16_t at = 14 * 16;
    uint8_t i;

    for (i = 0; i < SEGMENTS; i++) {
        g_body_distance[i] = at;
        at += spacing[g_body_size[i]];
    }
    for (i = 0; i < TRAIL; i++) {
        g_trail_x[i] = g_head_x - (TRAIL - 1 - i) * TRAIL_STEP;
        g_trail_y[i] = g_head_y;
    }
    g_trail_head = TRAIL - 1;
}

/* Where the show wants the head to be. */
static void autopilot(void)
{
    uint16_t t = g_time;
    uint16_t part = t % 1500;
    int16_t x = 176 + (SIN(t >> 1) * 60 >> 7) + (SIN(t * 3 >> 2) * 20 >> 7);
    int16_t y = 74 + (SIN(t + (t >> 2)) * 36 >> 7) + (SIN(t >> 1) * 10 >> 7);

    if (t < 690) x = -70;              /* the logo comes first */
    g_fire = 0;
    if (part >= 420 && part < 420 + 256) {
        /* Two loops */
        uint8_t a = (uint8_t)((part - 420) * 2);
        x = 170 + (SIN(a) * 58 >> 7);
        y = 74 + (COS(a) * 50 >> 7);
    } else if (part >= 850 && part < 1130) {
        /* Dive into the lake and leap out again */
        uint8_t a = (uint8_t)((part - 850) * 256UL / 140);
        x = 180 + (SIN((part - 850) >> 1) * 40 >> 7);
        y = 128 - (SIN(a + 64) * 72 >> 7);
    }
    if ((part >= 250 && part < 380) || (part >= 1210 && part < 1400)) {
        g_fire = 1;
    }
    g_aim_x = x * 16;
    g_aim_y = y * 16;
}

static void step_dragon(void)
{
    int16_t x, y, dx, dy, d;
    uint8_t up = (uint8_t)retro_key_down(KEY_UP);
    uint8_t down = (uint8_t)retro_key_down(KEY_DOWN);
    uint8_t left = (uint8_t)retro_key_down(KEY_LEFT);
    uint8_t right = (uint8_t)retro_key_down(KEY_RIGHT);

    if (up || down || left || right) g_manual = 350;
    if (g_manual) {
        g_manual--;
        g_fire = 0;
        g_aim_x += (right - left) * 44;
        g_aim_y += (down - up) * 40;
        if (g_aim_x < 20 * 16) g_aim_x = 20 * 16;
        if (g_aim_x > 300 * 16) g_aim_x = 300 * 16;
        if (g_aim_y < 12 * 16) g_aim_y = 12 * 16;
        if (g_aim_y > 158 * 16) g_aim_y = 158 * 16;
    } else {
        autopilot();
    }
    if (retro_key_down(KEY_SPACE)) g_fire = 1;

    g_head_x += (g_aim_x - g_head_x) >> 4;
    g_head_y += (g_aim_y - g_head_y) >> 4;
    g_air += AIR_SPEED;

    x = g_head_x + g_air;
    y = g_head_y;
    for (;;) {
        dx = x - g_trail_x[g_trail_head];
        dy = y - g_trail_y[g_trail_head];
        d = length(dx, dy);
        if (d < TRAIL_STEP) break;
        dx = g_trail_x[g_trail_head] + (int16_t)((long)dx * TRAIL_STEP / d);
        dy = g_trail_y[g_trail_head] + (int16_t)((long)dy * TRAIL_STEP / d);
        g_trail_head = (g_trail_head + 1) & (TRAIL - 1);
        g_trail_x[g_trail_head] = dx;
        g_trail_y[g_trail_head] = dy;
    }
    {
        uint8_t back = (g_trail_head - 3) & (TRAIL - 1);
        g_head_angle = direction(x - g_trail_x[back], y - g_trail_y[back]);
    }

    if (g_fire && !(g_time & g_detail->flame_mask)) {
        uint8_t a = (uint8_t)((g_head_angle * 171U) >> 3);  /* 256 / 12 */
        int16_t c = COS(a), s = SIN(a);
        int16_t noise = (int16_t)(random16() & 15) - 8;
        int16_t flow = (int16_t)(random16() & 15) - 8;
        spawn(P_FIRE, g_head_x + c * 3 - (s >> 1), g_head_y - s * 3 - (c >> 1),
              (c * 5 >> 3) + flow - 6, -(s * 5 >> 3) + noise);
    }
}

typedef struct {
    int16_t x, y;                   /* screen pixels */
    uint8_t angle;
} segment_t;

static segment_t g_segments[SEGMENTS];

static void place_dragon(void)
{
    int16_t px = g_head_x + g_air;
    int16_t py = g_head_y;
    int16_t first = length(px - g_trail_x[g_trail_head],
                           py - g_trail_y[g_trail_head]);
    uint8_t i;

    for (i = 0; i < SEGMENTS; i++) {
        int16_t at = g_body_distance[i] - first;
        uint8_t k = (uint8_t)(at / TRAIL_STEP);
        int16_t part = at - k * TRAIL_STEP;
        uint8_t a = (g_trail_head - k) & (TRAIL - 1);
        uint8_t b = (a - 1) & (TRAIL - 1);
        int16_t dx = g_trail_x[a] - g_trail_x[b];
        int16_t dy = g_trail_y[a] - g_trail_y[b];
        segment_t *s = &g_segments[i];
        uint8_t c = (a + 1) & (TRAIL - 1);
        uint8_t wet;

        s->x = (g_trail_x[a] - g_air - dx * part / TRAIL_STEP + 8) >> 4;
        s->y = (g_trail_y[a] - dy * part / TRAIL_STEP + 8) >> 4;
        if (k) {
            /* Two steps give a steadier direction. */
            dx = g_trail_x[c] - g_trail_x[b];
            dy = g_trail_y[c] - g_trail_y[b];
        }
        s->angle = direction(dx, dy);

        wet = s->y > WATER_LINE;
        if (wet != g_wet[i]) {
            g_wet[i] = wet;
            k = i < 9 ? 4 : 2;
            if (g_detail->take_turns) k >>= 1;
            for (; k; k--) {
                spawn(P_SPRAY, s->x * 16, WATER_LINE * 16,
                      (int16_t)(random16() & 63) - 44,
                      -20 - (int16_t)(random16() & 31));
            }
        }
    }
}

static void draw_dragon(void)
{
    int8_t i;

    g_ring.clip_bottom = WATER_LINE;
    for (i = SEGMENTS - 1; i >= 0; i--) {
        const segment_t *s = &g_segments[i];
        if (i == 4 || i == 8) {
            put(SPR_LEGS + s->angle, s->x, s->y);
        } else {
            put(SPR_BODY + g_body_size[i] * ART_ANGLES + s->angle,
                s->x, s->y);
        }
    }
    {
        uint16_t id = SPR_HEAD + g_head_angle;
        if (g_fire) {
            if (g_head_angle <= 1) id = SPR_HEAD_OPEN + 1 + g_head_angle;
            else if (g_head_angle == 11) id = SPR_HEAD_OPEN;
        }
        put(id, (g_head_x + 8) >> 4, (g_head_y + 8) >> 4);
    }
    g_ring.clip_bottom = ROWS;
}

/* The lake is seen at a flat angle, so heights shrink in the mirror. */
static int16_t mirror_y(int16_t y)
{
    return WATER_LINE - 6 + ((WATER_LINE - y) * 5 >> 4);
}

static int16_t mirror_x(int16_t x, int16_t y)
{
    return x + (SIN(g_time * 3 + y * 13) * (y - 100) >> 11);
}

static void draw_dragon_reflection(void)
{
    int8_t i;

    for (i = SEGMENTS - 1; i >= -1; i--) {
        int16_t x, y;

        if (i >= 0 && i % g_detail->mirror_step) continue;
        x = i < 0 ? g_head_x >> 4 : g_segments[i].x;
        y = i < 0 ? g_head_y >> 4 : g_segments[i].y;
        if (y > WATER_LINE) continue;
        y = mirror_y(y);
        put(i < 0 ? SPR_HEAD_REFLECTION
                  : SPR_BODY_REFLECTION + g_body_size[i],
            mirror_x(x, y), y);
    }
}

/*----------------------------------------------------------------------------
 * Balls in 3D formations
 *--------------------------------------------------------------------------*/

#define MAX_BALLS     64
#define SHAPES        (sizeof(art_shapes) / sizeof(art_shapes[0]))
#define SHAPE_STEPS   520
#define MORPH_STEPS   64
#define BUCKETS       16

typedef struct {
    int16_t x, y;
    uint8_t bucket;
} ball_t;

static ball_t g_balls[MAX_BALLS];
static int16_t g_push_x[MAX_BALLS], g_push_y[MAX_BALLS];   /* 1/16 pixels */
static int16_t g_speed_x[MAX_BALLS], g_speed_y[MAX_BALLS];
static uint8_t g_order[MAX_BALLS];
static uint8_t g_ball_count;
static uint8_t g_bucket_end[BUCKETS + 1];

/* Fire kicks balls away and springs pull them home. */
static void set_ball_count(uint8_t count)
{
    while (g_ball_count < count) {      /* new ones drop in from above */
        g_push_x[g_ball_count] = 0;
        g_push_y[g_ball_count] = -150 * 16;
        g_speed_x[g_ball_count] = g_speed_y[g_ball_count] = 0;
        g_ball_count++;
    }
    g_ball_count = count;
}

static void step_balls(void)
{
    uint8_t i;
    uint8_t turn = (uint8_t)g_time & 3;

    for (i = turn; i < MAX_PARTICLES; i += 4) {
        const particle_t *p = &g_particles[i];
        int16_t x = p->x >> 4;
        int16_t y = p->y >> 4;
        uint8_t k;

        if (p->kind != P_FIRE) continue;
        for (k = 0; k < g_ball_count; k++) {
            int16_t dx = g_balls[k].x - x;
            int16_t dy = g_balls[k].y - y;
            if (dx > -10 && dx < 10 && dy > -10 && dy < 10) {
                g_speed_x[k] += (p->vx >> 1) + dx * 2;
                g_speed_y[k] += (p->vy >> 1) + dy * 3;
            }
        }
    }
    for (i = turn & 1; i < g_ball_count; i += 2) {
        if (!(g_push_x[i] | g_push_y[i] | g_speed_x[i] | g_speed_y[i])) {
            continue;
        }
        g_push_x[i] += g_speed_x[i];
        g_push_y[i] += g_speed_y[i];
        g_speed_x[i] -= (g_push_x[i] >> 7) + (g_speed_x[i] >> 5);
        g_speed_y[i] -= (g_push_y[i] >> 7) + (g_speed_y[i] >> 5);
    }
}

static void place_balls(void)
{
    uint16_t cycle = g_time / SHAPE_STEPS;
    uint16_t part = g_time % SHAPE_STEPS;
    const int8_t __far (*to)[3] = art_shapes[cycle % SHAPES];
    const int8_t __far (*from)[3] = art_shapes[(cycle + SHAPES - 1) % SHAPES];
    uint8_t morph = part < MORPH_STEPS ? (uint8_t)part : MORPH_STEPS;
    uint8_t a = (uint8_t)(g_time + (g_time >> 2));
    uint8_t b = (uint8_t)(SIN(g_time >> 1) >> 1);
    int16_t sa = SIN(a), ca = COS(a), sb = SIN(b), cb = COS(b);
    int16_t cx = 168 + (SIN(g_time >> 1) * 70 >> 7);
    int16_t cy = 66 + (SIN(g_time) * 12 >> 7) - g_balls_away;
    uint8_t count[BUCKETS];
    uint8_t i;

    memset(count, 0, sizeof(count));
    for (i = 0; i < g_ball_count; i++) {
        /* Spread over the shape, also when only some of them are shown. */
        const int8_t __far *t = to[(i * 37) & (MAX_BALLS - 1)];
        const int8_t __far *f = from[(i * 37) & (MAX_BALLS - 1)];
        int16_t x = t[0], y = t[1], z = t[2];
        int16_t x1, y1, z1;
        uint16_t scale;

        if (morph < MORPH_STEPS) {
            x = f[0] + ((x - f[0]) * morph >> 6);
            y = f[1] + ((y - f[1]) * morph >> 6);
            z = f[2] + ((z - f[2]) * morph >> 6);
        }
        x1 = (x * ca - z * sa) >> 7;
        z1 = (x * sa + z * ca) >> 7;
        y1 = (y * cb - z1 * sb) >> 7;
        z1 = (y * sb + z1 * cb) >> 7;          /* -64 to 63, near is + */
        if (z1 < -64) z1 = -64;
        if (z1 > 63) z1 = 63;
        scale = 128 + z1;
        g_balls[i].x = cx + ((x1 * (int16_t)scale) >> 7) + (g_push_x[i] >> 4);
        g_balls[i].y = cy - ((y1 * (int16_t)scale) >> 7) + (g_push_y[i] >> 4);
        g_balls[i].bucket = (uint8_t)((z1 + 64) >> 3);
        count[g_balls[i].bucket]++;
    }

    /* Counting sort, far to near. */
    g_bucket_end[0] = 0;
    for (i = 0; i < BUCKETS; i++) {
        g_bucket_end[i + 1] = g_bucket_end[i] + count[i];
        count[i] = g_bucket_end[i];
    }
    for (i = 0; i < g_ball_count; i++) {
        g_order[count[g_balls[i].bucket]++] = i;
    }
}

static void draw_balls(uint8_t first_bucket, uint8_t last_bucket)
{
    static const uint8_t size[BUCKETS] = {
        0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3
    };
    uint8_t i = g_bucket_end[first_bucket];
    uint8_t end = g_bucket_end[last_bucket];

    for (; i < end; i++) {
        uint8_t k = g_order[i];
        const ball_t *ball = &g_balls[k];
        put(SPR_BALL + ((k & 1) << 2) + size[ball->bucket], ball->x, ball->y);
    }
}

static void draw_ball_reflections(void)
{
    uint8_t i;

    if (!g_detail->ball_mirrors) return;

    for (i = 0; i < g_ball_count; i++) {
        const ball_t *ball = &g_balls[i];
        int16_t y = mirror_y(ball->y);
        put(SPR_BALL_REFLECTION + (ball->bucket >> 2), mirror_x(ball->x, y),
            y);
    }
}

/*----------------------------------------------------------------------------
 * Scenery and text
 *--------------------------------------------------------------------------*/

/* The moon is so far away that it stays in place while the lake scrolls. */
#define MOON_X 262
#define MOON_Y 28                   /* its rows fill whole cells of the ring */

static void draw_moon_path(void)
{
    uint8_t i;

    for (i = 0; i < 8; i++) {
        int8_t s = SIN(g_time * 2 + i * 67);

        put(SPR_GLINT + (s > 60 ? 2 : s > -30 ? 1 : 0),
            MOON_X + (SIN(g_time + i * 41) * (i + 3) >> 7),
            WATER_TOP + 4 + i * 5);
    }
}

/* Columns stand on the terrace: same camera as the floor. */
static void draw_pillars(uint8_t near_row)
{
    uint16_t camera = (uint16_t)(g_travel >> 8);
    uint16_t spacing = near_row || g_detail->pillars < 2 ? 1024 : 512;
    int16_t scale = near_row ? 310 : 112;           /* 8.8 */
    int16_t at = (int16_t)(spacing / 2 - (camera & (spacing - 1)));
    int8_t i;

    for (i = -1; i <= 1; i++) {
        int16_t x = 160 + (int16_t)(((long)(at + i * (int16_t)spacing) *
                                     scale) >> 8);
        if (x > -40 && x < 360) {
            put(SPR_PILLAR + near_row, x, near_row ? 206 : GROUND_TOP + 6);
        }
    }
}

static void draw_logo(void)
{
    static const char *line[2] = { "DRAGON", "LAKE" };
    static const uint8_t start[2] = { 78, 110 };
    uint8_t row, i;
    uint8_t index = 0;

    if (g_time < 60 || g_time > 720) return;
    for (row = 0; row < 2; row++) {
        int16_t x = start[row];
        for (i = 0; line[row][i]; i++, index++) {
            int16_t t = g_time - 60 - index * 9;
            int16_t y = 28 + row * 34;
            uint16_t id = SPR_LOGO +
                          find_letter(ART_LOGO_CHARS, line[row][i]);

            if (t < 64) y -= (int16_t)((long)(64 - t) * (64 - t) >> 5);
            else y += SIN((t - 64) * 2) >> 5;
            if (t > 500) y -= (int16_t)((long)(t - 500) * (t - 500) >> 6);
            if (y > -40) put_letter(id, x, y);
            x += art_sprites[id].origin_y + 3;
        }
    }
}

static const char g_message[] =
    "WELCOME TO DRAGON LAKE!   EVERYTHING THAT MOVES IS A COMPILED SPRITE, "
    "DRAWN WITH 32-BIT WRITES IN ONE PASS PER VGA PLANE.   "
    "THE MOUNTAINS USE HARDWARE SCROLLING IN A 64K RING.   "
    "THE LAKE AND THE FLOOR SCROLL EVERY LINE AT ITS OWN SPEED.   "
    "ONE FRAME PER RETRACE, 70 TIMES A SECOND.   "
    "STEER THE DRAGON WITH THE ARROW KEYS, SPACE BREATHES FIRE...   "
    "386 AND VGA, 320X200, 256 COLORS, MODE X.          ";

#define TURN_STEPS  1600

static void step_turns(void)
{
    uint8_t text_turn = (uint8_t)((g_time / TURN_STEPS) & 1);
    uint8_t text = !g_detail->take_turns || text_turn;
    uint8_t balls = !g_detail->take_turns || !text_turn;

    if (g_time < 700) text = balls = 0; /* only the logo */
    if (!text && g_text_away < AWAY) g_text_away++;
    if (!balls && g_balls_away < AWAY) g_balls_away++;
    /* Each waits until the other one is gone. */
    if (text && g_text_away &&
        (balls || g_balls_away == AWAY)) g_text_away--;
    if (balls && g_balls_away &&
        (text || g_text_away == AWAY)) g_balls_away--;
}

static void draw_message(void)
{
    static uint16_t first;
    static int16_t offset = 320;
    static uint16_t last_time;
    int16_t x;
    uint16_t i;

    if (g_text_away < 32) offset -= (int16_t)(g_time - last_time) * 2;
    last_time = g_time;
    if (g_text_away >= 32) return;      /* below the screen, and waiting */

    /* The wave runs against the text. If it ran along with it, every letter
     * would keep its height and the line would look frozen. */
    x = offset;
    i = first;
    while (x < 320) {
        uint8_t id = g_scroll_font[g_message[i] - 32];
        uint8_t advance = 7;

        if (id) {
            advance = put_letter(id, x, GROUND_TOP + 6 + g_text_away +
                                 (SIN(x - g_time) * 6 >> 7)) + 1;
        }
        if (x + advance < -24) {
            first = i + 1;
            offset = x + advance;
            if (!g_message[first]) first = 0;
        }
        x += advance;
        if (!g_message[++i]) i = 0;
    }
}

static void put_number(char *out, uint16_t value)
{
    uint8_t i;

    for (i = 3; i; i--) {
        out[i - 1] = value || i == 3 ? '0' + value % 10 : ' ';
        value /= 10;
    }
}

/*----------------------------------------------------------------------------
 * Main loop
 *--------------------------------------------------------------------------*/

static uint32_t g_frame_clocks = FRAME_CLOCKS;

/* The shortest of a few frames: an interrupt can only make one longer. */
static void measure_frame(void)
{
    uint32_t shortest = 0xFFFFFFFFUL;
    uint32_t last = 0;
    uint8_t i;

    for (i = 0; i < 8; i++) {
        uint32_t now;

        while (inp(0x3DA) & 8) {}
        while (!(inp(0x3DA) & 8)) {}
        now = clock_read();
        if (i && now - last < shortest) shortest = now - last;
        last = now;
    }
    if (shortest > FRAME_CLOCKS / 2 && shortest < FRAME_CLOCKS * 2UL) {
        g_frame_clocks = shortest;
    }
}

/* Show the page at the next retrace and return the time of that retrace.
 * The music interrupt can hide the short retrace signal. It is never held
 * back, because that makes the music uneven: after each interrupt the clock
 * tells whether the retrace has passed. */
static uint32_t flip(uint32_t last)
{
    uint16_t periods = g_periods;
    uint32_t elapsed = clock_read() - last;
    uint32_t next = g_frame_clocks;
    uint32_t now;

    while (next <= elapsed) next += g_frame_clocks;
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

static void run(void)
{
    static char fps[] = "FPS    ";
    static char sprites[] = "SPRITES    ";
    uint32_t last;
    uint32_t second;
    uint16_t frames = 0;
    uint16_t all_frames = 0;
    uint32_t all_sprites = 0;
    uint16_t sky_x;
    uint8_t show_counters = 1;
    uint8_t steps = 1;
    uint8_t i;

    measure_frame();
    last = second = g_mark = clock_read();
    for (;;) {
        uint32_t now;

        retro_keyboard_update();
        if (retro_key_down(KEY_ESC)) break;
        if (retro_key_pressed(KEY_H)) {
            show_counters = (show_counters + 1) % 3;
        }
        if (retro_key_pressed(KEY_T)) g_hold = 0;
        if ((retro_key_pressed(KEY_EQUALS) ||
             retro_key_pressed(KEY_NUMPAD_PLUS)) &&
            g_ball_count <= MAX_BALLS - 8) {
            g_auto = 0;
            set_ball_count(g_ball_count + 8);
        }
        if ((retro_key_pressed(KEY_MINUS) ||
             retro_key_pressed(KEY_NUMPAD_MINUS)) &&
            g_ball_count >= 8) {
            g_auto = 0;
            set_ball_count(g_ball_count - 8);
        }

        for (i = 0; i < steps; i++) {
            g_time++;
            g_travel += FRONT_SPEED;
            step_dragon();
            step_particles();
            step_balls();
            step_turns();
        }
        place_dragon();
        if (g_balls_away < AWAY) place_balls();
        sky_x = (uint16_t)((g_travel >> SKY_SHIFT) % ART_WORLD_WIDTH);

        spent_on(T_LOGIC);
        retro_ring_scroll(&g_ring, g_travel >> SKY_SHIFT);
        spent_on(T_SCROLL);
        update_lake(sky_x);
        modex_draw_lines(g_lines, g_cells, ART_WATER_ROWS,
                         RETRO_RING_LINES(&g_ring, WATER_TOP),
                         RETRO_RING_STRIDE);
        update_floor();
        modex_draw_lines(g_lines + ART_WATER_ROWS, NULL, ART_GROUND_ROWS,
                         RETRO_RING_LINES(&g_ring, GROUND_TOP),
                         RETRO_RING_STRIDE);
        spent_on(T_LINES);

        /* Back to front */
        g_ring.clip_top = WATER_TOP;
        g_ring.clip_bottom = GROUND_TOP;
        draw_moon_path();
        if (g_balls_away < 60) draw_ball_reflections();
        if (g_detail->mirror_step) draw_dragon_reflection();
        g_ring.clip_top = 0;
        g_ring.clip_bottom = ROWS;
        put(SPR_MOON, MOON_X, MOON_Y);
        if (g_balls_away < AWAY) draw_balls(0, BUCKETS / 2);
        draw_dragon();
        if (g_balls_away < AWAY) draw_balls(BUCKETS / 2, BUCKETS);
        draw_particles();
        draw_logo();
        draw_message();
        if (g_detail->pillars > 0) draw_pillars(0);
        if (g_detail->pillars > 1) draw_pillars(1);
        if (show_counters) put_text(6, 4, fps);
        if (show_counters == 2) {
            put_number(sprites + 8, g_ring.list.count + 10);
            put_text(60, 4, sprites);
        }
        all_frames++;
        all_sprites += g_ring.list.count;
        spent_on(T_LIST);
        retro_ring_draw(&g_ring);
        spent_on(T_SPRITES);

        if (g_colors_left) palette_blend();
        govern(clock_read() - last);
        now = flip(last);
        if (g_colors_left) {
            retro_modex_palette_set_range(g_chunk * CHUNK, CHUNK,
                                          g_palette);
        }
        frames++;
        if (now - second >= PIT_RATE / 2) {
            put_number(fps + 4,
                       (uint16_t)((frames * PIT_RATE + (now - second) / 2) /
                                  (now - second)));
            frames = 0;
            second = now;
        }
        /* Whole 70 Hz steps since the last frame, so speed does not depend on
         * the machine. The flip waits for the retrace, so each frame is a
         * whole number of steps and nothing has to be carried over. Carrying
         * the remainder could turn an even 1, 1, 1 into 0, 2, 0, 2. */
        steps = 1;
        while (steps < MAX_STEPS &&
               now - last > g_frame_clocks * steps + g_frame_clocks / 2) {
            steps++;
        }
        last = now;
        palette_step(steps);
        spent_on(T_WAIT);
        if (g_timing && g_time >= 2400) break;
    }
    if (g_timing) write_timing(all_frames, all_sprites);
}

static int demo(int argc, char **argv)
{
    static uint8_t black[96];
    const char *song = argc > 1 ? argv[1] : "ASSETS\\GRID.RAD";
    retro_modex_state_t state;
    retro_ring_source_t source;
    uint8_t music = 0;
    uint8_t i;

    printf("Dragon Lake: compiling %u sprites...\n",
           (unsigned)ART_SPRITE_COUNT);
    if (!load_sprites()) {
        printf("Not enough memory: about 560 KB must be free.\n");
        return 1;
    }
    if (song[0] == '/' && (song[1] | 32) == 't') g_timing = 1;
    if (song[0] != '/' && retro_rad_init(0x388) == RAD_OK) {
        if (retro_rad_load(song) == RAD_OK) {
            music = 1;
        } else {
            retro_rad_shutdown();
        }
    }

    for (i = 0; i < ART_SKY_ROWS; i++) {
        uint8_t half = ART_SKY_ROWS / 2;
        g_sky_rows[i] = i < half
            ? art_sky0 + (uint16_t)i * ART_WORLD_WIDTH
            : art_sky1 + (uint16_t)(i - half) * ART_WORLD_WIDTH;
    }
    init_fonts();
    init_lines();
    init_dragon();
    set_ball_count(g_detail->balls);

    if (retro_modex_init_ex(ROWS, RETRO_RING_STRIDE, &state)
        != RETRO_MODEX_OK) {
        if (music) retro_rad_shutdown();
        return 1;
    }
    for (i = 0; i < 8; i++) {
        retro_modex_palette_set_range(i * 32, 32, black);
    }
    source.rows = g_sky_rows;
    source.columns = ART_WORLD_WIDTH / 4;
    retro_ring_init(&g_ring, &source, ART_SKY_ROWS, ROWS, g_list, MAX_ITEMS);

    if (music) {
        retro_rad_set_looping(1);
        retro_rad_play();
    }
    clock_start(music ? retro_rad_get_hertz() : 0);
    retro_keyboard_init();
    run();
    retro_keyboard_shutdown();
    clock_stop();
    if (music) {
        retro_rad_stop();
        retro_rad_shutdown();
    }
    retro_modex_shutdown();
    retro_sprite_pool_free(&g_pool);
    return 0;
}

int main(int argc, char **argv)
{
    /* This file is compiled for the 386: check before anything else. */
    if (!retro_require_386()) return 1;
    return demo(argc, argv);
}
