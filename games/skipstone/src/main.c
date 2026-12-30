/*
 * Skipstone: a side-scrolling shooter. This is the first test scene.
 *
 *   Sky and colossi     ring-buffer hardware scroll, cleaned from a master copy
 *   Lake and causeway   one source row and pixel offset per screen line
 *   Everything else     compiled sprites in a single four-plane pass
 *
 * Arrows steer, Ctrl fires, Space changes the weapon, Esc quits. Without input
 * the game plays by itself.
 *
 *   SKIP       play
 *   SKIP /T    time 2400 steps and write SKIP.LOG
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
#include <retro/ring_scroll.h>
#include "art.h"

#define ROWS          200
#define WATER_TOP     ART_SKY_ROWS
#define GROUND_TOP    (ART_SKY_ROWS + ART_WATER_ROWS)
#define SURFACE       148           /* where shots skip and splashes rise */
#define MAX_ITEMS     160
#define FRAME_CLOCKS  17025U        /* PIT clocks in one 70 Hz frame */
#define FRONT_SPEED   (4 * 256)
#define SKY_SHIFT     10
#define F(x)          ((x) * 16)    /* positions are 1/16 pixels */
#define SIN(a)        (art_sine[(uint8_t)(a)])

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
static int8_t g_wave[2][ART_WATER_ROWS];
static uint8_t g_ripple[ART_WATER_ROWS];
static uint16_t g_ground_center[ART_GROUND_ROWS];
static retro_sprite_pool_t g_pool;
static const retro_compiled_sprite_t __far *g_sprites[ART_SPRITE_COUNT];

static uint16_t g_time;
static uint32_t g_travel;

/*--- clock ----------------------------------------------------------------*/

static void (__interrupt __far *g_old_timer)();
static volatile uint16_t g_periods;

static void __interrupt __far timer_isr(void)
{
    g_periods++;
    _chain_intr(g_old_timer);
}

static void clock_mode(uint8_t mode)
{
    outp(0x43, mode);
    outp(0x40, 0);
    outp(0x40, 0);
}

static uint32_t clock_read(void)
{
    uint16_t periods, count;

    do {
        periods = g_periods;
        outp(0x43, 0);
        count = inp(0x40);
        count |= (uint16_t)inp(0x40) << 8;
    } while (periods != g_periods);
    return ((uint32_t)periods << 16) + (uint16_t)(65535U - count);
}

/*--- sprites --------------------------------------------------------------*/

static int load_sprites(void)
{
    uint16_t i;

    retro_sprite_pool_init(&g_pool, 0x8000);
    for (i = 0; i < ART_SPRITE_COUNT; i++) {
        const art_sprite_t *art = &art_sprites[i];
        g_sprites[i] = retro_sprite_pool_compile(&g_pool,
            (art->segment ? art_sprite1 : art_sprite0) + art->offset,
            art->width, art->height, RETRO_RING_STRIDE);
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

/*--- lake and causeway ----------------------------------------------------*/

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
        uint16_t period = art_ground_rows[r];
        g_lines[ART_WATER_ROWS + r].row = row;
        g_lines[ART_WATER_ROWS + r].plane_pitch = period / 4 + ART_LINE_EXTRA;
        row += 4 * (period / 4 + ART_LINE_EXTRA);
        g_ground_center[r] = (period * 2 - 160) % period;
    }
}

/* Only every fourth lake line may move per frame; see demos/dragon_lake. */
static void update_lake(uint16_t sky_x)
{
    static uint8_t frame;
    int8_t *drawn = g_wave[g_ring.hidden];
    const uint32_t *stale = g_ring.stale + WATER_TOP / RETRO_RING_CELL_ROWS;
    uint8_t phase = (uint8_t)g_time;
    int16_t start = (int16_t)(sky_x - g_ring.lead);
    uint8_t r;

    frame++;
    for (r = 0; r < ART_WATER_ROWS; r++) {
        int16_t x;

        g_cells[r] = stale[r >> 2];
        if (((r ^ (frame >> 1)) & 3) == 0) {
            int8_t wave = (int8_t)(
                (SIN(phase + g_ripple[r]) * (int16_t)(r + 8) +
                 SIN(phase + r * 9) * (int16_t)(r + 4)) >> 10);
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
    uint32_t inside = g_travel & 0x1FFFFUL;
    retro_line_t __far *line = g_lines + ART_WATER_ROWS;
    uint16_t r;

    for (r = 0; r < ART_GROUND_ROWS; r++, line++) {
        uint16_t period = art_ground_rows[r];
        int16_t x = (int16_t)((inside * period) >> 17) + g_ground_center[r] -
                    g_ring.lead;
        if (x < 0) x += period;
        else if (x >= (int16_t)period) x -= period;
        line->x = x;
    }
}

/*--- game -----------------------------------------------------------------*/

enum { W_SKIP, W_FAN, W_LANCE, W_HOMING, WEAPONS };
enum { S_NONE, S_BOLT, S_SKIP, S_MISSILE };
enum { K_NONE, K_BEETLE, K_JELLY, K_CRAB, K_ANGLER };

#define SHOTS    14
#define FOES     7
#define ORBS     8
#define BLASTS   6

typedef struct { int16_t x, y, vx, vy; uint8_t kind, angle; } shot_t;
typedef struct {
    int16_t x, y, home;
    uint8_t kind, hp, age, half_w, half_h;
} foe_t;
typedef struct { int16_t x, y, vx, vy; uint8_t live; } orb_t;
typedef struct { int16_t x, y; uint8_t live, age, first, last; } blast_t;

static shot_t g_shots[SHOTS];
static foe_t g_foes[FOES];
static orb_t g_orbs[ORBS];
static blast_t g_blasts[BLASTS];
static orb_t g_gift;                /* live is the capsule plus one */
static int16_t g_x = F(70), g_y = F(70), g_vy;
static uint8_t g_weapon, g_beam, g_reload, g_volley;
static uint16_t g_manual;
static uint32_t g_score;
static uint16_t g_seed = 0xACE1;

static uint16_t random16(void)
{
    g_seed ^= g_seed << 7;
    g_seed ^= g_seed >> 9;
    g_seed ^= g_seed << 8;
    return g_seed;
}

static void blast(uint8_t first, uint8_t last, int16_t x, int16_t y)
{
    blast_t *b = g_blasts;
    uint8_t i;

    for (i = 0; i < BLASTS - 1 && b->live; i++) b++;
    b->live = 1;
    b->age = 0;
    b->first = first;
    b->last = last;
    b->x = x;
    b->y = y;
}

static void shoot(uint8_t kind, int16_t dx, int16_t dy, int16_t vx, int16_t vy)
{
    shot_t *s = g_shots;
    uint8_t i;

    for (i = 0; i < SHOTS; i++, s++) {
        if (s->kind) continue;
        s->kind = kind;
        s->x = g_x + F(dx);
        s->y = g_y + F(dy);
        s->vx = vx;
        s->vy = vy;
        s->angle = vy < 0 ? 24 : 232;   /* 1/256 turns, up is + */
        return;
    }
}

static void fire(void)
{
    g_beam = 0;
    if (g_weapon == W_LANCE) {
        g_beam = 1;
        return;
    }
    if (g_reload) return;
    g_volley ^= 1;
    if (g_weapon == W_HOMING) {
        g_reload = 16;
        shoot(S_MISSILE, 0, 6, 40, g_volley ? 24 : -24);
        shoot(S_BOLT, 30, 3, 112, 0);
    } else {
        g_reload = 9;
        shoot(S_BOLT, 30, 3, 112, 0);
        if (g_weapon == W_FAN) shoot(S_SKIP, 26, 3, 96, -48);
        if (g_volley || g_weapon == W_FAN) shoot(S_SKIP, 26, 5, 96, 48);
    }
}

static foe_t *spawn(uint8_t kind, int16_t x, int16_t y)
{
    static const uint8_t hp[] = { 0, 2, 3, 200, 200 };
    static const uint8_t half_w[] = { 0, 14, 10, 50, 44 };
    static const uint8_t half_h[] = { 0, 10, 13, 40, 30 };
    foe_t *f = g_foes;
    uint8_t i;

    for (i = 0; i < FOES; i++, f++) {
        if (f->kind) continue;
        f->kind = kind;
        f->x = F(x);
        f->home = f->y = F(y);
        f->hp = hp[kind];
        f->half_w = half_w[kind];
        f->half_h = half_h[kind];
        f->age = 0;
        return f;
    }
    return 0;
}

static void hurt(foe_t *f, uint8_t amount, int16_t x, int16_t y)
{
    if (f->hp > amount) {
        f->hp -= amount;
        if (f->kind >= K_CRAB && !(f->hp & 7)) blast(SPR_POP, 7, x, y);
        return;
    }
    g_score += f->kind >= K_CRAB ? 5000 : 150;
    if (f->kind >= K_CRAB) {
        blast(SPR_BOOM, 9, f->x - F(28), f->y);
        blast(SPR_BOOM, 9, f->x + F(26), f->y - F(18));
        blast(SPR_BOOM, 9, f->x + F(8), f->y + F(22));
    } else {
        if (f->kind == K_BEETLE) blast(SPR_BOOM, 9, f->x, f->y);
        else blast(SPR_POP, 7, f->x, f->y);
        if (!g_gift.live && !(random16() & 3)) {
            g_gift.x = f->x;
            g_gift.y = f->y;
            g_gift.live = 1 + (g_weapon + 1) % WEAPONS;
        }
    }
    f->kind = K_NONE;
}

static foe_t *touched(int16_t x, int16_t y)
{
    foe_t *f = g_foes;
    uint8_t i;

    for (i = 0; i < FOES; i++, f++) {
        int16_t dx, dy;
        if (!f->kind) continue;
        dx = (x - f->x) >> 4;
        dy = (y - f->y) >> 4;
        if (dx < f->half_w && -dx < f->half_w &&
            dy < f->half_h && -dy < f->half_h) return f;
    }
    return 0;
}

static void step_shots(void)
{
    shot_t *s = g_shots;
    uint8_t i;

    for (i = 0; i < SHOTS; i++, s++) {
        foe_t *f;

        if (!s->kind) continue;
        if (s->kind == S_MISSILE) {
            /* Turn toward the nearest enemy ahead. */
            foe_t *t = 0, *e = g_foes;
            uint8_t k;
            int8_t turn = 0;
            for (k = 0; k < FOES; k++, e++) {
                if (e->kind && e->x < F(330) && (!t || e->x < t->x)) t = e;
            }
            if (t) {
                int32_t cross = (int32_t)SIN(s->angle + 64) * (s->y - t->y) -
                                (int32_t)SIN(s->angle) * (t->x - s->x);
                turn = cross > 0 ? 5 : -5;
            }
            s->angle += turn;
            s->vx = (SIN(s->angle + 64) * 3) >> 2;
            s->vy = -((SIN(s->angle) * 3) >> 2);
            if (!((g_time + i) & 15)) blast(SPR_POP + 4, 3, s->x, s->y);
        }
        s->x += s->vx;
        s->y += s->vy;
        if (s->kind == S_SKIP && s->vy > 0 && s->y > F(SURFACE)) {
            s->vy = -s->vy;                 /* the shot skips off the lake */
            blast(SPR_SPLASH, 4, s->x, F(SURFACE));
        }
        if (s->x > F(330) || s->x < F(-10) || s->y < F(-10) ||
            s->y > F(180)) {
            s->kind = S_NONE;
            continue;
        }
        f = touched(s->x, s->y);
        if (!f) continue;
        /* A beetle's shell stops half of a plain shot. A shot that skipped
         * off the lake hits its soft belly. */
        hurt(f, f->kind == K_BEETLE && s->kind == S_BOLT ? 1 : 3, s->x, s->y);
        s->kind = S_NONE;
    }
}

static void step_foes(void)
{
    foe_t *f = g_foes;
    uint8_t i, k;

    for (i = 0; i < FOES; i++, f++) {
        if (!f->kind) continue;
        f->age++;
        switch (f->kind) {
        case K_BEETLE:
            f->x -= 26;
            f->y = f->home + SIN(f->age * 2) * 2;
            break;
        case K_JELLY:
            f->x -= 13;
            f->y = f->home + SIN(f->age) * 3;
            break;
        case K_CRAB:
        case K_ANGLER:
            if (f->x > F(236)) f->x -= 14;
            f->y = f->home + (SIN(f->age) >> (f->kind == K_CRAB ? 3 : 0));
            break;
        }
        if (f->x < F(-24)) {
            f->kind = K_NONE;
            continue;
        }
        if ((f->age & (f->kind >= K_CRAB ? 31 : 127)) == 40 % 32) {
            for (k = 0; k < ORBS; k++) {
                orb_t *o = &g_orbs[k];
                if (o->live) continue;
                o->live = 1;
                o->x = f->x - F(f->half_w >> 1);
                o->y = f->y;
                o->vx = -34;
                o->vy = (g_y - f->y) >> 6;
                if (o->vy > 20) o->vy = 20;
                if (o->vy < -20) o->vy = -20;
                break;
            }
        }
    }
}

static void step_player(void)
{
    uint8_t up = (uint8_t)retro_key_down(KEY_UP);
    uint8_t down = (uint8_t)retro_key_down(KEY_DOWN);
    uint8_t left = (uint8_t)retro_key_down(KEY_LEFT);
    uint8_t right = (uint8_t)retro_key_down(KEY_RIGHT);
    uint8_t trigger = (uint8_t)retro_key_down(KEY_CTRL);
    int16_t old = g_y;

    if (up || down || left || right || trigger) g_manual = 700;
    if (g_reload) g_reload--;
    g_beam = 0;
    if (g_manual) {
        g_manual--;
        g_x += (right - left) * 34;
        g_y += (down - up) * 30;
    } else {
        int16_t aim = F(76) + SIN(g_time) * 4 + SIN(g_time * 3 >> 1) * 2;
        g_x = F(72) + SIN(g_time >> 1) * 3;
        g_y += (aim - g_y) >> 4;
        trigger = 1;
    }
    if (g_x < F(30)) g_x = F(30);
    if (g_x > F(280)) g_x = F(280);
    if (g_y < F(16)) g_y = F(16);
    if (g_y > F(156)) g_y = F(156);
    g_vy = g_y - old;
    if (trigger) fire();
}

static void step_game(void)
{
    static const uint16_t loop = 3000;
    uint16_t t = g_time % loop;
    uint8_t i;

    /* The script of the test scene. */
    if (t < 1000 && t % 200 < 90 && t % 30 == 20) {
        spawn(K_BEETLE, 340, 30 + (t / 200) * 17);      /* files of three */
    }
    if (t < 1000 && t % 170 == 130) spawn(K_JELLY, 336, 58 + (t / 7) % 40);
    if (t == 1150) spawn(K_CRAB, 400, 118);
    if (t == 2100) spawn(K_ANGLER, 400, 62);
    if (t % 520 == 519) g_weapon = (g_weapon + 1) % WEAPONS;

    step_player();
    step_shots();
    step_foes();
    if (g_beam) {
        foe_t *f = g_foes;
        for (i = 0; i < FOES; i++, f++) {
            int16_t dy = (f->y - g_y) >> 4;
            if (f->kind && f->x > g_x && dy < f->half_h && -dy < f->half_h &&
                !(g_time & 3)) hurt(f, 1, f->x - F(f->half_w), g_y);
        }
    }
    for (i = 0; i < ORBS; i++) {
        orb_t *o = &g_orbs[i];
        if (!o->live) continue;
        o->x += o->vx;
        o->y += o->vy;
        if (o->x < F(-8) || o->y > F(196) || o->y < 0) o->live = 0;
        if (o->x - g_x < F(18) && g_x - o->x < F(18) &&
            o->y - g_y < F(6) && g_y - o->y < F(6)) {
            o->live = 0;
            blast(SPR_POP, 7, g_x, g_y);
        }
    }
    if (g_gift.live) {
        g_gift.x -= 18;
        if (g_gift.x < F(-12)) g_gift.live = 0;
        if (g_gift.x - g_x < F(26) && g_x - g_gift.x < F(26) &&
            g_gift.y - g_y < F(18) && g_y - g_gift.y < F(18)) {
            g_weapon = g_gift.live - 1;
            g_gift.live = 0;
        }
    }
    for (i = 0; i < BLASTS; i++) {
        blast_t *b = &g_blasts[i];
        if (!b->live) continue;
        b->x -= 16;
        if ((++b->age >> 2) >= b->last) b->live = 0;
    }
}

static int16_t mirror_y(int16_t y)
{
    return 142 + ((SURFACE - y) * 5 >> 4);
}

static void draw_game(void)
{
    static const uint8_t capsule[WEAPONS] = { 0, 1, 2, 3 };
    uint16_t digits = (uint16_t)(g_score / 10);
    uint8_t i;

    g_ring.clip_top = WATER_TOP;
    g_ring.clip_bottom = GROUND_TOP;
    if (g_y < F(SURFACE)) {
        int16_t y = mirror_y(g_y >> 4);
        put(SPR_CRAFT_MIRROR, (g_x >> 4) + (SIN(g_time * 3) >> 6), y);
    }
    for (i = 0; i < FOES; i++) {
        const foe_t *f = &g_foes[i];
        if (f->kind == K_JELLY) {
            put(SPR_JELLY_MIRROR, f->x >> 4, mirror_y(f->y >> 4));
        }
    }
    g_ring.clip_top = 0;
    g_ring.clip_bottom = ROWS;
    for (i = 0; i < FOES; i++) {
        const foe_t *f = &g_foes[i];
        int16_t x = f->x >> 4, y = f->y >> 4;
        uint8_t third = (uint8_t)((g_time >> 2) + i) % 3;
        switch (f->kind) {
        case K_BEETLE: put(SPR_BEETLE + third, x, y); break;
        case K_JELLY:  put(SPR_JELLY + (((g_time >> 3) + i) % 3), x, y); break;
        case K_CRAB:   put(SPR_CRAB, x, y); break;
        case K_ANGLER: put(SPR_ANGLER, x, y); break;
        }
    }
    if (g_gift.live) {
        put(SPR_CAPSULE + capsule[g_gift.live - 1], g_gift.x >> 4,
            (g_gift.y >> 4) + (SIN(g_time * 2) >> 5));
    }
    put(SPR_FLAME + ((g_time >> 1) & 1), (g_x >> 4) - 18, (g_y >> 4) + 3);
    put(SPR_CRAFT + (g_vy < -8 ? 0 : g_vy > 8 ? 2 : 1), g_x >> 4, g_y >> 4);
    if (g_beam) {
        int16_t x;
        for (x = (g_x >> 4) + 28; x < 320; x += 32) {
            put(SPR_BEAM + ((g_time >> 1) & 1), x, (g_y >> 4) + 3);
        }
    }
    for (i = 0; i < SHOTS; i++) {
        const shot_t *s = &g_shots[i];
        int16_t x = s->x >> 4, y = s->y >> 4;
        if (s->kind == S_BOLT) put(SPR_BOLT, x, y);
        else if (s->kind == S_SKIP) {
            put(s->vy > 0 ? SPR_BOLT_DOWN : SPR_BOLT_UP, x, y);
        } else if (s->kind == S_MISSILE) {
            put(SPR_MISSILE + (uint8_t)(((uint8_t)(s->angle + 10) * 12) >> 8),
                x, y);
        }
    }
    for (i = 0; i < ORBS; i++) {
        if (g_orbs[i].live) put(SPR_ORB, g_orbs[i].x >> 4, g_orbs[i].y >> 4);
    }
    for (i = 0; i < BLASTS; i++) {
        const blast_t *b = &g_blasts[i];
        if (b->live) put(b->first + (b->age >> 2), b->x >> 4, b->y >> 4);
    }
    put(SPR_CAPSULE + capsule[g_weapon], 12, 188);
    for (i = 0; i < 5; i++, digits /= 10) {
        put(SPR_DIGIT + digits % 10, 304 - i * 8, 187);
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

static void run(uint8_t timing)
{
    uint32_t last = clock_read(), total = 0, longest = 0;
    uint16_t frames = 0;

    for (;;) {
        uint32_t work;
        uint16_t sky_x;

        retro_keyboard_update();
        if (retro_key_down(KEY_ESC)) break;
        if (retro_key_pressed(KEY_SPACE)) g_weapon = (g_weapon + 1) % WEAPONS;
        g_time++;
        g_travel += FRONT_SPEED;
        step_game();
        sky_x = (uint16_t)((g_travel >> SKY_SHIFT) % ART_WORLD_WIDTH);
        retro_ring_scroll(&g_ring, g_travel >> SKY_SHIFT);
        update_lake(sky_x);
        modex_draw_lines(g_lines, g_cells, ART_WATER_ROWS,
                         RETRO_RING_LINES(&g_ring, WATER_TOP),
                         RETRO_RING_STRIDE);
        update_floor();
        modex_draw_lines(g_lines + ART_WATER_ROWS, NULL, ART_GROUND_ROWS,
                         RETRO_RING_LINES(&g_ring, GROUND_TOP),
                         RETRO_RING_STRIDE);
        draw_game();
        retro_ring_draw(&g_ring);
        work = clock_read() - last;
        last = flip(last);
        total += work;
        if (work > longest) longest = work;
        if (++frames == 2400 && timing) break;
    }
    if (timing) {
        FILE *log = fopen("SKIP.LOG", "w");
        if (!log) return;
        fprintf(log, "%u frames, average %lu us, longest %lu us\n", frames,
                total / frames * 838 / 1000, longest * 838 / 1000);
        fclose(log);
    }
}

int main(int argc, char **argv)
{
    retro_modex_state_t state;
    retro_ring_source_t source;
    static uint8_t colors[96];
    uint16_t i, k;

    if (!retro_require_386()) return 1;
    printf("Skipstone: compiling %u sprites...\n", (unsigned)ART_SPRITE_COUNT);
    if (!load_sprites()) {
        printf("Not enough memory.\n");
        return 1;
    }
    for (i = 0; i < ART_SKY_ROWS; i++) {
        uint8_t half = ART_SKY_ROWS / 2;
        g_sky_rows[i] = i < half
            ? art_sky0 + (uint16_t)i * ART_WORLD_WIDTH
            : art_sky1 + (uint16_t)(i - half) * ART_WORLD_WIDTH;
    }
    init_lines();
    if (retro_modex_init_ex(ROWS, RETRO_RING_STRIDE, &state) != RETRO_MODEX_OK)
        return 1;
    for (i = 0; i < 8; i++) {
        for (k = 0; k < 96; k++) colors[k] = art_palette[i * 96 + k];
        retro_modex_palette_set_range((uint8_t)(i * 32), 32, colors);
    }
    source.rows = g_sky_rows;
    source.columns = ART_WORLD_WIDTH / 4;
    retro_ring_init(&g_ring, &source, ART_SKY_ROWS, ROWS, g_list, MAX_ITEMS);
    g_old_timer = _dos_getvect(0x08);
    _dos_setvect(0x08, timer_isr);
    clock_mode(0x34);
    retro_keyboard_init();
    run(argc > 1 && argv[1][0] == '/' && (argv[1][1] | 32) == 't');
    retro_keyboard_shutdown();
    _dos_setvect(0x08, g_old_timer);
    clock_mode(0x36);
    retro_modex_shutdown();
    retro_sprite_pool_free(&g_pool);
    return 0;
}
