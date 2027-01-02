/* Skipstone: the player, the enemies, the weapons and the stage. */

#include <string.h>
#include <retro/keyboard.h>
#include "skip.h"

/*--- things in the air ----------------------------------------------------*/

#define G_POWER  GIFTS              /* label for a stronger weapon */

enum { S_NONE, S_BOLT, S_SKIP, S_MISSILE };
enum { K_NONE, K_BEETLE, K_JELLY, K_DRAGONFLY, K_LEAPER, K_MASK,
       K_PETREL, K_RAY, K_BUOY, K_SQUALL, K_ANCHOR,             /* stage 2 */
       K_FIREBAT, K_SKULL, K_BELLOWS, K_WORM,                   /* stage 3 */
       K_MOTH, K_PRISM, K_GEODE, K_NEEDLE, K_OLM, K_ECHO,       /* stage 4 */
       K_TORTOISE, K_COBRA, K_LION, K_HARPOONER, K_GOLEM,       /* on the ground */
       K_CRAB, K_ANGLER, K_EEL, K_GALLEON, K_LADLE, K_FOUNDER,  /* bosses */
       K_SPIDER, K_REFLECTION, KINDS };
#define ON_GROUND(kind) ((kind) >= K_TORTOISE && (kind) <= K_GOLEM)
#define IS_BOSS(kind)   ((kind) >= K_CRAB)
#define GROUND   180        /* the terrace, where feet stand */
#define OLM_LINE 164        /* where an olm leaves the water */
#define DECK     170        /* the same on a raft */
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
typedef struct { uint16_t at; uint8_t kind, count, gap, y; } wave_t;

static const wave_t city_waves[] = {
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
static const wave_t storm_waves[] = {
    {   160, K_PETREL,    4, 22,  60 }, {   380, K_BUOY,      1,  1,   0 },
    {   520, K_PETREL,    4, 22, 100 }, {   740, K_RAY,       2, 60, 200 },
    {   960, K_HARPOONER, 1,  1,   0 }, {  1060, K_SQUALL,    1,  1,  64 },
    {  1240, K_PETREL,    5, 20,  44 }, {  1420, K_BUOY,      2, 90,   0 },
    {  1620, K_RAY,       3, 50, 230 }, {  1800, K_ANCHOR,    1,  1, 220 },
    {  1940, K_SQUALL,    2, 90,  50 }, {  2160, K_PETREL,    5, 18,  90 },
    {  2320, K_HARPOONER, 2, 80,   0 }, {  2520, K_RAY,       3, 40, 210 },
    {  2700, K_BUOY,      2, 80,   0 }, {  2880, K_ANCHOR,    2, 80, 220 },
    {  3040, K_PETREL,    6, 16,  56 }, {  3220, K_SQUALL,    2, 60,  84 },
    {  3420, K_HARPOONER, 2, 70,   0 }, {  3560, K_RAY,       4, 34, 240 },
    {  3760, K_PETREL,    6, 16, 108 }, {  3920, K_ANCHOR,    2, 70, 220 },
    {  4080, K_BUOY,      3, 70,   0 }, {  4300, K_SQUALL,    2, 50,  60 },
    {  4500, K_PETREL,    6, 14,  76 }, {  4900, K_EEL,       1,  1, 170 },
    {  5100, K_PETREL,    5, 18,  50 }, {  5240, K_HARPOONER, 2, 60,   0 },
    {  5380, K_RAY,       4, 32, 220 }, {  5540, K_SQUALL,    2, 60,  70 },
    {  5740, K_ANCHOR,    2, 60, 220 }, {  5880, K_BUOY,      3, 60,   0 },
    {  6080, K_PETREL,    7, 14,  96 }, {  6240, K_HARPOONER, 2, 50,   0 },
    {  6400, K_SQUALL,    3, 60,  44 }, {  6640, K_RAY,       5, 28, 240 },
    {  6820, K_ANCHOR,    3, 60, 220 }, {  7000, K_PETREL,    7, 14,  64 },
    {  7180, K_BUOY,      3, 56,   0 }, {  7360, K_HARPOONER, 3, 60,   0 },
    {  7540, K_SQUALL,    3, 50,  80 }, {  7760, K_RAY,       5, 26, 210 },
    {  7940, K_PETREL,    8, 12, 100 }, {  8120, K_ANCHOR,    3, 50, 220 },
    {  8300, K_SQUALL,    3, 44,  56 }, {  8500, K_BUOY,      3, 50,   0 },
    {  8680, K_HARPOONER, 3, 50,   0 }, {  8860, K_PETREL,    8, 12,  50 },
    {  9020, K_RAY,       6, 24, 230 }, {  9220, K_ANCHOR,    3, 46, 220 },
    {  9380, K_SQUALL,    3, 40,  70 }, {  9580, K_PETREL,    8, 12,  84 },
    { 10100, K_GALLEON,   1,  1, 100 }
};
static const wave_t furnace_waves[] = {
    {   160, K_FIREBAT,   4, 24,  60 }, {   360, K_SKULL,     1,  1,  90 },
    {   500, K_WORM,      1,  1, 210 }, {   700, K_GOLEM,     1,  1,   0 },
    {   860, K_FIREBAT,   5, 20,  90 }, {  1040, K_SKULL,     2, 50,  50 },
    {  1240, K_BELLOWS,   1,  1,  70 }, {  1440, K_WORM,      2, 90, 190 },
    {  1680, K_FIREBAT,   5, 18,  50 }, {  1840, K_GOLEM,     2, 90,   0 },
    {  2060, K_SKULL,     3, 40,  70 }, {  2260, K_BELLOWS,   1,  1, 100 },
    {  2440, K_FIREBAT,   6, 16,  84 }, {  2620, K_WORM,      2, 70, 220 },
    {  2820, K_GOLEM,     2, 80,   0 }, {  3000, K_SKULL,     3, 36, 100 },
    {  3180, K_BELLOWS,   2, 99,  56 }, {  3440, K_FIREBAT,   6, 14, 100 },
    {  3600, K_WORM,      3, 70, 200 }, {  3860, K_SKULL,     4, 34,  60 },
    {  4060, K_GOLEM,     2, 70,   0 }, {  4240, K_FIREBAT,   7, 14,  70 },
    {  4700, K_LADLE,     1,  1,  64 },
    {  4900, K_FIREBAT,   5, 16,  90 }, {  5060, K_WORM,      2, 60, 230 },
    {  5240, K_SKULL,     4, 34,  50 }, {  5440, K_GOLEM,     2, 100,  0 },
    {  5600, K_BELLOWS,   2, 90, 100 }, {  5840, K_FIREBAT,   7, 13,  60 },
    {  6000, K_WORM,      3, 60, 180 }, {  6240, K_SKULL,     5, 30,  80 },
    {  6440, K_GOLEM,     2, 100,  0 }, {  6660, K_FIREBAT,   7, 12, 100 },
    {  6820, K_BELLOWS,   2, 80,  60 }, {  7040, K_WORM,      3, 50, 210 },
    {  7260, K_SKULL,     5, 28,  60 }, {  7460, K_FIREBAT,   8, 12,  76 },
    {  7620, K_GOLEM,     2, 110,  0 }, {  7940, K_WORM,      3, 60, 230 },
    {  8080, K_SKULL,     6, 26,  90 }, {  8280, K_BELLOWS,   2, 70,  80 },
    {  8480, K_FIREBAT,   8, 11,  56 }, {  8640, K_GOLEM,     2, 104,  0 },
    {  8840, K_WORM,      4, 44, 200 }, {  9080, K_SKULL,     6, 24,  70 },
    {  9280, K_FIREBAT,   8, 11,  96 }, {  9800, K_FOUNDER,   1,  1,  98 }
};

static const wave_t cave_waves[] = {
    {   160, K_NEEDLE,    6, 14,  70 }, {   360, K_MOTH,      2, 60,  60 },
    {   560, K_PRISM,     1,  1,  90 }, {   740, K_OLM,       1,  1, 210 },
    {   960, K_NEEDLE,    7, 13, 100 }, {  1120, K_GEODE,     1,  1,  70 },
    {  1360, K_MOTH,      3, 50,  84 }, {  1560, K_OLM,       2, 90, 180 },
    {  1800, K_PRISM,     2, 80,  60 }, {  2040, K_NEEDLE,    8, 12,  56 },
    {  2220, K_ECHO,      1,  1,  80 }, {  2600, K_GEODE,     2, 80,  90 },
    {  2820, K_MOTH,      4, 44,  56 }, {  3040, K_OLM,       2, 70, 220 },
    {  3260, K_NEEDLE,    8, 12,  90 }, {  3420, K_PRISM,     3, 70,  70 },
    {  3700, K_GEODE,     2, 70,  60 }, {  3900, K_MOTH,      4, 40, 100 },
    {  4120, K_NEEDLE,    9, 11,  70 }, {  4280, K_OLM,       2, 60, 200 },
    {  4700, K_SPIDER,    1,  1,  54 },
    {  4900, K_NEEDLE,    8, 12,  84 }, {  5060, K_ECHO,      1,  1,  60 },
    {  5400, K_MOTH,      4, 40,  60 }, {  5600, K_OLM,       3, 70, 180 },
    {  5860, K_GEODE,     3, 70,  80 }, {  6120, K_NEEDLE,    9, 11,  60 },
    {  6280, K_PRISM,     3, 60, 100 }, {  6520, K_MOTH,      5, 36,  80 },
    {  6740, K_OLM,       3, 60, 210 }, {  6980, K_ECHO,      1,  1, 110 },
    {  7300, K_NEEDLE,   10, 10,  96 }, {  7460, K_GEODE,     3, 60,  60 },
    {  7700, K_MOTH,      5, 34,  96 }, {  7920, K_PRISM,     4, 56,  80 },
    {  8180, K_OLM,       3, 56, 190 }, {  8420, K_NEEDLE,   10, 10,  64 },
    {  8580, K_GEODE,     3, 56,  90 }, {  8820, K_MOTH,      6, 32,  70 },
    {  9060, K_ECHO,      1,  1,  80 }, {  9400, K_NEEDLE,   10, 10,  84 },
    {  9900, K_REFLECTION, 1, 1,  76 }
};

/* `light` says when the second to the fourth palette come. */
static const struct {
    const wave_t *waves;
    uint8_t count;
    uint16_t light[3];
    uint8_t lake;                       /* see set_lake() */
    const char *name;
} stages[STAGES] = {
    { city_waves, sizeof(city_waves) / sizeof(wave_t), { 2400, 4400, 8400 }, STILL,
      "THE DROWNED CITY" },
    { storm_waves, sizeof(storm_waves) / sizeof(wave_t), { 2600, 4860, 9900 },
      HIGH_SEA, "THE STORM FLEET" },
    { furnace_waves, sizeof(furnace_waves) / sizeof(wave_t),
      { 2400, 4660, 9500 }, LAVA, "THE FURNACE" },
    { cave_waves, sizeof(cave_waves) / sizeof(wave_t),
      { 2300, 4660, 8000 }, MIRROR, "THE CRYSTAL CAVES" }
};
static uint8_t g_stage;
#define WAVES (stages[g_stage].count)
#define WAVE  (stages[g_stage].waves[g_wave_at])

static uint8_t time_of_day(void)
{
    uint8_t i = 0;
    while (i < 3 && g_clock >= stages[g_stage].light[i]) i++;
    return i;
}

uint16_t game_scene(void)
{
    return g_stage * STAGE_SCENE + g_clock;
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
    blast(stages[g_stage].lake == LAVA ? SPR_EMBER : SPR_SPLASH, 4, 2, B_DRIFT, x, F(SURFACE));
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

/*--- the thunder eel ------------------------------------------------------*/

/* Its head swims from point to point, and the body follows on the same way.
 * It is only in the air when it swims to the left. */
#define EEL_PARTS  10
#define EEL_STEP   5                    /* frames from one part to the next */
#define EEL_PATH   64                   /* a power of 2, > PARTS * STEP */
#define EEL_DEEP   F(SURFACE + 6)       /* below this it is under water */
#define EEL_SPEED  5                    /* x 127/4 sixteenths per frame / 2 */

static struct { int16_t x, y; } g_path[EEL_PATH];
static uint8_t g_path_at, g_goal, g_heading;

static const struct { uint8_t x, y; } goals[] = {      /* x is halved */
    { 134, 150 }, { 126, 60 }, { 90, 36 }, { 56, 96 }, { 50, 176 },
    { 80, 190 }, { 128, 190 }, { 134, 150 }, { 118, 104 }, { 88, 90 },
    { 64, 176 }, { 90, 192 }, { 130, 186 }, { 132, 120 }, { 110, 46 },
    { 72, 60 }, { 60, 176 }, { 84, 190 }, { 130, 190 }
};

static void eel_start(foe_t *f)
{
    uint8_t i;

    f->y = F(186);
    for (i = 0; i < EEL_PATH; i++) {
        g_path[i].x = f->x;
        g_path[i].y = f->y;
    }
    g_goal = 0;
    g_heading = 64;
}

static void eel_part(uint8_t part, int16_t *x, int16_t *y)
{
    uint8_t at = (uint8_t)(g_path_at - part * EEL_STEP) & (EEL_PATH - 1);

    *x = g_path[at].x;
    *y = g_path[at].y;
}

static void step_eel(foe_t *f)
{
    int16_t gx = goals[g_goal].x << 5, gy = goals[g_goal].y << 4;
    int16_t old = f->y;
    int32_t cross = (int32_t)SIN(g_heading + 64) * (f->y - gy) -
                    (int32_t)SIN(g_heading) * (gx - f->x);

    g_heading += cross > 0 ? 4 : -4;
    f->x += SIN(g_heading + 64) * 3 >> 3;
    f->y -= SIN(g_heading) * 3 >> 3;
    if (within(f->x, gx, 16) && within(f->y, gy, 16)) {
        if (++g_goal == sizeof(goals) / sizeof(goals[0])) g_goal = 0;
    }
    g_path_at = (g_path_at + 1) & (EEL_PATH - 1);
    g_path[g_path_at].x = f->x;
    g_path[g_path_at].y = f->y;
    if ((old < F(SURFACE)) != (f->y < F(SURFACE))) {
        splash(f->x);
        effect(FX_SPLASH);
        if (f->y < old) {               /* it comes out with thunder */
            lightning();
            effect(FX_ROAR);
        }
    }
    if (f->dying) return;
    if (f->y < F(110) && f->age % 26 == 0) {
        orb_at_player(f->x - F(16), f->y + F(2));
    }
}

static uint8_t eel_open(const foe_t *f)
{
    return f->dying || (f->y < F(116) && f->age % 26 > 12) ||
           (f->y < F(116) && f->age % 26 < 5);
}

/*--- the lava worm --------------------------------------------------------*/

/* It leaps from the lava in half a circle. The parts follow on the same way, so
 * their places come from the age alone. */
#define WORM_PARTS 7
#define WORM_STEP  9                    /* of 256 for the circle */
#define WORM_BASE  (SURFACE + 14)

/* Returns 0 for a part that is not in the air. */
static uint8_t worm_part(const foe_t *f, uint8_t part, int16_t *x, int16_t *y)
{
    int16_t at = f->age * 2 - part * WORM_STEP;

    if (at < 6 || at > 122) return 0;
    *x = f->home + SIN(at + 64) * 8;
    *y = F(WORM_BASE) - SIN(at) * 14;
    return 1;
}

static foe_t *spawn(uint8_t kind, uint8_t place)
{
    static const uint16_t hp[KINDS] = {
        0, 4, 6, 2, 3, 14, 2, 7, 10, 10, 12, 3, 6, 18, 14,
        5, 9, 10, 2, 12, 24, 14, 9, 8, 12, 16,
        420, 560, 480, 640, 620, 760, 700, 900
    };
    static const uint8_t half_w[KINDS] = {
        0, 17, 12, 20, 18, 14, 18, 19, 14, 11, 14, 18, 13, 18, 16,
        16, 10, 15, 14, 16, 20, 18, 11, 18, 19, 14,
        48, 46, 17, 54, 50, 40, 44, 48
    };
    static const uint8_t half_h[KINDS] = {
        0, 13, 17, 9, 9, 17, 8, 10, 16, 13, 17, 10, 13, 15, 14,
        13, 17, 15, 8, 20, 11, 15, 17, 14, 15, 18,
        40, 32, 13, 40, 38, 44, 34, 36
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
        if (kind == K_EEL) {
            f->x = F(270);
            eel_start(f);
            g_boss = f;
        } else if (IS_BOSS(kind)) {
            f->x = F(246);
            f->vx = ENTER_FRAMES;
            g_boss = f;
        } else if (kind == K_BUOY) {    /* f->y is its middle */
            f->y = f->home = F(SURFACE - 14);
        } else if (kind == K_ANCHOR) {
            f->x = F(place) + (random16() & 0x3FF);
            f->y = F(SURFACE + 12);
            f->vx = -20;
            f->vy = -84;
        } else if (kind == K_OLM) {     /* f->y is its middle */
            f->x = F(place) + (random16() & 0x3FF);
            f->y = F(OLM_LINE - 22);
            splash(f->x);
            effect(FX_SPLASH);
        } else if (kind == K_WORM) {    /* f->home is the middle of its arc */
            f->home = F(place);
            f->x = f->home + F(63);
            f->y = F(WORM_BASE);
        } else if (kind == K_HARPOONER || kind == K_GOLEM) {    /* on a raft */
            f->y = f->home = F(DECK - half_h[kind]);
        } else if (ON_GROUND(kind)) {
            f->y = f->home = F(GROUND - half_h[kind]);
        } else if (kind == K_DRAGONFLY) {
            f->vx = -52;
        } else if (kind == K_LEAPER || kind == K_RAY) {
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

/* A geode rolls through the air, shut most of the time: 0 shut, 2 open. */
static uint8_t geode_pose(const foe_t *f)
{
    uint8_t t = (uint8_t)(f->age % 130);
    return t < 44 ? 0 : t < 54 || t > 118 ? 1 : 2;
}

static void hurt(foe_t *f, uint8_t amount, int16_t x, int16_t y)
{
    if (f->dying) return;
    if (f->kind == K_GEODE && !geode_pose(f)) amount = 0;
    if (f->hp > amount) {
        f->hp -= amount;
        SPARK(x, y);
        effect(FX_HIT);
        return;
    }
    if (IS_BOSS(f->kind)) {
        f->hp = 0;
        f->dying = 150;
        g_score += 5000;
        memset(g_orbs, 0, sizeof(g_orbs));
        return;
    }
    g_score += f->kind == K_MASK || f->kind == K_SQUALL || f->kind == K_ECHO ? 400 : ON_GROUND(f->kind) ? 250 : 150;
    if (f->kind == K_DRAGONFLY || f->kind == K_LEAPER ||
        f->kind == K_PETREL || f->kind == K_FIREBAT || f->kind == K_SKULL ||
        f->kind == K_NEEDLE || f->kind == K_MOTH) {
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

static uint8_t g_soft;                  /* what touched() found is a weak spot */

static foe_t *touched(int16_t x, int16_t y)
{
    foe_t *f = g_foes;
    uint8_t i;

    g_soft = 1;
    for (i = 0; i < FOES; i++, f++) {
        if (f->kind == K_EEL && !f->dying) {
            uint8_t part;
            int16_t px, py;
            for (part = 1; part < EEL_PARTS; part++) {
                eel_part(part, &px, &py);
                if (py < EEL_DEEP && within(x, px, 10) && within(y, py, 10)) {
                    g_soft = 0;
                    return f;
                }
            }
            if (f->y > EEL_DEEP) continue;
        }
        if (f->kind == K_WORM) {
            uint8_t part;
            int16_t px, py;
            for (part = 1; part < WORM_PARTS - 1; part++) {
                if (worm_part(f, part, &px, &py) && within(x, px, 9) &&
                    within(y, py, 9)) return f;
            }
        }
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

/* A broadside from the four guns, one after the other, then aimed fire from
 * the figurehead. Lightning gives the signal. */
static void step_galleon(foe_t *f, uint8_t t)
{
    if (t == 76) lightning();
    if (t >= 90 && t < 138 && t % 12 == 6) {
        uint8_t gun = (uint8_t)((t - 90) / 12);
        int16_t x = f->x - F(16) + F(17) * gun, y = f->y + F(20);
        orb(x, y, -34, (int16_t)gun * 9 - 26);
        if (gun & 1) orb(x, y, -30, (int16_t)gun * 9 - 40);
        effect(FX_BOOM);
    }
    if (t == 20 || t == 36 || t == 52) orb_at_player(f->x - F(46), f->y);
}

/* A lump of lava that falls back into the lake. */
static void lava(int16_t x, int16_t y, int16_t vx, int16_t vy)
{
    orb_t *o = orb(x, y, vx, vy);
    if (o) o->live = FALLS;
}

/* It swings over the lake on its chain, and pours where it is. */
static void step_ladle(foe_t *f, uint8_t t)
{
    f->x = F(226) + SIN((uint8_t)(f->age * 2 / 3) + 64) * 2 + F(4);
    if (t >= 88 && t < 142 && t % 11 == 0) {
        lava(f->x - F(54), f->y + F(14), -(int16_t)(random16() & 31), 0);
        effect(FX_SPLASH);
    }
    if (t == 24 || t == 44) orb_at_player(f->x - F(48), f->y + F(6));
}

/* Its hammer makes the furnace erupt: lava rises from the lake. */
static void step_founder(foe_t *f, uint8_t t)
{
    if (t == 85) {
        int8_t k;
        lightning();
        effect(FX_BLAST);
        splash(f->x - F(40));
        for (k = 0; k < 5; k++) {
            lava(F(30) + F(44) * k + (random16() & 0xFF), F(SURFACE + 6), 0,
                 -76 - (random16() & 15));
        }
    }
    if (t == 30 || t == 46 || t == 62) orb_at_player(f->x - F(4), f->y - F(18));
    if (t == 118) {                     /* sparks from the beard */
        int8_t v;
        for (v = -2; v <= 2; v++) orb(f->x - F(6), f->y - F(6), -32, v * 9);
    }
}

/* It swings on its thread. When it strikes, the caves ring, and splinters come
 * down from the ceiling. */
static void step_spider(foe_t *f, uint8_t t)
{
    f->x = F(232) + SIN((f->age >> 1) + 64) * 2;
    if (t == 84) lightning();
    if (t >= 88 && t < 140 && t % 13 == 0) {
        lava(g_x - F(24) + (random16() & 0x3FF), F(14), 2, 6);
        effect(FX_SKIP);
    }
    if (t == 100 || t == 126) {         /* a net */
        orb(f->x - F(30), f->y + F(12), -36, -14);
        orb(f->x - F(30), f->y + F(12), -40, 0);
        orb(f->x - F(30), f->y + F(12), -36, 14);
        effect(FX_MISSILE);
    }
    if (t == 24 || t == 44) orb_at_player(f->x - F(34), f->y + F(6));
}

/* It does what the ship does, a little later, and it knows how to skip shots
 * off the water. */
static void step_reflection(foe_t *f, uint8_t t)
{
    int16_t goal = g_y < F(58) ? F(58) : g_y > F(104) ? F(104) : g_y;

    if (f->y < goal - 10) f->y += 10;
    else if (f->y > goal + 10) f->y -= 10;
    if (t == 84) lightning();
    if (t >= 88 && t < 144) {
        if (t % 14 == 4) {
            orb(f->x - F(60), f->y, -46, ((int16_t)(t - 88) >> 1) - 14);
            effect(FX_MISSILE);
        }
        if (t == 104 || t == 132) {     /* from the lake, as our own shots */
            int16_t x = f->x - F(70);
            splash(x);
            effect(FX_SKIP);
            orb(x, F(SURFACE), -40, -22);
            orb(x, F(SURFACE), -34, -38);
        }
    }
    if (t == 16 || t == 32 || t == 48) orb_at_player(f->x - F(60), f->y);
}

static void step_boss(foe_t *f)
{
    uint8_t t = (uint8_t)(f->age % 160);

    if (f->kind == K_EEL) step_eel(f);

    if (f->dying) {
        if (f->kind != K_EEL) f->x -= 4;
        if (f->kind != K_ANGLER && f->kind != K_LADLE && f->kind != K_EEL &&
            f->y < F(150)) f->y += 2;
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
    if (f->kind == K_EEL) return;
    if (f->vx) {
        f->vx--;
        f->age = 0;
        if (f->vx % 9 == 4) {
            int16_t x = f->x + F(f->vx * 2 - ENTER_FRAMES);
            SMALL_BLAST(x, f->y + F((int16_t)(random16() & 31) - 16));
            if (f->kind != K_ANGLER && f->kind != K_LADLE &&
                f->kind != K_SPIDER) splash(x);
            effect(f->vx % 2 ? FX_MISSILE : FX_SPLASH);
        }
        if (!f->vx) effect(FX_ROAR);
        return;
    }
    if (f->kind != K_REFLECTION) f->y = f->home + (SIN(f->age) >> 1) *
                     (f->kind == K_ANGLER ? 6 : f->kind == K_LADLE ? 3 :
                      f->kind == K_GALLEON || f->kind == K_SPIDER ? 1 : 0);
    if (f->kind == K_CRAB) f->x = F(230) + SIN((f->age >> 1) + 64) * 2;
    if (t == 84) effect(FX_ROAR);
    if (f->kind == K_GALLEON) {
        step_galleon(f, t);
        return;
    }
    if (f->kind == K_LADLE) {
        step_ladle(f, t);
        return;
    }
    if (f->kind == K_FOUNDER) {
        step_founder(f, t);
        return;
    }
    if (f->kind == K_SPIDER) {
        step_spider(f, t);
        return;
    }
    if (f->kind == K_REFLECTION) {
        step_reflection(f, t);
        return;
    }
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
    case K_HARPOONER:                   /* drifts, aims and shoots high */
        f->x += WALK - 20;
        f->y = f->home + (SIN(f->age * 2) >> 3);
        if (f->age % 130 == 96 && f->x < F(312) && f->x > g_x) {
            int16_t vy = (g_y - f->y) >> 5;
            if (vy < -44) vy = -44;
            orb(f->x - F(14), f->y - F(16), -52, vy);
            SPARK(f->x - F(14), f->y - F(16));
            effect(FX_MISSILE);
        }
        break;
    case K_GOLEM:                       /* its hammer throws lava up */
        f->x += WALK - 20;
        f->y = f->home + (SIN(f->age * 2) >> 3);
        if (f->age % 110 == 70 && f->x < F(312)) {
            lava(f->x - F(20), f->y, (g_x - f->x) >> 6, -70);
            lava(f->x - F(20), f->y, (g_x - f->x) >> 7, -52);
            splash(f->x - F(20));
            effect(FX_BOOM);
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
        case K_PETREL:                  /* a flock that dives and climbs */
            f->x -= 34;
            f->y = f->home + SIN(f->age * 3) * 4;
            if (f->age == 50 && f->home > F(70)) orb_at_player(f->x, f->y);
            break;
        case K_RAY:                     /* sails on its wings when it falls */
            f->x += f->vx;
            f->y += f->vy;
            if (f->vy < 14 && f->age & 1) f->vy += 3;
            if (f->vy > -3 && f->vy <= 0 && f->age & 1) {
                orb(f->x - F(12), f->y, -34, 6);
                orb(f->x - F(12), f->y, -34, -8);
            }
            if (f->vy > 0 && f->y > F(SURFACE + 4)) {
                splash(f->x);
                effect(FX_SPLASH);
                f->kind = K_NONE;
            }
            break;
        case K_BUOY:
            f->x -= 16;
            f->y = f->home + (SIN(f->age * 2) >> 3);
            if (f->age % 100 == 60) orb_at_player(f->x, f->y - F(14));
            break;
        case K_ANCHOR:                  /* skips over the sea as a stone does */
            f->x += f->vx;
            f->y += f->vy;
            f->vy += 2;
            if (!f->vy && f->x > F(40)) {       /* at the top the chain flies */
                orb(f->x, f->y, -40, 0);
                orb(f->x, f->y, -30, 24);
                orb(f->x, f->y, 0, 36);
                orb(f->x, f->y, -30, -24);
                effect(FX_MISSILE);
            }
            if (f->vy > 0 && f->y > F(SURFACE + 12)) {
                splash(f->x);
                effect(FX_SPLASH);
                f->vy = -70;
            }
            break;
        case K_FIREBAT:                 /* turns toward the ship once */
            f->x -= 32;
            if (f->age > 44 && f->age < 90) {
                f->y += f->y < g_y ? 16 : -16;
            } else {
                f->y += SIN(f->age * 5) >> 3;
            }
            break;
        case K_SKULL:                   /* waits, takes aim and rushes */
            if (f->age < 40) {
                f->x -= 28;
            } else if (f->age < 84) {
                f->x -= 4;
                if (f->y < g_y - 16) f->y += 14;
                else if (f->y > g_y + 16) f->y -= 14;
            } else {
                if (f->age == 84) effect(FX_MISSILE);
                f->x -= 72;
            }
            break;
        case K_BELLOWS:                 /* its wind holds the ship back */
            f->x -= f->age < 50 ? 24 : 5;
            f->y = f->home + SIN(f->age * 2);
            if (f->age % 90 == 66) {
                orb(f->x - F(16), f->y, -42, -12);
                orb(f->x - F(16), f->y, -46, 0);
                orb(f->x - F(16), f->y, -42, 12);
                effect(FX_SPLASH);
            }
            if (f->age % 90 > 60 && f->x > g_x && within(f->y, g_y, 34) &&
                g_x > F(40)) g_x -= 12;
            break;
        case K_WORM:
            if (f->age == 3 || f->age == 61) {
                splash(f->age == 3 ? f->home + F(63) : f->home - F(63));
                effect(FX_SPLASH);
            }
            f->x = f->home + SIN(f->age * 2 + 64) * 8;
            f->y = F(WORM_BASE) - SIN(f->age * 2) * 14;
            if (f->age >= 64) f->y = F(WORM_BASE + 30);     /* the head is in */
            if (f->age == 32) orb_at_player(f->x - F(14), f->y);
            if (f->age * 2 > 122 + WORM_PARTS * WORM_STEP) f->kind = K_NONE;
            break;
        case K_MOTH:                    /* flutters, and drops its dust */
            f->x -= 22;
            f->y = f->home + SIN(f->age * 2) * 2 + SIN(f->age * 7) / 2;
            if (f->age % 80 == 50) lava(f->x, f->y + F(8), -10, 0);
            break;
        case K_PRISM:                   /* splits the light into three rays */
            f->x -= f->age < 60 ? 26 : 10;
            f->y = f->home + SIN(f->age * 2);
            if (f->age % 84 == 74) {
                orb(f->x - F(8), f->y, -44, -16);
                orb(f->x - F(8), f->y, -48, 0);
                orb(f->x - F(8), f->y, -44, 16);
                effect(FX_SKIP);
            }
            break;
        case K_GEODE:                   /* only soft while it is open */
            f->x -= 16;
            f->y = f->home + SIN(f->age * 2) * 2;
            if (f->age % 130 == 70 || f->age % 130 == 100) {
                orb_at_player(f->x - F(6), f->y);
            }
            break;
        case K_NEEDLE:                  /* a flock that turns as one */
            f->x -= 46;
            f->y = f->home + SIN(f->age * 3) * 3;
            break;
        case K_OLM:                     /* rises, listens, aims and spits */
            f->x -= 16;
            if (f->age % 90 == 62) {
                orb_at_player(f->x - F(16), f->y - F(8));
                orb(f->x - F(16), f->y - F(8), -34, -20);
                effect(FX_SPLASH);
            }
            if (f->age == 236) {
                splash(f->x);
                effect(FX_SPLASH);
                f->kind = K_NONE;
            }
            break;
        case K_ECHO: {                  /* does what the ship does */
            int16_t x = F(326) - g_x;
            if (f->age > 480) x = F(380);
            if (x < g_x + F(80)) x = g_x + F(80);
            if (f->x > x + 24) f->x -= 24;
            else if (f->x < x - 24) f->x += 24;
            f->vx = f->age > 480;       /* it leaves */
            f->vy = 0;
            if (f->y < g_y - 18) f->vy = 18;
            else if (f->y > g_y + 18) f->vy = -18;
            f->y += f->vy;
            if (f->age > 60 && f->age % 50 == 0) {
                orb(f->x - F(22), f->y + F(3), -50, 0);
                effect(FX_SHOT);
            }
            break;
        }
        case K_SQUALL:                  /* dances in circles */
            f->x += SIN(f->age * 3 + 64) / 4 - 13;
            f->y = f->home + SIN(f->age * 3) * 3;
            if (f->age % 84 == 50) {
                orb(f->x, f->y, -30, -14);
                orb(f->x, f->y, -34, 0);
                orb(f->x, f->y, -30, 14);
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
        case K_HARPOONER:
        case K_GOLEM:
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
        else if (f->kind == K_EEL) power = !g_soft ? 1 : power + (eel_open(f) ? 3 : 0);
        else if (IS_BOSS(f->kind) && boss_pose(f) == 2) power += 2;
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
        if (!IS_BOSS(f->kind)) hurt(f, 4, f->x, f->y);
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

/* Loads the stage if it is another one. The picture stands still meanwhile. */
static void use_stage(uint8_t stage)
{
    if (stage == g_stage) return;
    g_stage = stage;
    if (!stage_load(stage + 1)) fail();
    stage_enter();
    set_lake(stages[stage].lake);
}

static void begin(uint16_t clock)
{
    g_clock = clock;
    g_part = P_FLY;
    for (g_wave_at = 0; g_wave_at < WAVES && WAVE.at < clock; g_wave_at++) {}
    g_safe = SAFE_FRAMES;
    blackout(time_of_day(), 0);
    music(TUNE_STAGE);
}

/* The ship keeps what it has. */
static void next_stage(void)
{
    uint32_t score = g_score;

    clear_sky();
    g_score = score;
    use_stage(g_stage + 1);
    if (g_lives < 3) g_lives++;
    begin(0);
}

void game_start(uint8_t demo, uint16_t clock)
{
    clear_sky();
    use_stage((uint8_t)(clock / STAGE_SCENE));
    clock %= STAGE_SCENE;
    g_pilot = demo ? BY_DEMO : BY_KEYS;
    g_weapon = clock ? (clock >> 9) & 3 : G_SKIP;
    g_level = clock ? 2 : 1;
    g_pods = clock ? 2 : 0;
    g_shield = clock ? MAX_SHIELD : 0;
    g_lives = 2;
    begin(clock);
}

void game_front(uint8_t ship)
{
    clear_sky();
    use_stage(0);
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

    if (g_wave_at < WAVES && g_clock >= WAVE.at) {
        uint8_t kind = WAVE.kind;
        if (IS_BOSS(kind)) {
            g_part = P_BOSS;
            g_part_time = 0;
            music(TUNE_BOSS);
        }
        for (i = 0; i < STREAMS && s->left; i++) s++;
        if (i < STREAMS) {
            s->kind = kind;
            s->left = WAVE.count;
            s->gap = WAVE.gap;
            s->wait = IS_BOSS(kind) ? WARNING_FRAMES : 1;
            s->y = WAVE.y;
        }
        g_wave_at++;
    }
    /* They come over the border one after the other, and not while somebody
     * leaves: clipped drawing takes longer. */
    for (i = 0; i < FOES; i++) {
        if (!g_foes[i].kind) continue;
        live += g_foes[i].x > F(304) || g_foes[i].x < F(28) ? MOST_FOES :
                g_foes[i].kind == K_HARPOONER || g_foes[i].kind == K_GOLEM ||
                g_foes[i].kind == K_WORM ? 2 : 1;      /* and its raft */
    }
    s = g_streams;
    for (i = 0; i < STREAMS; i++, s++) {
        if (!s->left || --s->wait) continue;
        if (!IS_BOSS(s->kind) && (g_full || live >= MOST_FOES)) {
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
        set_time_of_day(time_of_day());
        if (stages[g_stage].lake && g_clock > 200 && !(random16() & 511)) {
            lightning();
            if (stages[g_stage].lake == LAVA && !g_full) {
                int16_t x = F(120) + (random16() & 0x7FF);
                lava(x, F(SURFACE + 6), -8, -78);       /* an eruption */
                splash(x);
                effect(FX_BLAST);
            }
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
            if (g_part == P_CLEAR && (g_pilot == BY_KEYS || front_game()) &&
                g_stage + 1 < STAGES) {
                next_stage();
            } else if (g_pilot == BY_DEMO && front_game()) game_start(1, 0);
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
static void draw_part(const foe_t *f, uint16_t part, draw_t draw)
{
    if (f->vx && left_edge(part) < f->vx * 2 - ENTER_FRAMES) return;
    draw(part, f->x >> 4, f->y >> 4);
}

static void draw_boss(const foe_t *f, draw_t draw)
{
    uint16_t part;
    uint8_t pose = boss_pose(f);

    if (f->kind == K_CRAB) {
        uint8_t step = (uint8_t)((f->age >> 3) % 3);
        for (part = SPR_CRAB_BACK; part < SPR_CRAB_END; part += 3) {
            draw_part(f, part + step, draw);
        }
        for (part = SPR_CRAB; part < SPR_CRAB_FRONT; part++) {
            draw_part(f, part, draw);
        }
        for (; part < SPR_CRAB_BACK; part += 3) draw_part(f, part + pose, draw);
    } else if (f->kind != K_ANGLER) {
        /* the parts that stay, then those with three poses */
        static const struct { uint16_t first, front, end; } parts[] = {
            { SPR_GALLEON, SPR_GALLEON_FRONT, SPR_GALLEON_END },
            { SPR_LADLE, SPR_LADLE_FRONT, SPR_LADLE_END },
            { SPR_FOUNDER, SPR_FOUNDER_FRONT, SPR_FOUNDER_END },
            { SPR_SPIDER, SPR_SPIDER_FRONT, SPR_SPIDER_END },
            { SPR_REFLECTION, SPR_REFLECTION_FRONT, SPR_REFLECTION_END }
        };
        uint8_t k = f->kind - K_GALLEON;
        for (part = parts[k].first; part < parts[k].front; part++) {
            draw_part(f, part, draw);
        }
        for (; part < parts[k].end; part += 3) draw_part(f, part + pose, draw);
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

/* From the tail to the head. What is under water does not show. */
static void draw_eel(const foe_t *f)
{
    uint8_t part;
    int16_t x, y;

    for (part = EEL_PARTS; part-- > 1;) {
        /* A dead eel comes apart from its tail on. */
        if (f->dying && f->dying < part * 14) continue;
        eel_part(part, &x, &y);
        if (y > EEL_DEEP) continue;
        if (part == EEL_PARTS - 1) put(SPR_EEL_TAIL, x >> 4, y >> 4);
        else put(SPR_EEL_BODY + (part > 6 ? 2 : part > 3), x >> 4, (y >> 4) - 5);
    }
    if (f->y > EEL_DEEP) return;
    x = SIN(g_heading);
    put(SPR_EEL_HEAD + (x > 44 ? 1 : x < -44 ? 2 : 0) + (eel_open(f) ? 3 : 0),
        f->x >> 4, f->y >> 4);
}

static void draw_worm(const foe_t *f)
{
    uint8_t part = WORM_PARTS;
    int16_t x, y;

    while (part--) {
        if (!worm_part(f, part, &x, &y)) continue;
        if (part == WORM_PARTS - 1) {
            put(SPR_WORM_TAIL, x >> 4, y >> 4);
        } else if (part) {
            put(SPR_WORM_BODY + (part > 4 ? 2 : part > 2), x >> 4, y >> 4);
        } else {
            put(SPR_WORM_HEAD + (f->age < 22 ? 0 : f->age < 43 ? 1 : 2),
                x >> 4, y >> 4);
        }
    }
}

void game_cover(void)
{
    if (!g_boss || g_boss->kind == K_EEL) return;
    if (g_boss->vx) {
        draw_boss(g_boss, cover);           /* not all parts are there yet */
    } else {
        cover_boss(g_boss->kind < K_EEL ? g_boss->kind - K_CRAB :
                   g_boss->kind - K_GALLEON + BOSS_GALLEON, g_boss->x >> 4, g_boss->y >> 4);
    }
}

static void draw_foe(const foe_t *f, uint8_t i)
{
    int16_t x = f->x >> 4, y = f->y >> 4;
    uint8_t step = (uint8_t)((g_time >> 2) + i), turn;

    /* Clipped drawing is slow, so the last few pixels at the border wait. */
    if (!IS_BOSS(f->kind) && (x < -12 || x > 332)) return;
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
    case K_PETREL:
        put(SPR_PETREL + step % 3, x, y);
        break;
    case K_RAY:
        put(SPR_RAY + (f->vy < -20 ? 0 : f->vy > 8 ? 2 : 1), x, y);
        break;
    case K_BUOY:
        turn = (uint8_t)(f->age * 2 + 40);
        put(SPR_BUOY + (turn < 86 ? 1 : turn > 128 && turn < 214 ? 2 : 0), x,
            y + 14);
        break;
    case K_SQUALL:
        put(SPR_SQUALL + step % 3, x, y);
        break;
    case K_HARPOONER:
        turn = (uint8_t)(f->age % 130);
        /* In strips, see make_art.py. */
        turn = turn < 66 ? (f->age >> 3) & 1 : turn >= 96 && turn < 108 ? 3 : 2;
        for (step = 0; step < 4; step++) put(SPR_RAFT + step, x, y + 15);
        for (step = 0; step < 3; step++) {
            put(SPR_HARPOONER + turn * 3 + step, x, y + 15);
        }
        break;
    case K_ANCHOR:
        put(SPR_ANCHOR + ((f->age >> 2) & 3), x, y + f->half_h);
        break;
    case K_FIREBAT:
        put(SPR_FIREBAT + step % 3, x, y);
        break;
    case K_SKULL:
        put(SPR_SKULL + step % 3, x, y);
        break;
    case K_BELLOWS:
        turn = (uint8_t)(f->age % 90);
        put(SPR_BELLOWS + (turn < 44 ? 0 : turn < 60 ? 1 : 2), x, y);
        break;
    case K_WORM:
        draw_worm(f);
        break;
    case K_MOTH:
        put(SPR_MOTH + step % 3, x, y);
        break;
    case K_PRISM:
        put(SPR_PRISM + (((g_time >> 3) + i) % 3), x, y);
        break;
    case K_GEODE:
        put(SPR_GEODE + geode_pose(f), x, y);
        break;
    case K_NEEDLE:
        put(SPR_NEEDLE + (step & 1), x, y);
        break;
    case K_OLM:                         /* the splash hides how it comes out */
        if (f->age < 9) break;
        turn = (uint8_t)(f->age % 90);
        put(SPR_OLM + (turn < 40 ? 0 : turn < 60 || turn > 76 ? 1 : 2), x, OLM_LINE);
        break;
    case K_ECHO:
        put(SPR_ECHO + (f->vy < 0 ? 0 : f->vy > 0 ? 2 : 1), x, y);
        break;
    case K_GOLEM:
        turn = (uint8_t)(f->age % 110);
        turn = turn >= 70 && turn < 86 ? 2 : turn >= 50 && turn < 70;
        for (step = 0; step < 4; step++) put(SPR_SLAB + step, x, y + 18);
        for (step = 0; step < 3; step++) {
            put(SPR_GOLEM + turn * 3 + step, x, y + 18);
        }
        break;
    case K_EEL:
        draw_eel(f);
        break;
    case K_CRAB:
    case K_ANGLER:
    case K_GALLEON:
    case K_LADLE:
    case K_FOUNDER:
    case K_SPIDER:
    case K_REFLECTION:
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
        static const uint8_t segments[] = { 36, 48, 41, 54, 53, 65, 60, 76 };
        uint8_t segment = segments[g_boss->kind - K_CRAB];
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
    /* The wake of the largest bosses breaks it, which saves time. */
    if (g_y < F(SURFACE) && g_part != P_OVER &&
        !g_heavy && !(g_boss && g_boss->kind >= K_GALLEON)) {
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
        put_text(TEXT_STAGE_1 + g_stage, 160, 64);
        put_string(stages[g_stage].name, 160, 84, 1);
    } else if (g_part == P_BOSS && g_part_time < WARNING_FRAMES &&
               g_part_time % 45 < 32) {
        put_text(TEXT_WARNING, 160, 70);
    } else if (g_part == P_CLEAR && g_part_time > 40) {
        put_text(TEXT_STAGE_CLEAR, 160, 70);
    } else if (g_part == P_OVER) {
        put_text(TEXT_GAME_OVER, 160, 70);
    }
}
