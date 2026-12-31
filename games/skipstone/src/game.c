/* Skipstone: the player, the enemies, the weapons and the stage. */

#include <string.h>
#include <retro/keyboard.h>
#include "skip.h"

/*--- things in the air ----------------------------------------------------*/

#define G_POWER  GIFTS              /* label for a stronger weapon */

enum { S_NONE, S_BOLT, S_SKIP, S_MISSILE };
enum { K_NONE, K_BEETLE, K_JELLY, K_DRAGONFLY, K_LEAPER, K_MASK,
       K_TORTOISE, K_COBRA, K_LION,     /* on the ground */
       K_CRAB, K_ANGLER, KINDS };
#define ON_GROUND(kind) ((kind) >= K_TORTOISE && (kind) <= K_LION)
#define GROUND   180        /* the terrace, where feet stand */
#define WALK     26         /* its speed, less 1/2: see step_ground */
enum { B_STAY, B_DRIFT, B_FOLLOW };     /* how a blast moves */

#define SHOTS    11
#define FOES     8
#define MOST_FOES 4         /* at once: more do not fit in a frame */
#define ENTER_FRAMES 72     /* of a boss */
#define BOSS_SHOTS 7        /* a boss takes most of the frame time */
#define ORBS     6
#define BLASTS   8
#define STREAMS  4

#define MAX_LEVEL   3
#define MAX_SHIELD  3
#define SAFE_FRAMES 130

#define PUFFS    3          /* of smoke behind a missile */
typedef struct {
    int16_t x, y, vx, vy;
    uint8_t kind, angle;
    struct { int16_t x, y; } trail[PUFFS];  /* where a missile was, last first */
} shot_t;
typedef struct {
    int16_t x, y, home, vx, vy;
    uint16_t hp, age;
    uint8_t kind, half_w, half_h;
    uint8_t dying;                      /* frames left of a boss's end */
} foe_t;
typedef struct { int16_t x, y, vx, vy; uint8_t live; } orb_t;  /* see FALLS */
#define FALLS 2             /* a live orb with weight */
typedef struct {
    int16_t x, y;
    uint8_t live, age, first, last, slow, move;
} blast_t;
typedef struct { uint8_t kind, left, gap, wait, y; } stream_t;

static shot_t g_shots[SHOTS];
static foe_t g_foes[FOES];
static orb_t g_orbs[ORBS];
static blast_t g_blasts[BLASTS];
static stream_t g_streams[STREAMS];
static orb_t g_gift;                    /* live is the kind plus one */
static struct { int16_t x, y; uint8_t name, left; } g_label;

static uint8_t g_weapon, g_level, g_shield, g_pods, g_lives, g_safe;
static uint8_t g_beam, g_reload, g_volley, g_next_gift, g_kills;
static uint8_t g_glow;                  /* frames that the whole shield shows */
static int16_t g_x, g_y;
static uint8_t g_bank, g_jet;           /* 0 to LEAN: climbs to dives, slow to fast */
static uint8_t g_burst;                 /* frames left of a pick-up's burst */
static uint8_t g_kick;                  /* frames left of the gun's recoil */
#define LEAN 16
#define LEFT 36                         /* room for the jet, not clipped */
#define KICK 6
static uint32_t g_score;

enum { BY_KEYS, BY_DEMO, BY_SCRIPT };   /* who steers */
static uint8_t g_pilot;
struct script g_script;

/*--- the stage ------------------------------------------------------------*/

enum { P_FLY, P_BOSS, P_CLEAR, P_OVER, P_FRONT };

static uint8_t g_part;
static uint16_t g_clock;                /* stands still during a boss */
static uint16_t g_part_time;
static uint8_t g_wave_at;
static foe_t *g_boss;

#define WARNING_FRAMES 170

/* When, what, how many, frames between them, height (or place of a leap). */
static const struct { uint16_t at; uint8_t kind, count, gap, y; } waves[] = {
    {   160, K_BEETLE,    3, 30,  50 }, {   420, K_BEETLE,    3, 30,  96 },
    {   640, K_JELLY,     2, 90,  70 }, {   860, K_DRAGONFLY, 3, 24,  40 },
    {   980, K_TORTOISE,  1,  1,   0 }, {  1080, K_BEETLE,    4, 28,  74 },
    {  1300, K_LEAPER,    3, 40, 230 }, {  1420, K_COBRA,     2, 90,   0 },
    {  1520, K_JELLY,     3, 70,  50 }, {  1640, K_DRAGONFLY, 3, 24,  90 },
    {  1760, K_TORTOISE,  2, 80,   0 }, {  1900, K_MASK,      1,  1,  60 },
    {  2040, K_LION,      2, 50,   0 }, {  2140, K_BEETLE,    4, 26, 104 },
    {  2380, K_LEAPER,    4, 34, 200 }, {  2460, K_COBRA,     2, 70,   0 },
    {  2560, K_DRAGONFLY, 4, 22,  60 }, {  2700, K_LION,      2, 44,   0 },
    {  2800, K_MASK,      2, 60,  44 }, {  3000, K_TORTOISE,  2, 70,   0 },
    {  3120, K_JELLY,     3, 60,  80 }, {  3300, K_BEETLE,    5, 26,  46 },
    {  3420, K_COBRA,     3, 60,   0 }, {  3560, K_LEAPER,    5, 30, 240 },
    {  3680, K_LION,      3, 40,   0 }, {  3780, K_DRAGONFLY, 5, 20,  84 },
    {  3940, K_TORTOISE,  2, 60,   0 }, {  4040, K_MASK,      2, 80,  76 },
    {  4240, K_BEETLE,    3, 24, 110 }, {  4340, K_LION,      2, 50,   0 },
    {  4460, K_JELLY,     3, 50,  56 }, {  4580, K_COBRA,     2, 60,   0 },
    {  4700, K_DRAGONFLY, 4, 20,  46 }, {  5100, K_CRAB,      1,  1, 104 },
    {  5320, K_DRAGONFLY, 4, 22,  70 }, {  5440, K_TORTOISE,  2, 70,   0 },
    {  5540, K_LEAPER,    5, 26, 220 }, {  5660, K_LION,      3, 40,   0 },
    {  5760, K_BEETLE,    5, 24,  60 }, {  5900, K_COBRA,     3, 60,   0 },
    {  6000, K_MASK,      2, 50,  52 }, {  6260, K_JELLY,     4, 50,  66 },
    {  6380, K_LION,      3, 36,   0 }, {  6480, K_DRAGONFLY, 5, 18, 100 },
    {  6620, K_TORTOISE,  3, 60,   0 }, {  6740, K_LEAPER,    6, 24, 250 },
    {  6960, K_BEETLE,    5, 22,  90 }, {  7080, K_COBRA,     3, 50,   0 },
    {  7200, K_MASK,      3, 60,  40 }, {  7340, K_LION,      3, 36,   0 },
    {  7540, K_DRAGONFLY, 5, 18,  50 }, {  7680, K_TORTOISE,  2, 60,   0 },
    {  7780, K_JELLY,     4, 44,  90 }, {  8000, K_BEETLE,    6, 22,  56 },
    {  8120, K_COBRA,     3, 50,   0 }, {  8260, K_LEAPER,    6, 22, 230 },
    {  8380, K_LION,      4, 34,   0 }, {  8500, K_MASK,      2, 40,  80 },
    {  8640, K_TORTOISE,  2, 60,   0 }, {  8760, K_DRAGONFLY, 6, 16,  70 },
    {  9020, K_BEETLE,    6, 20, 106 }, {  9160, K_COBRA,     3, 46,   0 },
    {  9280, K_JELLY,     5, 40,  60 }, {  9400, K_LION,      4, 30,   0 },
    {  9500, K_MASK,      3, 50,  50 }, {  9660, K_TORTOISE,  3, 56,   0 },
    {  9800, K_LEAPER,    7, 20, 220 }, {  9920, K_LION,      3, 34,   0 },
    { 10040, K_DRAGONFLY, 7, 16,  44 }, { 10180, K_COBRA,     3, 46,   0 },
    { 10300, K_BEETLE,    6, 20,  80 }, { 10800, K_ANGLER,    1,  1,  66 }
};
#define WAVES (sizeof(waves) / sizeof(waves[0]))

/* The light: evening, afterglow, night, dawn. */
static uint8_t time_of_day(void)
{
    if (g_clock < 2400) return 0;
    if (g_clock < 4400) return 1;
    return g_clock < 8400 ? 2 : 3;
}

uint16_t game_scene(void)
{
    return g_clock;
}

uint8_t game_boss(void)
{
    return g_boss != 0;
}

static uint16_t g_seed = 0xACE1;

static uint16_t random16(void)
{
    g_seed ^= g_seed << 7;
    g_seed ^= g_seed >> 9;
    g_seed ^= g_seed << 8;
    return g_seed;
}

/* Signed distance checks in pixels. */
static uint8_t within(int16_t a, int16_t b, uint8_t pixels)
{
    int16_t d = (a - b) >> 4;
    return d < (int16_t)pixels && -d < (int16_t)pixels;
}

static blast_t *blast(uint8_t first, uint8_t last, uint8_t slow, uint8_t move,
                      int16_t x, int16_t y)
{
    blast_t *b = g_blasts, *oldest = g_blasts;
    uint8_t i;

    for (i = 0; i < BLASTS && b->live; i++, b++) {
        if (b->age > oldest->age) oldest = b;
    }
    if (i == BLASTS) b = oldest;
    b->live = 1;
    b->age = 0;
    b->first = first;
    b->last = last;
    b->slow = slow;
    b->move = move;
    b->x = x;
    b->y = y;
    return b;
}

#define BIG_BLAST(x, y)   blast(SPR_BOOM, 9, 2, B_DRIFT, x, y)
#define SMALL_BLAST(x, y) blast(SPR_POP, 7, 2, B_DRIFT, x, y)
#define SPARK(x, y)       blast(SPR_POP, 2, 1, B_STAY, x, y)

static void splash(int16_t x)
{
    blast(SPR_SPLASH, 4, 2, B_DRIFT, x, F(SURFACE));
}

static void label(uint8_t name, int16_t x, int16_t y)
{
    g_label.name = name;
    g_label.left = 70;
    g_label.x = x;
    g_label.y = y;
}

/*--- weapons --------------------------------------------------------------*/

static void shoot(uint8_t kind, int16_t x, int16_t y, int16_t vx, int16_t vy)
{
    shot_t *s = g_shots;
    uint8_t i, most = g_boss ? BOSS_SHOTS : SHOTS;

    for (i = 0; i < most; i++, s++) {
        if (s->kind) continue;
        s->kind = kind;
        s->x = x;
        s->y = y;
        s->vx = vx;
        s->vy = vy;
        s->angle = vy < 0 ? 24 : 232;   /* 1/256 turns, up is + */
        s->trail[0].x = s->trail[1].x = s->trail[2].x = 0;      /* no smoke */
        return;
    }
}

static void pod_place(uint8_t pod, int16_t *x, int16_t *y)
{
    uint8_t angle = (uint8_t)(g_time * 2 + (pod << 7));

    *x = g_x + SIN(angle + 64) * 3 - F(2);
    *y = g_y + SIN(angle) * 5 / 2;
    if (*y < F(13)) *y = F(13);         /* clipped drawing takes longer */
}

static void fire(void)
{
    int16_t x = g_x + F(20), y = g_y + F(4);
    uint8_t i;

    if (g_weapon == G_LANCE) {
        g_beam = 1;
        if (!(g_time & 7)) effect(FX_LANCE);
        /* Beside the beam and a boss there is no time for more shots. */
        if (g_pods && !g_boss && !(g_time % 20)) {
            for (i = 0; i < g_pods; i++) {
                pod_place(i, &x, &y);
                shoot(S_BOLT, x, y, 112, 0);
            }
        }
        return;
    }
    if (g_reload) return;
    g_volley++;
    g_kick = KICK;
    shoot(S_BOLT, x, y, 112, 0);
    switch (g_weapon) {
    case G_HOMING:
        g_reload = g_level == 3 ? 12 : 16;
        shoot(S_MISSILE, g_x, g_y + F(5), 40, g_volley & 1 ? 24 : -24);
        if (g_level > 1) {
            shoot(S_MISSILE, g_x, g_y - F(5), 40, g_volley & 1 ? -24 : 24);
        }
        effect(FX_MISSILE);
        break;
    case G_FAN:
        g_reload = 10;
        shoot(S_SKIP, x, y, 96, -48);
        shoot(S_SKIP, x, y, 96, 48);
        if (g_level > 1) shoot(S_SKIP, x, y, 108, g_volley & 1 ? 24 : -24);
        if (g_level > 2) shoot(S_BOLT, x - F(4), y - F(7), 112, 0);
        effect(FX_SHOT);
        break;
    default:
        g_reload = 9;
        if (g_level > 1 || (g_volley & 1)) shoot(S_SKIP, x, y, 96, 48);
        if (g_level > 2) shoot(S_SKIP, x - F(8), y, 80, 64);
        effect(FX_SHOT);
    }
    if (g_volley & 1) {
        for (i = 0; i < g_pods; i++) {
            pod_place(i, &x, &y);
            shoot(S_BOLT, x, y, 112, 0);
        }
    }
}

/*--- enemies --------------------------------------------------------------*/

static foe_t *spawn(uint8_t kind, uint8_t place)
{
    static const uint16_t hp[KINDS] = { 0, 4, 6, 2, 3, 14, 14, 9, 8, 420, 560 };
    static const uint8_t half_w[KINDS] = {
        0, 17, 12, 20, 18, 14, 18, 11, 18, 48, 46
    };
    static const uint8_t half_h[KINDS] = {
        0, 13, 17, 9, 9, 17, 15, 17, 14, 40, 32
    };
    foe_t *f = g_foes;
    uint8_t i;

    for (i = 0; i < FOES; i++, f++) {
        if (f->kind) continue;
        memset(f, 0, sizeof(*f));
        f->kind = kind;
        f->x = F(346);
        f->y = f->home = F(place);
        f->hp = hp[kind];
        f->half_w = half_w[kind];
        f->half_h = half_h[kind];
        if (kind >= K_CRAB) {
            f->x = F(246);
            f->vx = ENTER_FRAMES;
            g_boss = f;
        } else if (ON_GROUND(kind)) {
            f->y = f->home = F(GROUND - half_h[kind]);
        } else if (kind == K_DRAGONFLY) {
            f->vx = -52;
        } else if (kind == K_LEAPER) {
            f->x = F(place) + (random16() & 0x3FF);
            f->y = F(SURFACE + 4);
            f->vx = -22;
            f->vy = -74 - (random16() & 15);
            splash(f->x);
            effect(FX_SPLASH);
        }
        return f;
    }
    return 0;
}

static orb_t *orb(int16_t x, int16_t y, int16_t vx, int16_t vy)
{
    orb_t *o = g_orbs;
    uint8_t k;

    for (k = 0; k < ORBS; k++, o++) {
        if (o->live) continue;
        o->live = 1;
        o->x = x;
        o->y = y;
        o->vx = vx;
        o->vy = vy;
        return o;
    }
    return 0;
}

static void orb_at_player(int16_t x, int16_t y)
{
    int16_t vy = (g_y - y) >> 6;

    if (vy > 22) vy = 22;
    if (vy < -22) vy = -22;
    orb(x, y, g_x < x ? -34 : 34, vy);
}

static void drop_gift(int16_t x, int16_t y)
{
    static const uint8_t order[] = {
        G_FAN, G_POD, G_SKIP, G_SHIELD, G_HOMING, G_HOMING, G_POD, G_LANCE,
        G_SHIELD, G_LANCE, G_FAN, G_SHIELD
    };

    if (g_gift.live) return;
    g_gift.live = 1 + order[g_next_gift];
    if (++g_next_gift == sizeof(order)) g_next_gift = 0;
    g_gift.x = x;
    g_gift.y = y < F(24) ? F(24) : y > F(136) ? F(136) : y;
}

static void hurt(foe_t *f, uint8_t amount, int16_t x, int16_t y)
{
    if (f->dying) return;
    if (f->hp > amount) {
        f->hp -= amount;
        SPARK(x, y);
        effect(FX_HIT);
        return;
    }
    if (f->kind >= K_CRAB) {
        f->hp = 0;
        f->dying = 150;
        g_score += 5000;
        memset(g_orbs, 0, sizeof(g_orbs));
        return;
    }
    g_score += f->kind == K_MASK ? 400 : ON_GROUND(f->kind) ? 250 : 150;
    if (f->kind == K_DRAGONFLY || f->kind == K_LEAPER) {
        SMALL_BLAST(f->x, f->y);
    } else {
        BIG_BLAST(f->x, f->y);
    }
    effect(FX_BOOM);
    if (++g_kills >= 6) {
        g_kills = 0;
        drop_gift(f->x, f->y);
    }
    f->kind = K_NONE;
}

static foe_t *touched(int16_t x, int16_t y)
{
    foe_t *f = g_foes;
    uint8_t i;

    for (i = 0; i < FOES; i++, f++) {
        if (f->kind && !f->dying && within(x, f->x, f->half_w) &&
            within(y, f->y, f->half_h)) return f;
    }
    return 0;
}

/* The picture of a boss that is open for an attack: 0 closed, 2 open. */
static uint8_t boss_pose(const foe_t *f)
{
    uint8_t t = (uint8_t)(f->age % 160);

    if (f->dying) return 2;
    if (t < 70) return 0;
    return t < 84 || t > 146 ? 1 : 2;
}

static void step_boss(foe_t *f)
{
    uint8_t t = (uint8_t)(f->age % 160);

    if (f->dying) {
        f->x -= 4;
        if (f->kind == K_CRAB) f->y += 2;
        if (f->dying % 9 == 0) {
            SMALL_BLAST(f->x + F((int16_t)(random16() & 63) - 32),
                        f->y + F((int16_t)(random16() & 47) - 24));
            effect(f->dying % 27 ? FX_BOOM : FX_BLAST);
        }
        if (--f->dying == 0) {
            BIG_BLAST(f->x - F(26), f->y);
            BIG_BLAST(f->x + F(24), f->y - F(16));
            BIG_BLAST(f->x + F(6), f->y + F(20));
            effect(FX_BLAST);
            f->kind = K_NONE;
            g_boss = 0;
        }
        return;
    }
    if (f->vx) {
        f->vx--;
        f->age = 0;
        if (f->vx % 9 == 4) {
            int16_t x = f->x + F(f->vx * 2 - ENTER_FRAMES);
            SMALL_BLAST(x, f->y + F((int16_t)(random16() & 31) - 16));
            if (f->kind == K_CRAB) splash(x);
            effect(f->vx % 2 ? FX_MISSILE : FX_SPLASH);
        }
        if (!f->vx) effect(FX_ROAR);
        return;
    }
    f->y = f->home + (SIN(f->age) >> 1) * (f->kind == K_CRAB ? 0 : 6);
    if (f->kind == K_CRAB) f->x = F(230) + SIN((f->age >> 1) + 64) * 2;
    if (t == 84) effect(FX_ROAR);
    if (f->kind == K_CRAB) {
        /* The claw throws fans, then single aimed shots. */
        if (t == 96 || t == 120) {
            int8_t v;
            for (v = -2; v <= 1; v++) {
                orb(f->x - F(42), f->y - F(10), -30, v * 11 - 4);
            }
        }
        if (t == 30 || t == 50) orb_at_player(f->x - F(30), f->y);
    } else {
        if (t >= 90 && t <= 140 && t % 16 == 10) {
            orb_at_player(f->x - F(34), f->y + F(10));
            orb(f->x - F(34), f->y + F(10), -38, SIN(f->age * 5) >> 3);
        }
        if (t == 24 || t == 48) orb_at_player(f->x - F(34), f->y + F(10));
    }
}

/* A cobra's picture: it waits under its slab, comes out, spits and goes. */
static uint8_t cobra_pose(const foe_t *f)
{
    uint16_t age = f->age;

    if (age < 50 || age >= 210) return 0;
    if (age < 58 || age >= 202) return 1;
    return age % 40 < 14 && age > 75 ? 3 : 2;
}

/* The terrace moves 25 1/2 sixteenths of a pixel per frame at the feet, and
 * so do those who stand on it. */
static void step_ground(foe_t *f)
{
    orb_t *o;

    f->x -= WALK - (f->age & 1);
    switch (f->kind) {
    case K_TORTOISE:                    /* walks, stops and fires its mortar */
        if (f->age % 120 < 70) {
            f->x -= 6;
        } else if (f->age % 120 == 88 && f->x < F(312) && f->x > g_x) {
            o = orb(f->x - F(6), f->y - F(14), (g_x - f->x) >> 6, -58);
            if (o) o->live = FALLS;
            SPARK(f->x - F(6), f->y - F(16));
            effect(FX_MISSILE);
        }
        break;
    case K_COBRA:
        if (f->age > 75 && f->age < 200 && f->age % 40 == 4) {
            int16_t vy = (g_y - f->y) >> 5;
            if (vy < -40) vy = -40;
            orb(f->x - F(8), f->y - F(9), g_x < f->x ? -30 : 30, vy);
        }
        break;
    case K_LION:                        /* pounces when it is close enough */
        if (f->y < f->home || f->vy) {
            f->x -= 26;
            f->y += f->vy;
            f->vy += 3;
            if (f->y >= f->home) {
                f->y = f->home;
                f->vy = 0;
                f->vx = 1;              /* only once */
            }
        } else {
            f->x -= 24;
            if (!f->vx && f->x < g_x + F(104)) f->vy = -72;
        }
        break;
    }
}

static void step_foes(void)
{
    foe_t *f = g_foes;
    uint8_t i;

    for (i = 0; i < FOES; i++, f++) {
        if (!f->kind) continue;
        f->age++;
        switch (f->kind) {
        case K_BEETLE:
            f->x -= 26;
            f->y = f->home + SIN(f->age * 2) * 2;
            if (f->age == 60) orb_at_player(f->x, f->y);
            break;
        case K_JELLY:
            f->x -= 13;
            f->y = f->home + SIN(f->age) * 3;
            if (f->age % 110 == 70) orb_at_player(f->x, f->y);
            break;
        case K_DRAGONFLY:               /* dashes in, turns and climbs */
            f->x += f->vx;
            if (f->age > 44 && f->vx < 40) f->vx += 2;
            if (f->age > 44) f->vy += f->home < F(72) ? 1 : -1;
            f->y += f->vy >> 1;
            if (f->age == 58) orb_at_player(f->x, f->y);
            break;
        case K_LEAPER:
            f->x += f->vx;
            f->y += f->vy;
            if (f->age & 1) f->vy += 3;
            if (f->vy > 0 && f->y > F(SURFACE + 4)) {
                splash(f->x);
                effect(FX_SPLASH);
                f->kind = K_NONE;
            }
            break;
        case K_MASK:
            if (f->age < 90) f->x -= 20;
            else if (f->age > 420) f->x -= 24;
            f->y = f->home + SIN(f->age * 2);
            if (f->age > 90 && f->age < 420 && f->age % 90 == 30) {
                orb(f->x, f->y + F(8), -32, -10);
                orb_at_player(f->x, f->y + F(8));
                orb(f->x, f->y + F(8), -32, 10);
            }
            break;
        case K_TORTOISE:
        case K_COBRA:
        case K_LION:
            step_ground(f);
            break;
        default:
            step_boss(f);
        }
        if (f->x < F(-30) || (f->x > F(360) && f->vx > 0) || f->y < F(-30)) {
            f->kind = K_NONE;
        }
    }
}

/* Turns a missile toward the nearest enemy ahead. */
static void steer(shot_t *s)
{
    const foe_t *t = 0, *e = g_foes;
    uint8_t k;

    for (k = 0; k < FOES; k++, e++) {
        if (e->kind && !e->dying && e->x < F(330) && (!t || e->x < t->x)) t = e;
    }
    if (t) {
        int32_t cross = (int32_t)SIN(s->angle + 64) * (s->y - t->y) -
                        (int32_t)SIN(s->angle) * (t->x - s->x);
        s->angle += cross > 0 ? 5 : -5;
    }
    s->vx = (SIN(s->angle + 64) * 3) >> 2;
    s->vy = -((SIN(s->angle) * 3) >> 2);
}

/* A shot that comes down does not skip off the lake if it can reach somebody
 * on the terrace. */
static uint8_t ground_ahead(const shot_t *s)
{
    const foe_t *f = g_foes;
    uint8_t i;

    for (i = 0; i < FOES; i++, f++) {
        if (ON_GROUND(f->kind) && f->x > s->x && f->x < s->x + F(66)) return 1;
    }
    return 0;
}

static void step_shots(void)
{
    shot_t *s = g_shots;
    uint8_t i;

    for (i = 0; i < SHOTS; i++, s++) {
        foe_t *f;
        uint8_t power;

        if (!s->kind) continue;
        if (s->kind == S_MISSILE) {
            s->trail[2] = s->trail[1];
            s->trail[1] = s->trail[0];
            s->trail[0].x = s->x - s->vx;       /* behind its fins */
            s->trail[0].y = s->y - s->vy;
            steer(s);
        }
        s->x += s->vx;
        s->y += s->vy;
        if (s->kind == S_SKIP && s->vy > 0 && s->y > F(SURFACE) &&
            !ground_ahead(s)) {
            s->vy = -s->vy;                 /* the shot skips off the lake */
            splash(s->x);
            effect(FX_SKIP);
        }
        /* Gone when they touch the border: clipped drawing takes longer. */
        if (s->x > F(309) || s->x < F(9) || s->y < F(9) ||
            s->y > F(GROUND)) {
            if (s->y > F(GROUND)) SPARK(s->x, F(GROUND - 2));
            s->kind = S_NONE;
            continue;
        }
        if ((g_time ^ i) & 1) continue;     /* they move 7 pixels per frame */
        f = touched(s->x, s->y);
        if (!f) continue;
        /* A beetle's shell stops half of a plain shot. A shot that skipped
         * off the lake hits its soft belly. A boss is weak while it opens. */
        power = s->kind == S_MISSILE ? 4 : 3;
        if (f->kind == K_BEETLE || f->kind == K_TORTOISE) {
            power = s->kind == S_BOLT ? 1 : 4;
        }
        else if (f->kind >= K_CRAB && boss_pose(f) == 2) power += 2;
        hurt(f, power, s->x, s->y);
        s->kind = S_NONE;
    }
}

static void step_beam(void)
{
    foe_t *f = g_foes;
    uint8_t i;

    if (!g_beam || (g_time & 3)) return;
    for (i = 0; i < FOES; i++, f++) {
        if (f->kind && f->x > g_x && within(f->y, g_y + F(4), f->half_h)) {
            hurt(f, g_level, f->x - F(f->half_w >> 1), g_y + F(4));
        }
    }
}

/*--- player ---------------------------------------------------------------*/

static void take_gift(void)
{
    uint8_t kind = g_gift.live - 1;
    uint8_t name = kind;

    g_gift.live = 0;
    effect(FX_PICKUP);
    blast(SPR_BURST, 6, 2, B_FOLLOW, g_x, g_y);
    g_burst = 24;
    g_score += 500;
    if (kind == G_SHIELD) {
        g_shield = MAX_SHIELD;
        g_glow = 50;
    } else if (kind == G_POD) {
        if (g_pods < 2) g_pods++;
    } else if (kind == g_weapon) {
        if (g_level < MAX_LEVEL) g_level++;
        name = G_POWER;
    } else {
        g_weapon = kind;
    }
    label(name, g_x, g_y - F(24));
}

static void hit_player(void)
{
    if (g_safe || g_part >= P_CLEAR) return;
    if (g_shield) {
        g_shield--;
        g_safe = g_glow = 30;
        effect(FX_SHIELD);
        return;
    }
    BIG_BLAST(g_x, g_y);
    effect(FX_BLAST);
    g_safe = SAFE_FRAMES;
    if (g_pilot != BY_KEYS) return;
    if (g_level > 1) g_level--;
    if (g_pods) g_pods--;
    if (g_lives) {
        g_lives--;
        g_x = F(-30);                   /* the next craft flies in */
        g_y = F(80);
        return;
    }
    g_part = P_OVER;
    g_part_time = 0;
    music(TUNE_LOSE);
}

/* The demo: go for gifts, line up with enemies, step aside for shots. */
static int16_t demo_steer(void)
{
    int16_t aim = F(76) + SIN(g_time) * 3;
    const foe_t *f = g_foes, *best = 0;
    const orb_t *o = g_orbs;
    int16_t step;
    uint8_t i;

    for (i = 0; i < FOES; i++, f++) {
        if (f->kind && f->x > g_x + F(50) &&
            (!best || f->x < best->x)) best = f;
    }
    if (best) aim = best->y - F(4);
    if (best && ON_GROUND(best->kind)) {
        aim = g_weapon == G_LANCE ? F(150) : F(104);    /* shots come down */
    }
    if (g_boss) aim = g_boss->y + SIN(g_time * 2) * 3 - F(8);
    if (g_gift.live) aim = g_gift.y;
    for (i = 0; i < ORBS; i++, o++) {
        if (o->live && o->x > g_x - F(10) && o->x < g_x + F(80) &&
            within(o->y, g_y, 15)) {
            aim = o->y > g_y ? g_y - F(30) : g_y + F(30);
        }
    }
    step = (aim - g_y) >> 3;
    if (step > 26) step = 26;
    if (step < -26) step = -26;
    return step;
}

/* Moves a lean one step to where the speed wants it, so that the ship rolls
 * through all its pictures. */
static uint8_t lean(uint8_t now, int16_t speed)
{
    uint8_t goal = speed < -8 ? 0 : speed > 8 ? LEAN : LEAN / 2;
    return now < goal ? now + 1 : now > goal ? now - 1 : now;
}

static void step_player(void)
{
    uint8_t up = (uint8_t)retro_key_down(KEY_UP);
    uint8_t down = (uint8_t)retro_key_down(KEY_DOWN);
    uint8_t left = (uint8_t)retro_key_down(KEY_LEFT);
    uint8_t right = (uint8_t)retro_key_down(KEY_RIGHT);
    uint8_t trigger = (uint8_t)(retro_key_down(KEY_Z) ||
                                retro_key_down(KEY_CTRL));
    int16_t old_x = g_x, old_y = g_y;

    if (g_reload) g_reload--;
    if (g_kick) g_kick--;
    if (g_safe) g_safe--;
    if (g_burst) g_burst--;
    else if (g_glow) g_glow--;
    g_beam = 0;
    if (g_pilot == BY_SCRIPT) {
        int16_t x = (g_script.x - g_x) >> 3, y = (g_script.y - g_y) >> 3;
        g_x += x > 40 ? 40 : x < -34 ? -34 : x;
        g_y += y > 30 ? 30 : y < -30 ? -30 : y;
        trigger = g_script.fire;
    } else if (g_pilot == BY_DEMO) {
        int16_t x = F(76) + SIN(g_time >> 1) * 3;
        g_y += demo_steer();
        g_x += g_x < x - 20 ? 20 : x - g_x;
        trigger = 1;
    } else if (g_x < F(LEFT)) {
        g_x += 30;
    } else {
        g_x += (right - left) * 34;
        g_y += (down - up) * 30;
        if (g_x < F(LEFT)) g_x = F(LEFT);
        if (retro_key_pressed(KEY_X) || retro_key_pressed(KEY_SPACE)) {
            g_weapon = (g_weapon + 1) % WEAPONS;
            label(g_weapon, g_x, g_y - F(24));
        }
    }
    if (g_x > F(280) && g_pilot != BY_SCRIPT) g_x = F(280);
    if (g_y < F(28)) g_y = F(28);       /* so that nothing is clipped */
    if (g_y > F(154)) g_y = F(154);
    g_bank = lean(g_bank, g_y - old_y);
    g_jet = lean(g_jet, g_x - old_x);
    if (trigger && g_x >= F(LEFT)) fire();  /* not while it flies in */
}

static void step_dangers(void)
{
    orb_t *o = g_orbs;
    foe_t *f;
    uint8_t i, k;
    int16_t px, py;

    for (i = 0; i < ORBS; i++, o++) {
        if (!o->live) continue;
        o->x += o->vx;
        o->y += o->vy;
        if (o->live == FALLS && g_time & 1) o->vy += 3;
        if (o->x < F(4) || o->x > F(312) || o->y > F(182) || o->y < F(4)) {
            o->live = 0;
            continue;
        }
        for (k = 0; k < g_pods; k++) {      /* pods stop shots */
            pod_place(k, &px, &py);
            if (within(o->x, px, 10) && within(o->y, py, 10)) {
                o->live = 0;
                SPARK(px, py);
            }
        }
        if (o->live && within(o->x, g_x, 13) && within(o->y, g_y, 5)) {
            o->live = 0;
            hit_player();
        }
    }
    f = touched(g_x + F(8), g_y);
    if (!f) f = touched(g_x - F(9), g_y);
    if (f && !g_safe) {
        hit_player();
        if (f->kind < K_CRAB) hurt(f, 4, f->x, f->y);
    }
}

/*--- course of the stage --------------------------------------------------*/

static void clear_sky(void)
{
    memset(g_shots, 0, sizeof(g_shots));
    memset(g_foes, 0, sizeof(g_foes));
    memset(g_orbs, 0, sizeof(g_orbs));
    memset(g_streams, 0, sizeof(g_streams));
    g_gift.live = 0;
    g_label.left = 0;
    g_boss = 0;
    g_part_time = 0;
    g_kills = 0;
    g_next_gift = 0;
    g_score = 0;
    g_x = F(-30);
    g_y = F(76);
    g_bank = g_jet = LEAN / 2;
    g_kick = 0;
}

void game_start(uint8_t demo, uint16_t clock)
{
    clear_sky();
    g_pilot = demo ? BY_DEMO : BY_KEYS;
    g_clock = clock;
    g_part = P_FLY;
    for (g_wave_at = 0; g_wave_at < WAVES && waves[g_wave_at].at < clock;
         g_wave_at++) {}
    g_weapon = clock ? (clock >> 9) & 3 : G_SKIP;
    g_level = clock ? 2 : 1;
    g_pods = clock ? 2 : 0;
    g_shield = clock ? MAX_SHIELD : 0;
    g_lives = 2;
    g_safe = SAFE_FRAMES;
    blackout(time_of_day(), 0);
    music(TUNE_STAGE);
}

void game_front(uint8_t ship)
{
    clear_sky();
    if (!ship) g_x = F(380);
    g_pilot = BY_SCRIPT;
    g_part = P_FRONT;
    g_weapon = G_SKIP;
    g_level = 2;
    g_pods = g_shield = g_safe = 0;
}

void game_weapon(uint8_t weapon)
{
    g_weapon = weapon;
    label(weapon, g_x, g_y - F(24));
}

void game_enemy(uint8_t kind, uint8_t y)
{
    spawn(kind, y);
}

void game_gift(uint8_t kind, int16_t x, int16_t y)
{
    g_gift.live = 1 + kind;
    g_gift.x = x;
    g_gift.y = y;
}

int16_t game_gift_y(int16_t otherwise)
{
    return g_gift.live ? g_gift.y : otherwise;
}

static void step_waves(void)
{
    stream_t *s = g_streams;
    uint8_t i, live = 0;

    if (g_wave_at < WAVES && g_clock >= waves[g_wave_at].at) {
        uint8_t kind = waves[g_wave_at].kind;
        if (kind >= K_CRAB) {
            g_part = P_BOSS;
            g_part_time = 0;
            music(TUNE_BOSS);
        }
        for (i = 0; i < STREAMS && s->left; i++) s++;
        if (i < STREAMS) {
            s->kind = kind;
            s->left = waves[g_wave_at].count;
            s->gap = waves[g_wave_at].gap;
            s->wait = kind >= K_CRAB ? WARNING_FRAMES : 1;
            s->y = waves[g_wave_at].y;
        }
        g_wave_at++;
    }
    /* They come over the border one after the other, and not while somebody
     * leaves: clipped drawing takes longer. */
    for (i = 0; i < FOES; i++) {
        if (!g_foes[i].kind) continue;
        live += g_foes[i].x > F(304) || g_foes[i].x < F(28) ? MOST_FOES : 1;
    }
    s = g_streams;
    for (i = 0; i < STREAMS; i++, s++) {
        if (!s->left || --s->wait) continue;
        if (s->kind < K_CRAB && (g_full || live >= MOST_FOES)) {
            s->wait = 1;                /* until there is room */
            continue;
        }
        /* Masks stay for a while, so each has its own height. */
        spawn(s->kind, s->kind == K_MASK ? s->y + s->left * 30 - 30 : s->y);
        live = MOST_FOES;
        s->wait = s->gap;
        s->left--;
    }
}

static void step_stage(void)
{
    g_part_time++;
    switch (g_part) {
    case P_FLY:
        g_clock++;
        if (g_clock == 4400 || g_clock == 2400 || g_clock == 8400) {
            set_time_of_day(time_of_day());
        }
        step_waves();
        break;
    case P_BOSS:
        if (g_part_time < WARNING_FRAMES && g_part_time % 45 == 1) {
            effect(FX_SIREN);
        }
        step_waves();
        if (g_part_time > WARNING_FRAMES && !g_boss) {
            g_part_time = 0;
            if (g_wave_at < WAVES) {
                g_part = P_FLY;
                g_clock++;
                drop_gift(F(300), F(80));
                music(TUNE_STAGE + 8);
            } else {
                g_part = P_CLEAR;
                memset(g_orbs, 0, sizeof(g_orbs));
                music(TUNE_WIN);
            }
        }
        break;
    case P_CLEAR:
    case P_OVER:
        if (g_part_time > 560 || (g_part_time > 120 && g_pilot == BY_KEYS &&
                                  retro_key_pressed(KEY_Z))) {
            if (g_pilot == BY_DEMO && front_game()) game_start(1, 0);
            else front_over(g_pilot == BY_DEMO ? 0 : g_score);
        }
        break;
    }
}

void game_step(void)
{
    uint8_t i;

    step_stage();
    if (g_part != P_OVER) step_player();
    step_shots();
    step_foes();
    step_beam();
    if (g_part != P_OVER) step_dangers();
    if (g_gift.live) {
        g_gift.x -= 14;
        if (g_gift.x < F(-16)) g_gift.live = 0;
        else if (within(g_gift.x, g_x, 26) && within(g_gift.y, g_y, 18) &&
                 g_part != P_OVER) take_gift();
    }
    for (i = 0; i < BLASTS; i++) {
        blast_t *b = &g_blasts[i];
        if (!b->live) continue;
        if (b->move == B_DRIFT) {
            b->x -= 16;
        } else if (b->move == B_FOLLOW) {
            b->x = g_x;
            b->y = g_y;
        }
        if ((++b->age >> b->slow) >= b->last) b->live = 0;
    }
    if (g_label.left) {
        g_label.left--;
        g_label.y -= 5;
    }
}

/*--- drawing --------------------------------------------------------------*/

static int16_t mirror_y(int16_t y)
{
    y = 142 + ((SURFACE - y) * 5 >> 4);
    return y > 166 ? 166 : y;           /* clipped drawing takes longer */
}

typedef void (*draw_t)(uint16_t sprite, int16_t x, int16_t y);

/* A boss comes out of the smoke part by part. To fly in from the right would
 * be too much work: clipped sprites take several times as long. */
static void draw_part(const foe_t *f, uint8_t part, draw_t draw)
{
    if (f->vx && left_edge(part) < f->vx * 2 - ENTER_FRAMES) return;
    draw(part, f->x >> 4, f->y >> 4);
}

static void draw_boss(const foe_t *f, draw_t draw)
{
    uint8_t part, pose = boss_pose(f);

    if (f->kind == K_CRAB) {
        uint8_t step = (uint8_t)((f->age >> 3) % 3);
        for (part = SPR_CRAB_BACK; part < SPR_CRAB_END; part += 3) {
            draw_part(f, part + step, draw);
        }
        for (part = SPR_CRAB; part < SPR_CRAB_FRONT; part++) {
            draw_part(f, part, draw);
        }
        for (; part < SPR_CRAB_BACK; part += 3) draw_part(f, part + pose, draw);
    } else {
        uint8_t fin = (uint8_t)((f->age >> 3) & 3);
        if (fin == 3) fin = 1;
        for (part = SPR_ANGLER_BACK; part < SPR_ANGLER_END; part += 3) {
            draw_part(f, part + fin, draw);
        }
        for (part = SPR_ANGLER; part < SPR_ANGLER_FRONT; part++) {
            draw_part(f, part, draw);
        }
        for (; part < SPR_ANGLER_BACK; part += 3) {
            draw_part(f, part + pose, draw);
        }
    }
}

void game_cover(void)
{
    if (!g_boss) return;
    if (g_boss->vx) {
        draw_boss(g_boss, cover);           /* not all parts are there yet */
    } else {
        cover_boss(g_boss->kind == K_ANGLER, g_boss->x >> 4, g_boss->y >> 4);
    }
}

static void draw_foe(const foe_t *f, uint8_t i)
{
    int16_t x = f->x >> 4, y = f->y >> 4;
    uint8_t step = (uint8_t)((g_time >> 2) + i), turn;

    /* Clipped drawing is slow, so the last few pixels at the border wait. */
    if (f->kind < K_CRAB && (x < -12 || x > 332)) return;
    switch (f->kind) {
    case K_BEETLE:
        put(SPR_BEETLE + step % 3, x, y);
        break;
    case K_JELLY:
        put(SPR_JELLY + (((g_time >> 3) + i) % 3), x, y);
        break;
    case K_DRAGONFLY:
        put(SPR_DRAGONFLY + ((g_time >> 1) + i & 1), x, y);
        break;
    case K_LEAPER:
        put(SPR_LEAPER + (f->vy < -24 ? 0 : f->vy > 24 ? 2 : 1), x, y);
        break;
    case K_MASK:
        put(SPR_MASK + (f->age > 90 && f->age % 90 < 50 && f->age % 90 > 16),
            x, y);
        break;
    case K_TORTOISE:
        turn = (uint8_t)(f->age % 120);
        put(SPR_TORTOISE + (turn < 70 ? (f->age >> 3) % 3 :
                            turn >= 84 && turn < 100 ? 3 : 0), x, GROUND);
        break;
    case K_COBRA:
        put(SPR_COBRA + cobra_pose(f), x, GROUND);
        break;
    case K_LION:
        put(SPR_LION + (f->vy ? 3 : (f->age >> 2) % 3), x, y + f->half_h);
        break;
    case K_CRAB:
    case K_ANGLER:
        draw_boss(f, put);
        break;
    }
}

static void draw_gift(void)
{
    int16_t x = g_gift.x >> 4;
    int16_t y = (g_gift.y >> 4) + (SIN(g_time * 2) >> 5);
    uint8_t glint = (uint8_t)(g_time >> 2) & 15;

    put(SPR_GEM + g_gift.live - 1, x, y);
    put(SPR_RING + (g_time >> 2) % 6, x, y);
    if (glint < 4) put(SPR_GLINT + glint, x + 6, y - 6);
}

static void draw_player(void)
{
    int16_t x = g_x >> 4, y = g_y >> 4;
    uint8_t i;

    if (g_part == P_OVER) return;
    for (i = 0; i < g_pods; i++) {
        int16_t px, py;
        pod_place(i, &px, &py);
        put(SPR_POD + ((g_time >> 2) & 3), px >> 4, py >> 4);
    }
    if (g_safe & 4 && !g_shield) return;        /* blinks after a hit */
    if (x >= LEFT) put(SPR_FLAME + (g_jet + 4) / 8 * 2 + (g_time >> 1 & 1),
                       x - 21, y);
    put(SPR_HERO + (g_bank + 2) / 4, x, y);
    put(SPR_GUN + (g_kick > 2 ? 1 : g_kick ? 2 : 0), x + 1, y + 4);
    if (g_beam) {
        int16_t at;
        uint16_t beam = SPR_BEAM + ((g_time >> 1) & 1);
        for (at = x + 16; at < 296; at += 32) put(beam, at, y + 4);
        put(beam, 296, y + 4);              /* a later one would be clipped */
    } else if (g_kick > 2) {
        put(SPR_FLASH + (g_kick < 5), x + 16, y + 4);
    }
    /* The whole bubble covers many cells. It only shows after a hit or a
     * pick-up. Otherwise a front runs over the bow. The last one flickers. */
    if (g_glow && !g_burst) {
        put(SPR_BUBBLE + ((g_time >> 2) & 3), x, y);
    } else if (g_shield > 1 || (g_shield && g_time & 2)) {
        put(SPR_FRONT + ((g_time >> 2) & 3), x + 23, y);
    }
}

/* Segments of 8 pixels, drawn as pieces of 8, 4, 2 and 1. */
static void draw_bar(int16_t x, int16_t y, uint8_t lit, uint8_t all)
{
    uint8_t part, size;
    uint8_t left = lit;

    for (part = 0; part < 2; part++) {
        uint16_t sprite = part ? SPR_BAR_DARK : SPR_BAR;
        for (size = 8; size; size >>= 1, sprite++) {
            if (left < size) continue;
            put(sprite, x, y);
            x += size * 8;
            left -= size;
        }
        left = all - lit;
    }
}

static void draw_status(void)
{
    uint8_t i;

    put(SPR_GEM + g_weapon, 12, 187);
    draw_bar(22, 185, g_level, MAX_LEVEL);
    if (g_shield) {
        put(SPR_GEM + G_SHIELD, 64, 187);
        draw_bar(74, 185, g_shield, MAX_SHIELD);
    }
    for (i = 0; i < g_lives; i++) put(SPR_LIFE, 122 + i * 26, 187);
    put_number(g_score / 10, 306, 183);
    if (g_boss && !g_boss->dying && g_boss->x < F(300)) {
        uint8_t segment = g_boss->kind == K_CRAB ? 36 : 48;
        draw_bar(164, 185, (uint8_t)(g_boss->hp / segment) + 1, 12);
    }
}

/* The puffs shrink with their age. There are none over the ship, which a
 * missile leaves from, nor across the border. */
static void draw_smoke(const shot_t *s)
{
    uint8_t i, puffs = g_boss ? PUFFS - 1 : PUFFS;

    for (i = 0; i < puffs; i++) {
        int16_t x = s->trail[i].x, y = s->trail[i].y;
        if (x < F(8) || y < F(8)) continue;
        if (within(x, g_x, 28) && within(y, g_y, 16)) continue;
        put(SPR_PUFF + i, x >> 4, y >> 4);
    }
}

void game_draw(void)
{
    static const char * const names[GIFTS + 1] = {
        "SKIP SHOT", "FAN SHOT", "LANCE", "HOMING", "SHIELD", "POD", "POWER UP"
    };
    uint8_t i;

    clip_rows(WATER_TOP, GROUND_TOP);
    if (g_y < F(SURFACE) && g_part != P_OVER) {
        put(SPR_HERO_MIRROR, (g_x >> 4) + (SIN(g_time * 3) >> 6),
            mirror_y(g_y >> 4));
    }
    for (i = 0; i < FOES; i++) {
        if (g_foes[i].kind == K_JELLY && g_foes[i].x < F(304) &&
            g_foes[i].x > F(14)) {
            put(SPR_JELLY_MIRROR, g_foes[i].x >> 4, mirror_y(g_foes[i].y >> 4));
        }
    }
    clip_rows(0, ROWS);
    for (i = 0; i < FOES; i++) {
        if (g_foes[i].kind) draw_foe(&g_foes[i], i);
    }
    if (g_gift.live) draw_gift();
    draw_player();
    for (i = 0; i < SHOTS; i++) {
        const shot_t *s = &g_shots[i];
        int16_t x = s->x >> 4, y = s->y >> 4;
        if (s->kind == S_BOLT) put(SPR_BOLT, x, y);
        else if (s->kind == S_SKIP) {
            put(s->vy > 0 ? SPR_BOLT_DOWN : SPR_BOLT_UP, x, y);
        } else if (s->kind == S_MISSILE) {
            draw_smoke(s);
            put(SPR_MISSILE + (uint8_t)(((uint8_t)(s->angle + 10) * 12) >> 8),
                x, y);
        }
    }
    for (i = 0; i < BLASTS; i++) {
        const blast_t *b = &g_blasts[i];
        if (b->live) put(b->first + (b->age >> b->slow), b->x >> 4, b->y >> 4);
    }
    for (i = 0; i < ORBS; i++) {
        if (g_orbs[i].live) {
            put((g_orbs[i].live == FALLS ? SPR_SHELL : SPR_ORB) +
                    ((g_time >> 2) & 1), g_orbs[i].x >> 4,
                g_orbs[i].y >> 4);
        }
    }
    if (g_label.left > 20 || g_label.left & 2) {
        int16_t y = g_label.y >> 4;
        put_string(names[g_label.name], g_label.x >> 4, y < 5 ? 5 : y, 1);
    }
    if (g_part != P_FRONT) draw_status();
    front_draw();
    if (g_part == P_FLY && g_clock > 20 && g_clock < 140) {
        put_text(TEXT_STAGE_1, 160, 70);
    } else if (g_part == P_BOSS && g_part_time < WARNING_FRAMES &&
               g_part_time % 45 < 32) {
        put_text(TEXT_WARNING, 160, 70);
    } else if (g_part == P_CLEAR && g_part_time > 40) {
        put_text(TEXT_STAGE_CLEAR, 160, 70);
    } else if (g_part == P_OVER) {
        put_text(TEXT_GAME_OVER, 160, 70);
    }
}
