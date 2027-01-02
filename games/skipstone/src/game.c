/* Skipstone: the player, the enemies, the weapons and the stage. */

#include <string.h>
#include <retro/keyboard.h>
#define SKIP_WRECK_TABLES
#include "skip.h"

/*--- things in the air ----------------------------------------------------*/

enum { G_POWER = GIFTS, G_BONUS, G_FOUR, G_FIVE = G_FOUR + WEAPONS };   /* pickup labels */

enum { S_NONE, S_BOLT, S_POD, S_SKIP, S_MISSILE };
enum { K_NONE, K_BEETLE, K_JELLY, K_DRAGONFLY, K_LEAPER, K_MASK,
       K_PETREL, K_RAY, K_BUOY, K_SQUALL, K_ANCHOR,             /* stage 2 */
       K_FIREBAT, K_SKULL, K_BELLOWS, K_WORM,                   /* stage 3 */
       K_MOTH, K_LANTERN, K_DARTER, K_LOTUS,                  /* stage 4 */
       K_TORTOISE, K_COBRA, K_LION, K_HARPOONER, K_GOLEM,       /* on the ground */
       K_SHELLFISH, K_BAT, K_FISH, K_COURIER, K_HORNET, K_PORTER,
       K_BUNTING, K_CAR, K_SIGNAL, K_TENDER, K_KEEPER, K_ECHO,
       K_CRAB, K_ANGLER, K_EEL, K_GALLEON, K_LADLE, K_FOUNDER, K_KOI, K_FOX,
       K_CANTOR, K_BELL, K_PRESS, K_QUEEN, K_COUPLER, K_ENGINE, K_PILOT, K_WARDEN,
       KINDS };
#define ON_GROUND(kind) ((kind) >= K_TORTOISE && (kind) <= K_GOLEM)
#define IS_BOSS(kind)   ((kind) >= K_CRAB)
#define GROUND   180        /* the terrace, where feet stand */
#define DECK     170        /* the same on a raft */
#define WALK     26         /* its speed, less 1/2: see step_ground */
enum { B_STAY, B_DRIFT, B_FOLLOW, B_SMOKE, B_RISE };

#define SHOTS    11
#define FOES     8
#define MOST_FOES 4         /* at once: more do not fit in a frame */
#define ENTER_FRAMES 72     /* of a boss */
#define BOSS_SHOTS 7        /* a boss takes most of the frame time */
#define ORBS     6
#define BLASTS   8
#define STREAMS  4

#define MAX_LEVEL   5
#if SPR_BANK - SPR_BOLT != MAX_LEVEL || SPR_BEAM - SPR_BANK != 2 * MAX_LEVEL || \
    SPR_PLUME - SPR_BEAM != 2 * MAX_LEVEL || SPR_SPEED - SPR_PLUME != 2 * (MAX_LEVEL - 1)
#error The bolt, ricochet, lance and missile trail must cover every rank
#endif
#define MAX_SPEED   5
/* Three marks. An immediate pickup at 61 s in the City must survive
 * the warning and entrance and cover the Crab's first volleys. */
#define SHIELD_TICK (g_stage == 0 ? 7 * 70 : 4 * 70)
#define SHIELD_TIME (3 * SHIELD_TICK)
#define SHIELD_WARNING (2 * 70)
#define SAFE_FRAMES 130
#define SPARES 2                 /* in addition to the ship in flight */
#define CREDITS 3
#define START_BOMBS 2
#define MAX_BOMBS 3
#define BOMB_OPEN 17                /* sixteen ticks of flight */
#define BOMB_PULSE (BOMB_OPEN + 3)
#define BOMB_END (BOMB_PULSE + 26)
#define CONTINUE_FRAMES (10 * 70)
#define BOSS_AID_FIRST (4 * 70)
#define BOSS_AID_GAP   (6 * 70)
#define IMPACT_Y GROUND
#define LANDING_Y (IMPACT_Y - 6)       /* clearance under the keel */
#define IMPACT_FRAMES (9 * 4)
/* The HUD and score table show one point per ten internal units. */
#define FIRST_LIFE (2500UL * 10)
#define NEXT_LIFE  (5000UL * 10)

#define PUFFS    2          /* bright exhaust and one fading ember */
typedef struct {
    int16_t x, y, vx, vy;
    uint8_t kind, angle, rank, high;   /* launch state survives weapon changes */
    struct { int16_t x, y; } trail[PUFFS];  /* where a missile was, last first */
} shot_t;
typedef struct {
    int16_t x, y, home, vx, vy;
    uint16_t hp, age;
    uint8_t kind, half_w, half_h;
    uint8_t dying;                      /* frames left of a boss's end */
} foe_t;
enum { O_EMPTY, O_PINK, O_MORTAR, O_CINDER, O_SKIMMER, O_HARPOON,
       O_SPLITTER, O_SHARD, O_WISP, O_FIN, O_VOLT, O_SAW, O_PETAL,
       O_CHIME, O_POLLEN, O_ROCKET, O_PRISM, ROUND_COUNT };
typedef struct { int16_t x, y, vx, vy; uint8_t live, age; } orb_t;
typedef struct {
    int16_t x, y;
    uint16_t first;
    uint8_t live, age, last, slow, move;
} blast_t;
typedef struct { uint8_t kind, left, gap, wait, y; } stream_t;

static shot_t g_shots[SHOTS];
static foe_t g_foes[FOES];
static orb_t g_orbs[ORBS];
static blast_t g_blasts[BLASTS];
static stream_t g_streams[STREAMS];
static struct {
    int16_t x, y;
    uint8_t live, aid;                 /* live is the kind plus one */
} g_gift;
static struct { uint16_t wait; uint8_t left; } g_boss_aid;
static struct { int16_t x, y; uint8_t name, left; } g_label;

static uint8_t g_weapon, g_pods, g_lives, g_safe, g_speed;
static uint8_t g_rank[WEAPONS];      /* 0 is locked. The Skip Shot starts at 1. */
#define ACTIVE_RANK (g_rank[g_weapon])
static uint16_t g_shield;              /* remaining frames, spent in one hit */
static uint8_t g_beam, g_reload, g_volley, g_next_gift;
static uint8_t g_glow;                  /* frames that the whole shield shows */
static int16_t g_x, g_y;
static uint8_t g_bank, g_jet;           /* 0 to LEAN: climbs to dives, slow to fast */
static uint8_t g_burst;                 /* frames left of a pick-up's burst */
static uint8_t g_kick;                  /* frames left of the gun's recoil */
#define LEAN 16
#if SPR_HERO_MIRROR - SPR_HERO != LEAN / 2 + 1 || SPR_GUN - SPR_HERO_MIRROR != LEAN / 2 + 1
#error The ship and its reflection need one pose per two steps of lean
#endif
#define LEFT 36                         /* room for the jet, not clipped */
#define KICK 6
static uint32_t g_score, g_next_life;
static uint8_t g_credits, g_one_up;
static uint8_t g_bombs;
static struct { int16_t x, y, vx, vy; uint8_t age; } g_bomb;
uint8_t g_ship_lost;
static uint16_t g_continue_time;
static struct {
    int16_t x, y, vx, vy;
    int16_t wing_x, wing_y;
    uint16_t approach_rate;
    uint8_t last, age, pose, impact, reach, wing, height, skid;
} g_wreck;
enum { BY_KEYS, BY_DEMO, BY_SCRIPT };   /* who steers */
static uint8_t g_pilot;
struct script g_script;

typedef void (*draw_t)(uint16_t sprite, int16_t x, int16_t y);

/*--- the stage ------------------------------------------------------------*/

enum { P_FLY, P_BOSS, P_CLEAR, P_OVER, P_FRONT, P_CROSS };

static uint8_t g_part;
static uint16_t g_clock;                /* stands still during a boss */
static uint16_t g_part_time;
static uint8_t g_wave_at;
static foe_t *g_boss;

/* A whole volley shares one expanding hit ring and one PCM voice.
 * Keep the impact in screen space, independent of movement or recoil. */
enum { HIT_NORMAL, HIT_TARGET, HIT_BANK };
static struct { int16_t x, y; uint8_t left; } g_strike;

/* A single set of cues shared by the last four crossings. */
static struct {
    int16_t lock, seal_y;
    uint8_t seal, chain, reward, lit, bank, pulse, phase, cars;
} g_late;

#define WARNING_FRAMES 170
#define CROSS_FRAMES 54
#define REACH_TITLE_START 21   /* let a cold start finish its first palette pass */

/* When, what, how many, frames between them, height (or place of a leap). */
typedef struct { uint16_t at; uint8_t kind, count, gap, y; } wave_t;

static const wave_t city_waves[] = {
    {   160, K_BEETLE,    3, 30,  50 }, {   420, K_BEETLE,    3, 30,  96 },
    {   640, K_JELLY,     2, 90,  70 }, {   860, K_DRAGONFLY, 2, 24,  40 },
    {   980, K_TORTOISE,  1,  1,   0 }, {  1080, K_BEETLE,    3, 28,  74 },
    {  1300, K_LEAPER,    3, 40, 230 }, {  1420, K_COBRA,     2, 90,   0 },
    {  1520, K_JELLY,     3, 70,  50 }, {  1640, K_DRAGONFLY, 2, 24,  90 },
    {  1760, K_TORTOISE,  1, 80,   0 }, {  1900, K_MASK,      1,  1,  60 },
    {  2040, K_LION,      1, 50,   0 }, {  2140, K_BEETLE,    3, 26, 104 },
    {  2380, K_LEAPER,    3, 34, 200 }, {  2460, K_COBRA,     2, 70,   0 },
    {  2560, K_DRAGONFLY, 2, 22,  60 }, {  2700, K_LION,      1, 44,   0 },
    {  2800, K_MASK,      1, 60,  44 }, {  3000, K_TORTOISE,  1, 70,   0 },
    {  3120, K_JELLY,     3, 60,  80 }, {  3300, K_BEETLE,    4, 26,  46 },
    {  3420, K_COBRA,     3, 60,   0 }, {  3560, K_LEAPER,    4, 30, 240 },
    {  3680, K_LION,      2, 40,   0 }, {  3780, K_DRAGONFLY, 3, 20,  84 },
    {  3940, K_TORTOISE,  1, 60,   0 }, {  4040, K_MASK,      1, 80,  76 },
    {  4240, K_BEETLE,    3, 24, 110 }, {  4340, K_LION,      1, 50,   0 },
    {  4460, K_JELLY,     3, 50,  56 }, {  4580, K_COBRA,     2, 60,   0 },
    {  4700, K_DRAGONFLY, 2, 20,  46 }, {  5100, K_CRAB,      1,  1, 104 },
    {  5320, K_DRAGONFLY, 2, 22,  70 }, {  5440, K_TORTOISE,  1, 70,   0 },
    {  5540, K_LEAPER,    4, 26, 220 }, {  5660, K_LION,      2, 40,   0 },
    {  5760, K_BEETLE,    4, 24,  60 }, {  5900, K_COBRA,     3, 60,   0 },
    {  6000, K_MASK,      1, 50,  52 }, {  6260, K_JELLY,     3, 50,  66 },
    {  6380, K_LION,      2, 36,   0 }, {  6480, K_DRAGONFLY, 3, 18, 100 },
    {  6620, K_TORTOISE,  2, 60,   0 }, {  6740, K_LEAPER,    5, 24, 250 },
    {  6960, K_BEETLE,    4, 22,  90 }, {  7080, K_COBRA,     3, 50,   0 },
    {  7200, K_MASK,      2, 60,  40 }, {  7340, K_LION,      2, 36,   0 },
    {  7540, K_DRAGONFLY, 3, 18,  50 }, {  7680, K_TORTOISE,  1, 60,   0 },
    {  7780, K_JELLY,     3, 44,  90 }, {  8000, K_BEETLE,    5, 22,  56 },
    {  8120, K_COBRA,     3, 50,   0 }, {  8260, K_LEAPER,    5, 22, 230 },
    {  8380, K_LION,      2, 34,   0 }, {  8500, K_MASK,      1, 40,  80 },
    {  8640, K_TORTOISE,  1, 60,   0 }, {  8760, K_DRAGONFLY, 4, 16,  70 },
    {  9020, K_BEETLE,    5, 20, 106 }, {  9160, K_COBRA,     3, 46,   0 },
    {  9280, K_JELLY,     4, 40,  60 }, {  9400, K_LION,      2, 30,   0 },
    {  9500, K_MASK,      2, 50,  50 }, {  9660, K_TORTOISE,  2, 56,   0 },
    {  9800, K_LEAPER,    6, 20, 220 }, {  9920, K_LION,      2, 34,   0 },
    { 10040, K_DRAGONFLY, 5, 16,  44 }, { 10180, K_COBRA,     3, 46,   0 },
    { 10300, K_BEETLE,    5, 20,  80 }, { 10800, K_ANGLER,    1,  1,  66 }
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
    {  3520, K_SKULL,     1,  1,  46 },
    {  3600, K_WORM,      3, 70, 200 }, {  3860, K_SKULL,     4, 34,  60 },
    {  4060, K_GOLEM,     2, 70,   0 }, {  4240, K_FIREBAT,   7, 14,  70 },
    {  4700, K_LADLE,     1,  1,  64 },
    {  4900, K_FIREBAT,   5, 16,  90 }, {  5060, K_WORM,      2, 60, 230 },
    {  5240, K_SKULL,     4, 34,  50 }, {  5440, K_GOLEM,     2, 100,  0 },
    {  5600, K_BELLOWS,   2, 90, 100 }, {  5840, K_FIREBAT,   7, 13,  60 },
    {  6000, K_WORM,      3, 60, 180 }, {  6240, K_SKULL,     5, 30,  80 },
    {  6440, K_GOLEM,     2, 100,  0 }, {  6660, K_FIREBAT,   7, 12, 100 },
    {  6760, K_SKULL,     1,  1,  42 },
    {  6820, K_BELLOWS,   2, 80,  60 }, {  7040, K_WORM,      3, 50, 210 },
    {  7260, K_SKULL,     5, 28,  60 }, {  7460, K_FIREBAT,   8, 12,  76 },
    {  7620, K_GOLEM,     2, 110,  0 }, {  7940, K_WORM,      3, 60, 230 },
    {  8080, K_SKULL,     6, 26,  90 }, {  8280, K_BELLOWS,   2, 70,  80 },
    {  8480, K_FIREBAT,   8, 11,  56 }, {  8640, K_GOLEM,     2, 104,  0 },
    {  8740, K_FIREBAT,   3, 21,  52 },
    {  8840, K_WORM,      4, 44, 200 }, {  9080, K_SKULL,     6, 24,  70 },
    {  9280, K_FIREBAT,   8, 11,  96 }, {  9800, K_FOUNDER,   1,  1,  98 }
};

/* Teach the flight paths in pairs, then cross them over the lotus beds.
 * The last stream of each half has room to leave before the warning. */
static const wave_t moon_waves[] = {
    {  180, K_MOTH,    4, 25,  45 }, {  425, K_MOTH,    4, 25, 100 },
    {  700, K_LOTUS,   2, 92, 136 }, {  806, K_DARTER,  3, 38,  46 },
    { 1100, K_LANTERN, 2, 84,  78 }, { 1240, K_MOTH,    4, 30,  44 },
    { 1410, K_LOTUS,   1,  1, 136 },
    { 1520, K_DARTER,  3, 32, 112 }, { 1700, K_DARTER,  3, 32,  38 },
    { 1940, K_LOTUS,   3, 72, 136 }, { 2080, K_LANTERN, 2, 90,  46 },
    { 2430, K_MOTH,    6, 22,  86 }, { 2650, K_DARTER,  3, 30, 114 },
    { 2750, K_MOTH,    3, 26,  38 },
    { 2870, K_LANTERN, 2, 74,  60 }, { 3010, K_LOTUS,   2, 90, 136 },
    { 3280, K_MOTH,    4, 25, 112 }, { 3410, K_DARTER,  3, 34,  42 },
    { 3680, K_LOTUS,   2, 80, 136 }, { 3800, K_MOTH,    5, 28,  56 },
    { 3920, K_DARTER,  3, 32, 114 },
    { 4070, K_LANTERN, 2, 84,  92 }, { 4200, K_DARTER,  4, 36,  34 },
    { 4750, K_KOI,     1,  1,  83 },

    { 4920, K_MOTH,    5, 26,  66 }, { 5150, K_LOTUS,   2, 90, 136 },
    { 5250, K_DARTER,  4, 28,  40 }, { 5480, K_LANTERN, 3, 72,  92 },
    { 5580, K_DARTER,  3, 30,  46 },
    { 5700, K_MOTH,    4, 28,  48 }, { 5940, K_DARTER,  4, 33, 118 },
    { 6140, K_LOTUS,   3, 75, 136 }, { 6250, K_MOTH,    4, 25,  65 },
    { 6500, K_LANTERN, 2, 80,  46 }, { 6630, K_DARTER,  4, 34, 112 },
    { 6740, K_MOTH,    3, 25,  48 },
    { 6890, K_MOTH,    6, 24,  94 }, { 7090, K_LOTUS,   3, 64, 136 },
    { 7200, K_LANTERN, 2, 78,  65 }, { 7510, K_DARTER,  4, 32,  43 },
    { 7590, K_LOTUS,   1,  1, 136 },
    { 7640, K_DARTER,  4, 32, 118 }, { 7910, K_MOTH,    6, 25,  88 },
    { 8120, K_LOTUS,   3, 70, 136 }, { 8230, K_LANTERN, 2, 70,  50 },
    { 8520, K_DARTER,  4, 34, 118 }, { 8690, K_MOTH,    6, 25,  42 },
    { 8810, K_DARTER,  4, 28, 118 },
    { 8960, K_LANTERN, 2, 72,  94 }, { 9120, K_LOTUS,   2, 80, 136 },
    { 9370, K_DARTER,  5, 32,  40 }, { 9900, K_FOX,     1,  1,  82 }
};

#include "late_waves.inc"

/* `light` says when the second to the fourth palette come. */
static const struct {
    const wave_t *waves;
    uint8_t count;
    uint16_t light[3];
    uint8_t lake;                       /* see set_lake() */
    const char *name, *reach;
} stages[STAGES] = {
    { city_waves, sizeof(city_waves) / sizeof(wave_t), { 2400, 4400, 8400 }, STILL,
      "THE DROWNED CITY", "THE SKY LOCK" },
    { storm_waves, sizeof(storm_waves) / sizeof(wave_t), { 2600, 4860, 9900 },
      HIGH_SEA, "THE STORM FLEET", "THE BONEYARD" },
    { furnace_waves, sizeof(furnace_waves) / sizeof(wave_t),
      { 2400, 4660, 9500 }, LAVA, "THE FURNACE", "HEART OF IRON" },
    { moon_waves, sizeof(moon_waves) / sizeof(wave_t),
      { 2350, 4640, 9580 }, STILL, "THE MOON GATE", "STARFALL" },
    { bell_waves, sizeof(bell_waves) / sizeof(wave_t),
      { 2180, 4630, LIFT_EXIT + 75 }, STILL, "THE DROWNED BELL", "THE SUNKEN NAVE" },
    { hive_waves, sizeof(hive_waves) / sizeof(wave_t),
      { 2650, 4860, 8940 }, STILL, "THE HONEY WAR", "THE ROYAL CELLS" },
    { express_waves, sizeof(express_waves) / sizeof(wave_t),
      { 2240, 4700, 8980 }, STILL, "BREAKWATER EXPRESS", "THE BROKEN VIADUCT" },
    { light_waves, sizeof(light_waves) / sizeof(wave_t),
      { 2540, 4610, 9190 }, STILL, "THE LAST LIGHT", "BLACK NOON" }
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

uint32_t game_scene(void)
{
    return (g_stage + (g_stage >= 3)) * STAGE_SCENE + g_clock;
}

/* Shared by continuous play and direct starts. The stage script owns
 * the boundaries, so the two scenery loaders always choose the same map. */
uint8_t game_passage(void)
{
    if (g_stage != 4 || !g_reach || g_clock >= LIFT_EXIT) return PANORAMA;
    return g_clock >= LIFT_GALLERY && g_clock < LIFT_ASCENT ? GALLERY : SHAFT;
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

static blast_t *blast(uint16_t first, uint8_t last, uint8_t slow, uint8_t move,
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
    if (SURFACE == LIFT_RAIL) {
        SPARK(x, F(LIFT_RAIL));
        return;
    }
    blast(stages[g_stage].lake == LAVA ? SPR_EMBER : SPR_SPLASH, 4, 2, B_DRIFT, x, F(SURFACE));
}

static void label(uint8_t name, int16_t x, int16_t y)
{
    if (name == G_POWER && ACTIVE_RANK >= 4)
        name = (ACTIVE_RANK == 4 ? G_FOUR : G_FIVE) + g_weapon;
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
        s->rank = ACTIVE_RANK;
        s->high = vy < 0;
        s->x = x;
        s->y = y;
        s->vx = vx;
        s->vy = vy;
        s->angle = vy < 0 ? 24 : 232;   /* 1/256 turns, up is + */
        s->trail[0].x = s->trail[1].x = 0;      /* no smoke */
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
    /* Ticks between volleys at 70 Hz, in weapon order. */
    static const uint8_t reload[WEAPONS][MAX_LEVEL] = {
        { 16, 13, 11, 10,  9 },  /* Skip */
        { 15, 13, 12, 11, 10 },  /* Fan */
        {  0,  0,  0,  0,  0 },  /* continuous lance */
        { 19, 17, 15, 13, 12 }   /* Homing */
    };
    int16_t x = g_x + F(20), y = g_y + F(4);
    uint8_t i;

    if (g_weapon == G_LANCE) {
        g_beam = ACTIVE_RANK;
        if (!(g_time & 7)) effect(FX_LANCE);
        /* Beside the beam and a boss there is no time for more shots. */
        if (g_pods && !g_boss && !(g_time % 20)) {
            for (i = 0; i < g_pods; i++) {
                pod_place(i, &x, &y);
                shoot(S_POD, x, y, 112, 0);
            }
        }
        return;
    }
    if (g_reload) return;
    g_reload = reload[g_weapon][ACTIVE_RANK - 1];
    g_volley++;
    g_kick = KICK;
    /* Keep the same sprite budget even at full power. Fire the aimed
     * bolt first, then the spread. Pods use only the remaining slots. */
    shoot(S_BOLT, x, y, ACTIVE_RANK >= 4 ? 128 : 112, 0);
    switch (g_weapon) {
    case G_HOMING:
        shoot(S_MISSILE, g_x, g_y + F(5), 40, g_volley & 1 ? 24 : -24);
        if (ACTIVE_RANK > 1) {
            shoot(S_MISSILE, g_x, g_y - F(5), 40, g_volley & 1 ? -24 : 24);
        }
        if (ACTIVE_RANK == 5 && (g_volley & 1))
            shoot(S_MISSILE, g_x + F(12), g_y, 64, 0);
        effect(FX_MISSILE);
        break;
    case G_FAN:
        if (ACTIVE_RANK == 1) {
            shoot(S_SKIP, x, y, 96, g_volley & 1 ? 48 : -48);
        } else {
            shoot(S_SKIP, x, y, 96, -48);
            shoot(S_SKIP, x, y, 96, 48);
            if (ACTIVE_RANK == 3) shoot(S_SKIP, x, y, 108, g_volley & 1 ? 24 : -24);
            if (ACTIVE_RANK >= 4) {
                shoot(S_SKIP, x, y, 112, -24);
                shoot(S_SKIP, x, y, 112, 24);
            }
            if (ACTIVE_RANK == 5) {
                shoot(S_SKIP, x, y, 88, -76);
                shoot(S_SKIP, x, y, 88, 76);
            }
        }
        effect(FX_SHOT);
        break;
    default:
        /* Add one ricochet every four volleys, then every two, then every volley. */
        if (ACTIVE_RANK >= 3 || !(g_volley & (ACTIVE_RANK == 1 ? 3 : 1)))
            shoot(S_SKIP, x, y, 96, 48);
        /* The second, steeper bank reaches the water first. The two
         * paths cross and sweep back up through different heights. */
        if (ACTIVE_RANK == 5 || (ACTIVE_RANK == 4 && (g_volley & 1)))
            shoot(S_SKIP, x, y, 88, 80);
        effect(FX_SHOT);
    }
    if (g_volley & 1) {
        for (i = 0; i < g_pods; i++) {
            pod_place(i, &x, &y);
            shoot(S_POD, x, y, 112, 0);
        }
    }
}

/*--- enemies --------------------------------------------------------------*/

static orb_t *fire_round(uint8_t kind, int16_t x, int16_t y, int16_t vx, int16_t vy)
{
    orb_t *o = g_orbs;
    uint8_t k;

    for (k = 0; k < ORBS; k++, o++) {
        if (o->live) continue;
        o->live = kind;
        o->age = 0;
        o->x = x;
        o->y = y;
        o->vx = vx;
        o->vy = vy;
        return o;
    }
    return 0;
}

static void orb(int16_t x, int16_t y, int16_t vx, int16_t vy)
{
    fire_round(O_PINK, x, y, vx, vy);
}

/* A skimmer needs room for its first dive. */
static void skimmer(int16_t x, int16_t y)
{
    if (x > g_x + F(64) && y < F(SURFACE))
        fire_round(O_SKIMMER, x, y, -35, 25);
}

static void aim_round(uint8_t kind, int16_t x, int16_t y)
{
    /* Lock the lane at launch. Pixel deltas keep the product in 16 bits.
     * Cap the slope and leave a gap if the ship is already alongside. */
    int16_t dx = (g_x - x) >> 4, dy = (g_y - y) >> 4;
    int16_t distance = dx < 0 ? -dx : dx;
    int16_t speed = 32 + 3 * g_stage, vy;

    if (distance < 48) return;
    /* In the city the guns are sighted for a fixed range. */
    vy = !g_stage && !g_boss ? dy >> 2 : dy * speed / distance;
    if (vy > speed) vy = speed;
    if (vy < -speed) vy = -speed;
    fire_round(kind, x, y, dx < 0 ? -speed : speed, vy);
}

static void orb_at_player(int16_t x, int16_t y)
{
    aim_round(O_PINK, x, y);
}

/* Listed in kind order. The same values set the boss phase change and HUD. */
static const uint16_t health[KINDS] = {
    0, 2, 4, 2, 3, 9,     /* city */
    3, 6, 9, 9, 10,       /* storm */
    4, 6, 12, 12,         /* furnace */
    3, 10, 5, 12,         /* moon */
    7, 6, 5, 10, 12,      /* ground */
    8, 3, 5, 6, 9, 4,    /* the nave and the hive */
    4, 17, 7, 9, 9, 5,   /* the railway and the harbour */
    420, 510, 450, 685, 690, 870, 735, 1020,
    740, 1020, 760, 1060, 790, 1090, 810, 1120
};

static uint8_t second_phase(const foe_t *f)
{
    return f->hp <= health[f->kind] / 2;
}

static uint8_t g_special;
static int16_t g_mark;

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
        } else g_special = 36;
    }
    if (f->dying) return;
    if (f->y < F(110) && f->age % 26 == 0) {
        orb_at_player(f->x - F(16), f->y + F(2));
        if (second_phase(f) && f->x > g_x + F(64)) {
            fire_round(O_VOLT, f->x - F(16), f->y + F(2), -36, f->y < g_y ? -10 : 10);
        }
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

/* Centres in sixteenths, relative to the lock. Drawing, shots, aiming
 * and contact must all see the same two engines, including during recoil. */
static struct { int16_t dx[2], dy[2]; } g_cars;
static uint8_t car_hit(const foe_t *f, int16_t x, int16_t y, uint8_t beam)
{
    uint8_t i;
    for (i = 0; i < 2; i++) {
        int16_t cx = f->x - g_cars.dx[i];
        int16_t cy = f->y + F(i ? 10 : -38) + g_cars.dy[i];
        if ((beam ? x < cx : within(x, cx, 40)) && within(y, cy + F(2), 16))
            return 1;
    }
    /* The lock is solid only while the cars are connected. */
    return !g_cars.dy[0] && (beam ? x < f->x : within(x, f->x - F(18), 11)) &&
           within(y, f->y - F(4), 12);
}

static foe_t *spawn(uint8_t kind, uint8_t place)
{
    static const uint8_t half_w[KINDS] = {
        0, 17, 12, 20, 18, 14, 18, 19, 14, 11, 14, 18, 13, 18, 16, 13, 10, 14, 15, 18, 11, 18,
        19, 14, 12, 11, 12, 11, 12, 11, 11, 16, 11, 12, 12, 11,
        48, 46, 17, 54, 50, 40, 48, 36, 34, 36, 38, 36, 39, 43, 26, 34
    };
    static const uint8_t half_h[KINDS] = {
        0, 13, 17, 9, 9, 17, 8, 10, 16, 13, 17, 10, 13, 15, 14, 8, 13, 6, 10, 15, 17, 14,
        15, 18, 11, 8, 9, 9, 9, 8, 8, 12, 11, 10, 10, 8,
        40, 32, 13, 40, 38, 44, 30, 39, 31, 31, 34, 32, 30, 32, 19, 30
    };
    foe_t *f = g_foes;
    uint8_t i;

    for (i = 0; i < FOES; i++, f++) {
        if (f->kind) continue;
        memset(f, 0, sizeof(*f));
        f->kind = kind;
        f->x = F(346);
        f->y = f->home = F(place);
        f->hp = health[kind];
        f->half_w = half_w[kind];
        f->half_h = half_h[kind];
        if (IS_BOSS(kind)) {
            g_special = 0;
            if (kind == K_COUPLER) memset(&g_cars, 0, sizeof(g_cars));
        }
        if (kind == K_TENDER) {
            uint8_t j;
            for (j = 0; j < FOES; j++)
                if (g_foes + j != f && g_foes[j].kind == K_TENDER) f->vx = 1;
        } else if (kind == K_EEL) {
            f->x = F(270);
            eel_start(f);
            g_boss = f;
        } else if (IS_BOSS(kind)) {
            if (kind >= K_CANTOR) {
                uint8_t cars = g_late.cars;
                memset(&g_late, 0, sizeof(g_late));
                g_late.cars = cars;
            }
            f->x = kind == K_WARDEN ? F(237) : F(246);
            f->vx = ENTER_FRAMES;
            g_boss = f;
        } else if (kind == K_BUOY) {    /* f->y is its middle */
            f->y = f->home = F(SURFACE - 14);
        } else if (kind == K_ANCHOR) {
            f->x = F(place) + (random16() & 0x3FF);
            f->y = F(SURFACE + 12);
            f->vx = -20;
            f->vy = -84;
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

/* Four chances before the midboss, its reward, then two more on the far side. */
static uint16_t gift_times[] = { 0, 30 * 70, 45 * 70, 61 * 70, 90 * 70, 118 * 70 };
#define GIFT_AT(i) (gift_times[i])
#define ROUTE_GIFTS (sizeof(gift_times) / sizeof(gift_times[0]))
#define G_RESUPPLY 255                /* resolved to a real gem before drawing */
/* Only the first kill awards a pod before the Crab. The crossing
 * reward supplies the second, or replaces one lost during the fight. */
#define POD_LIMIT 2
static const uint8_t rewards[STAGES][ROUTE_GIFTS + 1] = {
    /* First kill (City) or 11s, 30s, 45s, 61s, 90s, 118s, midboss with all pods */
    { G_POD,    G_SKIP,   G_FAN,    G_SHIELD, G_HOMING, G_RESUPPLY, G_FAN   },
    { G_LANCE,  G_POD,    G_HOMING, G_SHIELD, G_FAN,    G_RESUPPLY, G_LANCE },
    { G_HOMING, G_LANCE,  G_HOMING, G_SHIELD, G_HOMING, G_RESUPPLY, G_POD   },
    { G_FAN,    G_HOMING, G_SKIP,   G_SHIELD, G_LANCE,  G_RESUPPLY, G_POD   },
    { G_SKIP,   G_FAN,    G_SKIP,   G_SHIELD, G_LANCE,  G_RESUPPLY, G_POD   },
    { G_LANCE,  G_HOMING, G_LANCE,  G_SHIELD, G_FAN,    G_RESUPPLY, G_SKIP  },
    { G_SKIP,   G_LANCE,  G_FAN,    G_SHIELD, G_SKIP,   G_RESUPPLY, G_FAN   },
    { G_HOMING, G_SKIP,   G_HOMING, G_SHIELD, G_SKIP,   G_RESUPPLY, G_POD   }
};

/* Recover missed weapon debuts before replacing a lost pod. */
static uint8_t resupply(void)
{
    /* This last drop is always beyond the midboss. Homing is already
     * available in the Sky Lock, Lance arrives in the Storm Fleet. */
    if (!g_rank[G_FAN]) return G_FAN;
    if (g_stage && !g_rank[G_LANCE]) return G_LANCE;
    if (!g_rank[G_HOMING]) return G_HOMING;
    if (g_pods < POD_LIMIT) return G_POD;
    return g_weapon;
}

/* Crossing into a new region raises the ceiling. The next gem still
 * has to be caught to earn that fourth or fifth rank. */
static uint8_t rank_limit(void)
{
    return g_stage < 2 ? 3 : g_stage < 4 ? 4 : MAX_LEVEL;
}

static void drop_gift(uint8_t slot, int16_t x, int16_t y)
{
    uint8_t kind = rewards[g_stage][slot];
    uint8_t limit = rank_limit();

    /* Every midboss gives another chance at a missed or lost pod. */
    if (slot == ROUTE_GIFTS && g_pods < POD_LIMIT) kind = G_POD;
    else if (kind == G_RESUPPLY) kind = resupply();
    /* A full item can repair an earned gun after a death. Never unlock
     * an unseen weapon early. With a full rack the gem is worth points. */
    if ((kind == G_POD && g_pods >= POD_LIMIT) ||
        (kind < WEAPONS && g_rank[kind] >= limit)) {
        uint8_t i;
        for (i = 0; i < WEAPONS; i++) {
            if (g_rank[i] && g_rank[i] < limit) {
                kind = i;
                break;
            }
        }
    }
    /* Leave room for a full climb after a point-blank kill. */
    if (x < g_x + F(72)) x = g_x + F(72);
    game_gift(kind, x > F(300) ? F(300) : x,
              y < F(24) ? F(24) : y > F(136) ? F(136) : y);
}

/* Check only when scoring. Even the largest bonus crosses at most one mark. */
static void add_score(uint16_t points)
{
    g_score += points;
    if (g_score >= g_next_life && g_pilot == BY_KEYS && g_part != P_OVER) {
        g_next_life += NEXT_LIFE;
        g_lives++;
        g_one_up = 105;
        effect(FX_PICKUP);
    }
}

static void hurt(foe_t *f, uint8_t amount, int16_t x, int16_t y, uint8_t hit)
{
    /* A lance also has to wait for the full entrance. */
    if (f->dying || (IS_BOSS(f->kind) && f->vx)) return;
    /* Let the first courier and hornet demonstrate the seal, even to a
     * pilot arriving with a full rack. The first shot breaks their guard. */
    if ((f->kind == K_COURIER || f->kind == K_HORNET) && g_clock < 400 && f->age <= 84)
        return;
    if (IS_BOSS(f->kind) && hit != HIT_NORMAL) {
        /* Let the ring finish under continuous lance or pod fire.
         * A precise ricochet always gets its own, correctly placed hit. */
        if (!g_strike.left || hit == HIT_BANK) {
            g_strike.left = 6;
            g_strike.x = x >> 4;
            g_strike.y = y >> 4;
            effect(FX_STRIKE);
        }
    } else if (f->hp > amount) {
        SPARK(x, y);
        effect(FX_HIT);
    }
    if (f->hp > amount) {
        f->hp -= amount;
        return;
    }
    if (IS_BOSS(f->kind)) {
        f->hp = 0;
        f->dying = 150;
        add_score(5000);
        memset(g_orbs, 0, sizeof(g_orbs));
        return;
    }
    add_score(f->kind == K_MASK || f->kind == K_SQUALL ? 400 : ON_GROUND(f->kind) ? 250 : 150);
    if (f->kind == K_DRAGONFLY || f->kind == K_LEAPER ||
        f->kind == K_PETREL || f->kind == K_FIREBAT || f->kind == K_SKULL) {
        SMALL_BLAST(f->x, f->y);
    } else {
        BIG_BLAST(f->x, f->y);
    }
    effect(FX_BOOM);
    if (g_part == P_FLY && !g_gift.live && g_next_gift < ROUTE_GIFTS &&
        g_clock >= GIFT_AT(g_next_gift)) {
        /* If a wave escaped, only offer the most recent drop. */
        do { g_next_gift++; }
        while (g_next_gift < ROUTE_GIFTS && g_clock >= GIFT_AT(g_next_gift));
        drop_gift(g_next_gift - 1, f->x, f->y);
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
        /* Don't collide with pieces that haven't appeared yet. */
        if (IS_BOSS(f->kind) && f->vx) continue;
        if (f->kind == K_COUPLER) {
            if (!f->dying && car_hit(f, x, y, 0)) return f;
            continue;
        }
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
static uint8_t exposure(const foe_t *f, uint8_t t)
{
    if (f->dying || (f->kind >= K_CANTOR && g_late.reward)) return 2;
    if (t < 70) return 0;
    return t < 84 || t > 146 ? 1 : 2;
}

static uint8_t boss_pose(const foe_t *f)
{
    return exposure(f, (uint8_t)(f->age % 160));
}

/* A broadside from the four guns, one after the other, then aimed fire from
 * the figurehead. Lightning gives the signal. */
static void step_galleon(foe_t *f, uint8_t t)
{
    if (t == 76) lightning();
    if (t >= 90 && t < 138 && t % 12 == 6) {
        uint8_t gun = (uint8_t)((t - 90) / 12);
        int16_t x = f->x - F(16) + F(17) * gun, y = f->y + F(20);
        fire_round(O_HARPOON, x, y, -58, (int16_t)gun * 12 - 36);
        /* At half strength fan the first two guns out towards the deck. */
        if (second_phase(f) && gun < 2) skimmer(x, y);
        else if (gun & 1) orb(x, y, -30, (int16_t)gun * 9 - 40);
        effect(FX_BOOM);
    }
    if (t == 20 || t == 36 || t == 52) aim_round(t == 36 ? O_VOLT : O_PINK, f->x - F(46), f->y);
}

/* A lump of lava that falls back into the lake. */
static void lava(int16_t x, int16_t y, int16_t vx, int16_t vy)
{
    fire_round(O_CINDER, x, y, vx, vy);
}

/* It swings over the lake on its chain, and pours where it is. */
static void step_ladle(foe_t *f, uint8_t t)
{
    f->x = F(226) + SIN((uint8_t)(f->age * 2 / 3) + 64) * 2 + F(4);
    if (t >= 88 && t < 142 && t % 11 == 0) {
        if (second_phase(f) && (t == 88 || t == 132)) {
            lava(f->x - F(54), f->y + F(14), -38, -40);
        } else {
            lava(f->x - F(54), f->y + F(14), -(int16_t)(random16() & 31), 0);
        }
        effect(FX_SPLASH);
    }
    if (t == 24) orb_at_player(f->x - F(48), f->y + F(6));
    if (t == 44) fire_round(O_SAW, f->x - F(48), f->y + F(6), -18, 12);
}

/* Its hammer makes the furnace erupt: lava rises from the lake. */
static void step_founder(foe_t *f, uint8_t t)
{
    if (t == 69 || t == 85) {
        int8_t k;
        if (t == 85) {
            lightning();
            effect(FX_BLAST);
        }
        /* Mark each vent while the hammer rises. In the second phase
         * the jets lean into the gaps between neighbouring vents. */
        for (k = 0; k < 5; k++) {
            int16_t x = F(34) + F(44) * k;
            if (t == 69) blast(SPR_GLINT, 4, 2, B_STAY, x, F(SURFACE));
            else lava(x, F(SURFACE + 6), second_phase(f) ? (k & 1 ? -6 : 6) : 0,
                      -76 - (random16() & 15));
        }
    }
    if (t == 30 || t == 46 || t == 62) orb_at_player(f->x - F(4), f->y - F(18));
    if (t == 118) {                     /* sparks from the beard */
        int8_t v;
        for (v = -2; v <= 2; v++)
            fire_round(v ? O_SHARD : O_SPLITTER, f->x - F(6), f->y - F(6), -32, v * 9);
    }
}

/* Both open on beat 84. The carp combs the lake with a fan from
 * its mouth. The fox traps a lane between its bells, then sweeps it. */
static void step_guardian(foe_t *f, uint8_t t)
{
    int16_t x, y;
    int8_t i;

    if (f->kind == K_KOI) {
        f->x = F(232) + SIN((f->age >> 1) + 64) * 2;
        f->y = f->home + SIN(f->age * 2) * 4;
        x = f->x - F(55);
        y = f->y + F(9);
        if (t == 26 || t == 46 || (t == 66 && second_phase(f))) orb_at_player(x, y);
        if (t == 90 || t == 134) {
            for (i = -1; i <= 0; i++) fire_round(O_PETAL, x, y, -38, i * 54 + (t == 90 ? 28 : 18));
            skimmer(x, y);
            effect(FX_MISSILE);
        }
    } else {
        f->x = F(238) + SIN(f->age + 64);
        f->y = f->home + SIN(f->age) * 3;
        x = f->x - F(45);
        y = f->y + F(29);
        if (t == 12 || t == 35) {
            fire_round(O_WISP, x, y, -35, -5);
            orb(x, y, -35, -22);
        }
        if (t == 54 && second_phase(f)) {
            /* The far bell takes aim just before the sweep. */
            fire_round(O_WISP, f->x + F(45), y, -38, -7);
        }
        if (t >= 88 && t <= 143 && (t - 88) % 11 == 0) {
            i = (int8_t)((t - 88) / 11);
            fire_round(O_PETAL, f->x, f->y - F(23), -43, (f->age / 160 & 1) ? 46 - 14*i : 14*i - 24);
        }
    }
}

#include "late_actions.inc"
#include "signatures.inc"

static void step_boss(foe_t *f)
{
    uint8_t t = (uint8_t)(f->age % 160);

    if (f->kind == K_EEL) {
        step_eel(f);
        tail_discharge(f);
    }

    if (f->dying) {
        if (f->kind != K_EEL) f->x -= 4;
        if (f->kind != K_ANGLER && f->kind != K_LADLE && f->kind != K_EEL &&
            f->kind != K_ENGINE && f->kind != K_PILOT) f->y += 2;
        if (f->dying % 9 == 0) {
            int16_t x = f->x, y = f->y;
            if (f->kind == K_COUPLER) {
                uint8_t car = f->dying & 1;
                x -= g_cars.dx[car];
                y += F(car ? 10 : -38) + g_cars.dy[car];
            }
            SMALL_BLAST(x + F((int16_t)(random16() & 63) - 32),
                        y + F((int16_t)(random16() & 47) - 24));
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
            if (f->kind != K_ANGLER && f->kind != K_LADLE) splash(x);
            effect(f->vx % 2 ? FX_MISSILE : FX_SPLASH);
        }
        if (!f->vx) effect(FX_ROAR);
        return;
    }
    if (t == 84) effect(FX_ROAR);
    if (t == 1) g_special = (f->age / 160 & 3) == 1;
    if (!t) g_special = 0;
    if (g_special) {
        signature(f, t);
        return;
    }
    if (f->kind >= K_CANTOR) {
        step_late_boss(f, t);
        return;
    }
    f->y = f->home + (SIN(f->age) >> 1) *
                     (f->kind == K_ANGLER ? 6 : f->kind == K_LADLE ? 3 :
                      f->kind == K_GALLEON ? 1 : 0);
    if (f->kind == K_CRAB) f->x = F(230) + SIN((f->age >> 1) + 64) * 2;
    if (f->kind == K_KOI || f->kind == K_FOX) {
        step_guardian(f, t);
        return;
    }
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
    if (f->kind == K_CRAB) {
        /* The claw throws fans, then single aimed shots. */
        if (t == 96 || t == 120) {
            int8_t v;
            for (v = -2; v <= 1; v++) {
                int16_t vy = v * 11 - 4;
                if (second_phase(f) && t == 120) vy += 9;
                if (v == 1) skimmer(f->x - F(42), f->y - F(10));
                else fire_round(v == -1 ? O_PINK : O_FIN, f->x - F(42), f->y - F(10), -30, vy);
            }
        }
        if (t == 30 || t == 50) orb_at_player(f->x - F(30), f->y);
    } else {
        if (t >= 90 && t <= 140 && t % 16 == 10) {
            aim_round(t & 16 ? O_FIN : O_PINK, f->x - F(34), f->y + F(10));
            if (second_phase(f)) {
                skimmer(f->x - F(34), f->y + F(10));
            }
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
    f->x -= WALK - (f->age & 1);
    switch (f->kind) {
    case K_TORTOISE:                    /* walks, stops and fires its mortar */
        if (f->age % 120 < 70) {
            f->x -= 6;
        } else if (f->age % 120 == 88 && f->x < F(312) && f->x > g_x) {
            fire_round(O_MORTAR, f->x - F(6), f->y - F(14), (g_x - f->x) >> 6, -58);
            SPARK(f->x - F(6), f->y - F(16));
            effect(FX_MISSILE);
        }
        break;
    case K_COBRA:
        if (f->age > 75 && f->age < 200 && f->age % 40 == 4) {
            int16_t vy = (g_y - f->y) >> 5;
            if (vy < -40) vy = -40;
            fire_round(O_FIN, f->x - F(8), f->y - F(9), g_x < f->x ? -30 : 30, vy);
        }
        break;
    case K_HARPOONER:                   /* drifts, aims and shoots high */
        f->x += WALK - 20;
        f->y = f->home + (SIN(f->age * 2) >> 3);
        if (f->age % 130 == 96 && f->x < F(312) && f->x > g_x) {
            int16_t vy = (g_y - f->y) >> 5;
            if (vy < -44) vy = -44;
            fire_round(O_HARPOON, f->x - F(14), f->y - F(16), -59, vy);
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
        case K_MOTH:                   /* an undulating ribbon */
            f->x -= 43;
            f->y = f->home + SIN(f->age * 3) * 3;
            if (f->age == 26) {
                if (f->home > F(90) && f->x > g_x + F(64))
                    fire_round(O_WISP, f->x, f->y, -34, -4);
                else aim_round(O_PETAL, f->x, f->y);
            }
            break;
        case K_LANTERN:                /* stop, blink, aim, drift off */
            f->x -= f->age < 52 ? 32 : f->age < 145 ? 6 : 29;
            f->y = f->home + SIN(f->age * 2) * 2;
            if (f->age == 100) orb_at_player(f->x, f->y);
            if ((f->age == 58 || f->age == 142) && f->x > g_x + F(64))
                fire_round(O_WISP, f->x, f->y, -32, 0);
            break;
        case K_DARTER:                 /* cross the lane, level out and dash */
            f->x -= f->age < 68 ? 34 : 64;
            if (f->age >= 32 && f->age < 68) {
                f->y += f->home < F(72) ? 32 : -32;
            }
            break;
        case K_LOTUS:                  /* fires up through the lower lane */
            f->x -= 20;
            f->y = f->home + (SIN(f->age * 3) >> 2);
            if (f->age % 84 == 48) {
                orb_at_player(f->x, f->y - F(9));
                fire_round(O_PETAL, f->x, f->y - F(9), -29, -39);
                fire_round(O_PETAL, f->x, f->y - F(9), -27, -56);
            }
            break;
        case K_BEETLE:
            f->x -= 26;
            f->y = f->home + SIN(f->age * 2) * 2;
            if (f->age == 60) {
                if (f->home > F(90)) skimmer(f->x, f->y);
                else orb_at_player(f->x, f->y);
            }
            break;
        case K_JELLY:
            f->x -= 13;
            f->y = f->home + SIN(f->age) * 3;
            if (f->age % 110 == 70) {
                if (f->age == 70) skimmer(f->x, f->y);
                else orb_at_player(f->x, f->y);
            }
            break;
        case K_DRAGONFLY:               /* dashes in, turns and climbs */
            f->x += f->vx;
            if (f->age > 44 && f->vx < 40) f->vx += 2;
            if (f->age > 44) f->vy += f->home < F(72) ? 1 : -1;
            f->y += f->vy >> 1;
            if (f->age == 58) aim_round(O_FIN, f->x, f->y);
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
            if (f->age == 48 && f->home > F(64)) aim_round(O_VOLT, f->x, f->y);
            break;
        case K_RAY:                     /* sails on its wings when it falls */
            f->x += f->vx;
            f->y += f->vy;
            if (f->vy < 14 && f->age & 1) f->vy += 3;
            if (f->vy > -3 && f->vy <= 0 && f->age & 1) {
                skimmer(f->x - F(12), f->y);
                fire_round(O_VOLT, f->x - F(12), f->y, -34, -8);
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
            if (f->age % 90 == 48) {
                if (f->age == 48 && f->x > g_x + F(64))
                    fire_round(O_HARPOON, f->x, f->y - F(14), -56, -18);
                else orb_at_player(f->x, f->y - F(14));
            }
            break;
        case K_ANCHOR:                  /* skips over the sea as a stone does */
            f->x += f->vx;
            f->y += f->vy;
            f->vy += 2;
            if (!f->vy && f->x > F(40)) {       /* at the top the chain flies */
                fire_round(O_HARPOON, f->x, f->y, -60, 0);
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
            f->x -= 36;
            if (f->age == 27 && f->x > g_x + F(64))
                fire_round(O_SPLITTER, f->x, f->y, -27, (g_y - f->y) >> 7);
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
                f->x -= 80;
            }
            break;
        case K_BELLOWS:                 /* its wind holds the ship back */
            f->x -= f->age < 50 ? 24 : 5;
            f->y = f->home + SIN(f->age * 2);
            if (f->age % 78 == 54) {
                fire_round(O_SAW, f->x - F(16), f->y, -22, -12);
                fire_round(O_SPLITTER, f->x - F(16), f->y, -28, 0);
                fire_round(O_SAW, f->x - F(16), f->y, -22, 12);
                effect(FX_SPLASH);
            }
            if (f->age % 78 > 48 && f->x > g_x && within(f->y, g_y, 34) &&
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
        case K_SQUALL:                  /* dances in circles */
            f->x += SIN(f->age * 3 + 64) / 4 - 13;
            f->y = f->home + SIN(f->age * 3) * 3;
            if (f->age % 84 == 50) {
                fire_round(O_VOLT, f->x, f->y, -30, -14);
                fire_round(O_HARPOON, f->x, f->y, -56, 0);
                fire_round(O_VOLT, f->x, f->y, -30, 14);
            }
            break;
        case K_MASK:
            if (f->age < 90) f->x -= 20;
            else if (f->age > 420) f->x -= 24;
            f->y = f->home + SIN(f->age * 2);
            if (f->age > 90 && f->age < 420 && f->age % 90 == 30) {
                fire_round(O_FIN, f->x, f->y + F(8), -32, -10);
                orb_at_player(f->x, f->y + F(8));
                fire_round(O_FIN, f->x, f->y + F(8), -32, 10);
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
            if (IS_BOSS(f->kind)) step_boss(f);
            else step_late_foe(f);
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

    /* Split the salvo across a formation. The high missile seeks its
     * upper edge while the other one still picks the nearest enemy. */
    for (k = 0; k < FOES; k++, e++) {
        if (!e->kind || e->dying || e->x >= F(330)) continue;
        if (!t || (s->rank >= 4 && s->high ? e->y < t->y : e->x < t->x)) t = e;
    }
    if (t) {
        int16_t tx = t->x, ty = t->y;
        int32_t cross;
        if (t->kind == K_COUPLER) {
            uint8_t lower = s->y > ty - F(14);
            tx -= g_cars.dx[lower];
            ty += F(lower ? 10 : -38) + g_cars.dy[lower];
        }
        cross = (int32_t)SIN(s->angle + 64) * (s->y - ty) -
                (int32_t)SIN(s->angle) * (tx - s->x);
        if (s->rank >= 4) s->angle += cross > 0 ? 7 : -7;
        else s->angle += cross > 0 ? 5 : -5;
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
            s->angle = 0;                    /* only a real bounce has this mark */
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
        if (s->kind == S_SKIP && !s->angle && g_stage >= 4 &&
            bank_shot(s)) continue;
        f = touched(s->x, s->y);
        if (!f) continue;
        /* A beetle's shell deflects straight fire. Skip shots hit its belly. */
        power = s->kind == S_MISSILE || (s->kind == S_BOLT && s->rank >= 4) ? 4 : 3;
        if (f->kind == K_BEETLE || f->kind == K_TORTOISE) {
            power = s->kind <= S_POD ? 1 : 4;
        } else if (f->kind == K_SHELLFISH) {
            power = s->kind == S_SKIP && !s->angle ? 8 : 1;
        } else if (f->kind == K_CAR && s->kind == S_SKIP && !s->angle && f->age <= 175) {
            power = 17;
            if (++g_late.cars == 3) add_score(1500);
            effect(FX_PICKUP);
        } else if (IS_BOSS(f->kind)) {
            /* The centre bolt rewards aiming even with the starter gun.
             * Pod fire and automatic tracking do less against armour. */
            static const uint8_t closed[] = { 0, 4, 1, 3, 2 };
            static const uint8_t open[]   = { 0, 7, 1, 5, 3 };
            if (!g_soft) power = s->kind == S_BOLT ? 2 : 1;
            else if (f->kind == K_EEL ? eel_open(f) : boss_pose(f) == 2)
                power = open[s->kind];
            else power = closed[s->kind];
            if (s->kind == S_BOLT && s->rank >= 4 && g_soft) power++;
        }
        hurt(f, power, s->x, s->y, g_soft ? HIT_TARGET : HIT_NORMAL);
        /* A Nova only punches through a kill. Consume the charge so the
         * second hit is a plain bolt, even if the player switches guns. */
        if (!f->kind && s->kind == S_BOLT && s->rank == 5) s->rank = 1;
        else s->kind = S_NONE;
    }
}

static void step_beam(void)
{
    foe_t *f = g_foes;
    uint8_t i;

    if (!g_beam || (g_time & 3)) return;
    for (i = 0; i < FOES; i++, f++) {
        if (f->kind && (f->kind == K_COUPLER ?
                car_hit(f, g_x, g_y + F(4), 1) :
                f->x > g_x && within(f->y, g_y + F(4),
                                     f->half_h + (g_beam > 3 ? g_beam - 2 : 0)))) {
            uint8_t power = g_beam;
            int16_t x;
            /* The extra strands overlap on armour. A twin adds one
             * point every other tick, plasma adds one every tick. */
            if (IS_BOSS(f->kind) && (g_beam == 5 || (g_beam == 4 && (g_time & 4))))
                power--;
            /* The eel only exposes its head briefly on each pass. */
            if (f->kind == K_EEL) power += eel_open(f) ? 5 : 2;
            else if (IS_BOSS(f->kind) && boss_pose(f) == 2) power += 2;
            x = f->x - F(f->half_w >> 1);
            if (f->kind == K_COUPLER) x -= g_cars.dx[g_y > f->y - F(14)];
            hurt(f, power, x, g_y + F(4), HIT_TARGET);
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
    add_score(500);
    if (kind == G_SHIELD) {
        g_shield = SHIELD_TIME;
        g_glow = 50;
    } else if (kind == G_SPEED) {
        if (g_speed < MAX_SPEED) g_speed++;
        else name = G_BONUS;
    } else if (kind == G_POD) {
        if (g_pods < POD_LIMIT) g_pods++;
        else name = G_BONUS;
    } else if (g_rank[kind] < rank_limit()) {
        g_weapon = kind;
        if (++g_rank[kind] > 1) name = G_POWER;
    } else name = G_BONUS;
    if (name == G_BONUS) {
        /* A full rack gives the pickup burst a single defensive pulse.
         * No lingering protection or extra effects in the sprite list. */
        uint8_t i;
        add_score(500);
        for (i = 0; i < ORBS; i++) {
            orb_t *o = g_orbs + i;
            int16_t dx, dy;
            if (!o->live) continue;
            dx = (o->x >> 4) - (g_x >> 4);
            dy = (o->y >> 4) - (g_y >> 4);
            /* Bound both products before the 16-bit multiplies. */
            if (dx >= -18 && dx <= 18 && dy >= -18 && dy <= 18 &&
                dx * dx + dy * dy <= 18 * 18) {
                o->live = O_EMPTY;
                add_score(100);
            }
        }
    }
    label(name, g_x, g_y - F(24));
}

static void game_over(void)
{
    g_ship_lost = 0;
    g_continue_time = 0;
    g_part = P_OVER;
    g_part_time = 0;
    music(TUNE_LOSE);
}

static void hit_player(void)
{
    int16_t room;
    if (g_safe || g_bomb.age || g_part >= P_CLEAR) return;
    if (g_shield) {
        g_shield = 0;
        g_glow = 0;
        g_safe = 30;
        effect(FX_SHIELD);
        return;
    }
    g_safe = SAFE_FRAMES;
    if (g_pilot != BY_KEYS) {
        BIG_BLAST(g_x, g_y);
        effect(FX_BLAST);
        return;
    }
    if (g_rank[g_weapon] > 1) g_rank[g_weapon]--;
    if (g_pods) g_pods--;
    /* Keep g_x and g_y as the continue point during the forced landing. */
    g_ship_lost = 1;
    g_wreck.last = !g_lives;
    if (g_lives) g_lives--;
    g_wreck.x = g_x;
    g_wreck.y = g_y;
    /* Scale the whole deceleration curve once. A hit while pulling
     * back shortens the glide without speeding up again in midair.
     * Reserve the last few pixels for the scrape. */
    room = (F(295) - g_x) / (F(240) / 256);
    g_wreck.reach = 224 + g_wreck.vx * 3 / 8;
    if (g_wreck.reach > room) g_wreck.reach = room;
    g_wreck.vy /= 4;
    g_wreck.pose = 0;
    g_wreck.age = g_wreck.impact = g_wreck.wing = g_wreck.skid = 0;
    memset(g_shots, 0, sizeof(g_shots));
    memset(g_orbs, 0, sizeof(g_orbs));
    memset(g_blasts, 0, sizeof(g_blasts));
    g_beam = g_label.left = g_burst = g_glow = g_kick = 0;
    effect(FX_BOOM);
}

static void step_wreck(void)
{
    const int8_t *tail;
    uint8_t t;
    const uint8_t *step;
    if (g_wreck.impact) {
        if (++g_wreck.impact <= IMPACT_FRAMES) return;
        if (!g_wreck.last) {
            g_ship_lost = 0;
            g_x = F(-30);
            g_y = F(80);
            g_bank = g_jet = LEAN / 2;
        } else if (g_credits) {
            g_continue_time = CONTINUE_FRAMES;
            continue_dim(1);
        } else game_over();
        return;
    }
    /* Scale the descent to the remaining altitude. The nose barely
     * lifts before the broken wing strikes the deck. */
    t = g_wreck.age;
    if (t == BURN_FRAMES) {
        g_wreck.height = (F(LANDING_Y) - g_wreck.y) >> 4;
        g_wreck.approach_rate = (APPROACH_STEPS * 256U) / (32 + g_wreck.height / 4);
    }
    if (t >= BURN_FRAMES) {
        t = ((t - BURN_FRAMES) * g_wreck.approach_rate) >> 8;
        if (t >= APPROACH_STEPS) {
            if (g_wreck.skid == SKID_FRAMES) {
                int16_t x = g_wreck.x + F(5);
                g_wreck.impact = 1;
                blast(SPR_BOOM, 9, 2, B_RISE, x, F(IMPACT_Y - 5));
                blast(SPR_IMPACT, 5, 2, B_STAY, x, F(IMPACT_Y));
                effect(FX_BLAST);
                return;
            }
            if (!g_wreck.skid) {
                /* The spar shears off just before the fuel catches. */
                SMALL_BLAST(g_wreck.x - F(9), F(IMPACT_Y - 4));
                effect(FX_HIT);
            }
            t = APPROACH_STEPS + g_wreck.skid++;
        }
        t += BURN_FRAMES;
    }
    g_wreck.age++;
    step = glide[t];
    g_wreck.x += (step[0] * g_wreck.reach + 128) >> 8;
    if (t < BURN_FRAMES) {
        g_wreck.y += g_wreck.vy;
        g_wreck.vy = g_wreck.vy * 7 / 8;
    } else {
        g_wreck.y = F(LANDING_Y) - (((uint16_t)step[1] * g_wreck.height) >> 4);
    }
    g_wreck.pose = step[2];
    if (!g_wreck.wing && g_wreck.pose >= 3) {
        g_wreck.wing = 1;
        g_wreck.wing_x = g_wreck.x - F(19);
        g_wreck.wing_y = g_wreck.y + F(3);
        SPARK(g_wreck.wing_x, g_wreck.wing_y);
    } else if (g_wreck.wing) g_wreck.wing++;
    if (!g_wreck.skid) {
        uint8_t slow = t < BURN_FRAMES ? 2 : 1;
        if (g_wreck.age & ((1 << slow) - 1)) return;
        tail = exhaust[g_wreck.pose];
        blast(SPR_SOOT, 5, slow, B_SMOKE, g_wreck.x + F(tail[0] - 4),
              g_wreck.y + F(tail[1] - (g_wreck.pose >= 2 ? 4 : 1)));
    }
}

/* Preserve the current wave, boss phase, route, score and pickup schedule.
 * The player gets a fresh ship at the exact position of the last hit. */
static void step_continue(void)
{
    if (retro_key_pressed(KEY_X)) {
        game_over();
    } else if (retro_key_pressed(KEY_Z) || retro_key_pressed(KEY_CTRL) ||
               retro_key_pressed(KEY_ENTER)) {
        g_ship_lost = 0;
        g_continue_time = 0;
        g_credits--;
        g_lives = SPARES;
        g_bombs = START_BOMBS;
        g_speed = 1;
        g_weapon = G_SKIP;
        memset(g_rank, 0, sizeof(g_rank));
        g_rank[G_SKIP] = 1;
        g_pods = g_glow = g_burst = 0;
        g_shield = 0;
        g_volley = g_reload = g_kick = 0;
        g_bank = g_jet = LEAN / 2;
        g_label.left = g_one_up = 0;
        g_safe = SAFE_FRAMES;
        if (g_part == P_BOSS) {
            if (g_gift.aid) g_gift.live = 0;
            g_boss_aid.wait = BOSS_AID_FIRST;
            g_boss_aid.left = 3;
        }
        effect(FX_PICKUP);
    } else if (--g_continue_time) return;
    else game_over();
    continue_dim(0);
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
    if (g_boss && g_boss->kind == K_COUPLER && g_cars.dy[0]) {
        uint8_t lower = g_cars.dx[1] > g_cars.dx[0];
        aim = g_boss->y + F(lower ? 6 : -42) + g_cars.dy[lower];
    }
    if (g_gift.live) aim = g_gift.y;
    for (i = 0; i < ORBS; i++, o++) {
        if (o->live && o->x > g_x - F(10) && o->x < g_x + F(80) &&
            within(o->y, g_y, 15)) {
            /* Don't keep steering out of the picture when cornered. */
            if (o->y < F(43)) aim = g_y + F(30);
            else if (o->y > F(139)) aim = g_y - F(30);
            else aim = o->y > g_y ? g_y - F(30) : g_y + F(30);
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
    /* Sixteenths of a pixel per tick. Keep the starter's fine control,
     * then add at least a quarter more travel with every pickup. */
    static const uint8_t horizontal[MAX_SPEED + 1] = { 0, 26, 35, 45, 57, 72 };
    static const uint8_t vertical[MAX_SPEED + 1]   = { 0, 23, 31, 40, 50, 64 };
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
    if (g_shield) g_shield--;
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
        g_x += (right - left) * horizontal[g_speed];
        g_y += (down - up) * vertical[g_speed];
        if (g_x < F(LEFT)) g_x = F(LEFT);
        if (retro_key_pressed(KEY_X) || retro_key_pressed(KEY_SPACE)) {
            do { g_weapon = (g_weapon + 1) % WEAPONS; }
            while (!g_rank[g_weapon]);
            label(g_weapon, g_x, g_y - F(24));
        }
    }
    if (g_x > F(280) && g_pilot != BY_SCRIPT) g_x = F(280);
    if (g_y < F(28)) g_y = F(28);       /* so that nothing is clipped */
    if (g_y > F(154)) g_y = F(154);
    g_wreck.vx = g_x - old_x;
    g_wreck.vy = g_y - old_y;
    g_bank = lean(g_bank, g_wreck.vy);
    g_jet = lean(g_jet, g_wreck.vx);
    if (trigger && g_x >= F(LEFT)) fire();  /* not while it flies in */
}

/* The pilot is protected from launch. Only the pulse hits enemies, so it
 * cannot clear the next wave. Aim back into view from the right edge. */
static void step_bomb(void)
{
    uint8_t i;
    if (!g_bomb.age) {
        if (!g_bombs || g_x < F(LEFT) || !retro_key_pressed(KEY_C)) return;
        if (g_part != P_FLY && !(g_part == P_BOSS && g_boss &&
                                !g_boss->vx && !g_boss->dying)) return;
        g_bombs--;
        g_bomb.age = 1;
        g_bomb.x = g_x + F(16);
        g_bomb.y = g_y;
        g_bomb.vx = (g_x < F(106) ? 176 : g_x < F(188) ? 232 : 144)
                    - (g_bomb.x >> 4);
        /* Gravity adds 4/16 px per tick. Over 16 ticks that contributes
         * 30 px to the fall, bringing every throw to the same height. */
        g_bomb.vy = 58 - (g_y >> 4);
        effect(FX_MISSILE);
        return;
    }
    if (++g_bomb.age <= BOMB_OPEN) {
        g_bomb.x += g_bomb.vx;
        g_bomb.y += g_bomb.vy;
        g_bomb.vy += 4;
    } else if (g_bomb.age == BOMB_PULSE) {
        memset(g_orbs, 0, sizeof(g_orbs));
        for (i = 0; i < FOES; i++) {
            foe_t *f = &g_foes[i];
            if (!f->kind || f->x < 0 || f->x >= F(320) ||
                f->y < 0 || f->y >= F(ROWS)) continue;
            hurt(f, IS_BOSS(f->kind) ? (uint8_t)(health[f->kind] / 10) : 255,
                 f->x, f->y, HIT_NORMAL);
        }
        effect(FX_BLAST);
    } else if (g_bomb.age == BOMB_END) {
        g_bomb.age = 0;
    }
}

/* Six slots are shared by all patterns. Keep the white core of each
 * sprite on the hit point. Telegraph the changes before they happen. */
static void step_round(orb_t *o)
{
    o->age++;
    /* Mirror glass hangs where it was aimed. Never retarget during the flash. */
    if (o->live == O_PRISM && o->age >= 16 && o->age <= 35) return;
    if (o->live == O_HARPOON && o->age <= 14) {
        /* Float briefly along the launch line, then accelerate on it. */
        o->x += o->vx >> 2;
        o->y += o->vy >> 2;
        if (o->age == 10) SPARK(o->x, o->y);
        return;
    }
    o->x += o->vx;
    o->y += o->vy;
    switch (o->live) {
    case O_FIN:
        /* Two smooth bends about the launch line, zero net drift per cycle. */
        o->y += SIN(o->age * 4) / 8;
        break;
    case O_VOLT:
        /* The two diagonal kicks cancel after 32 frames. */
        if (o->age <= 32) o->y += (o->age - 1) & 16 ? 20 : -20;
        break;
    case O_SAW:
        /* Spins up, never reverses or homes. */
        if (o->vx > -55) o->vx--;
        break;
    case O_PETAL:
        /* The open petals level off into parallel lanes. */
        if (o->vy > 0) o->vy--;
        else if (o->vy < 0) o->vy++;
        break;
    case O_CHIME:
        /* Paired swells. Use the same scale along both axes. */
        if ((o->age - 1) & 16) {
            o->x += o->vx >> 1;
            o->y += o->vy >> 1;
        } else {
            o->x -= o->vx >> 1;
            o->y -= o->vy >> 1;
        }
        break;
    case O_POLLEN:
        /* Floats out, then drops through the lower lanes. */
        if (o->age > 20 && o->vy < 32) o->vy++;
        break;
    case O_ROCKET:
        /* Rail signals fire through the lane marked by their lamps. */
        if (o->vx > -68) o->vx -= 2;
        break;
    case O_CINDER:
    case O_MORTAR:
        if (g_time & 1) o->vy += 3;
        break;
    case O_SKIMMER:
        if (o->vy > 0 && o->y >= F(SURFACE)) {
            o->y = 2 * F(SURFACE) - o->y;
            o->vy = -22;
            splash(o->x);
        }
        break;
    case O_SPLITTER:
        /* Pulse before opening. Never fork in the player's face or
         * evict another shot when the pool is full. */
        if (o->age == 34) {
            if (o->x > g_x + F(64) &&
                fire_round(O_SHARD, o->x, o->y, -40, o->vy + 17)) {
                o->vy -= 17;
                SPARK(o->x, o->y);
            }
            o->live = O_SHARD;
            o->vx = -40;
        }
        break;
    case O_WISP:
        /* A short curve followed by a committed, dodgeable trajectory. */
        if (o->age < 42) {
            if (o->x <= g_x + F(64)) o->age = 42;
            else if (o->y < g_y && o->vy < 22) o->vy++;
            else if (o->y > g_y && o->vy > -22) o->vy--;
        }
        break;
    }
}

static void step_dangers(void)
{
    orb_t *o = g_orbs;
    foe_t *f;
    uint8_t i, k;
    int16_t px, py;

    for (i = 0; i < ORBS; i++, o++) {
        if (!o->live) continue;
        step_round(o);
        if (g_late.seal && o->live == O_HARPOON && crack_seal(o)) continue;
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
    if (f && !g_safe && !g_bomb.age) {
        if (!IS_BOSS(f->kind)) hurt(f, 4, f->x, f->y, HIT_NORMAL);
        hit_player();           /* count a 1UP earned by this collision */
    }
}

/*--- course of the stage --------------------------------------------------*/

static void clear_sky(void)
{
    memset(&g_late, 0, sizeof(g_late));
    memset(g_shots, 0, sizeof(g_shots));
    memset(g_blasts, 0, sizeof(g_blasts));
    memset(g_foes, 0, sizeof(g_foes));
    memset(g_orbs, 0, sizeof(g_orbs));
    memset(g_streams, 0, sizeof(g_streams));
    g_gift.live = 0;
    g_boss_aid.wait = 0;
    g_label.left = 0;
    g_boss = 0;
    g_strike.left = 0;
    g_part_time = 0;
    g_next_gift = 0;
    g_volley = g_reload = 0;
    g_ship_lost = 0;
    g_bomb.age = 0;
    g_continue_time = 0;
    g_one_up = 0;
    g_speed = 1;
    g_wreck.vx = g_wreck.vy = 0;
    g_score = 0;
    g_x = F(-30);
    g_y = F(76);
    g_bank = g_jet = LEAN / 2;
    g_kick = g_glow = g_burst = 0;
}

/* Loads the stage if it is another one. The picture stands still meanwhile. */
static void use_stage(uint8_t stage, uint8_t reach)
{
    /* Direct starts beyond the Cantor may need a different bank even
     * when the stage and midboss flag both match. */
    if (stage == g_stage && reach == g_reach && !(stage == 4 && reach)) return;
    g_stage = stage;
    if (!stage_load(stage + 1)) fail();
    g_reach = reach;
    stage_enter();
    set_lake(stages[stage].lake);
}

static void begin(uint16_t clock)
{
    g_clock = clock;
    /* The City introduces pods on the first kill. Set this once per
     * stage so every kill uses the same lookup, including timed starts. */
    gift_times[0] = g_stage ? 11 * 70 : 0;
    while (g_next_gift < ROUTE_GIFTS && GIFT_AT(g_next_gift) < clock) g_next_gift++;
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
    uint8_t speed = g_speed;

    clear_sky();
    g_score = score;
    g_speed = speed;
    if (g_bombs < MAX_BOMBS) g_bombs++;
    use_stage(g_stage + 1, 0);
    begin(0);
}

void game_start(uint8_t demo, uint32_t scene)
{
    uint16_t clock = (uint16_t)(scene % STAGE_SCENE);
    uint8_t slot = (uint8_t)(scene / STAGE_SCENE);
    uint8_t stage = slot >= 4 ? slot - 1 : slot;
    uint8_t i;

    clear_sky();
    /* Select the right shaft or boss arena even for a timed start. */
    g_clock = clock;
    for (i = 0; i < stages[stage].count && !IS_BOSS(stages[stage].waves[i].kind); i++) {}
    use_stage(stage, i < stages[stage].count && clock > stages[stage].waves[i].at);
    g_pilot = demo ? BY_DEMO : BY_KEYS;
    g_weapon = demo && clock ? (clock >> 9) & 3 : G_SKIP;
    /* Timed fight probes use an equipped ship. Direct stage practice
     * lets the player try every weapon at its first rank. */
    if (demo && clock) memset(g_rank, 2, sizeof(g_rank));
    else {
        memset(g_rank, scene != 0, sizeof(g_rank));
        g_rank[G_SKIP] = 1;
    }
    g_pods = demo && clock ? 2 : 0;
    g_shield = demo && clock ? SHIELD_TIME : 0;
    g_lives = SPARES;
    g_credits = CREDITS;
    g_bombs = START_BOMBS;
    g_next_life = FIRST_LIFE;
    begin(clock);
}

/* Two excerpts, played by the real combat routines. P_FRONT keeps the
 * demo from scheduling later waves or following a win into the campaign. */
void game_reel(uint8_t reel, uint8_t second)
{
    clear_sky();
    g_stage = STAGES - DEMO_REELS + reel;
    g_reach = second;
    g_wave_at = second ? WAVES - 1 : 0;
    while (g_wave_at < WAVES && !IS_BOSS(WAVE.kind)) g_wave_at++;
    if (g_wave_at == WAVES) fail();
    g_clock = WAVE.at;
    g_pilot = BY_DEMO;
    g_part = P_FRONT;
    g_weapon = second ? G_SKIP : (reel + 1) % WEAPONS;
    memset(g_rank, 3, sizeof(g_rank));
    g_pods = g_safe = 0;
    g_shield = 0;
    g_x = F(40);
    spawn(WAVE.kind, WAVE.y);
}

void game_front(uint8_t ship)
{
    clear_sky();
    use_stage(0, 0);
    if (!ship) g_x = F(380);
    g_pilot = BY_SCRIPT;
    g_part = P_FRONT;
    g_weapon = G_SKIP;
    memset(g_rank, 2, sizeof(g_rank));
    g_pods = g_safe = 0;
    g_shield = 0;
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
    g_gift.aid = 0;
    g_gift.x = x;
    g_gift.y = y;
}

/* Only count live combat after spending a credit. A missed gem or a
 * lost ship changes what is offered next, never the number of offers. */
static void boss_aid(void)
{
    int16_t x, y;
    uint8_t kind;

    if (!g_boss || g_boss->vx || g_boss->dying) return;
    if (--g_boss_aid.wait) return;
    if (g_gift.live) {
        g_boss_aid.wait = 1;              /* leave the current pickup intact */
        return;
    }
    kind = g_rank[G_SKIP] >= 2 && !g_pods ? G_POD : G_SKIP;
    /* One small dodge toward the middle, within reach at speed one. */
    x = g_x + F(108);
    y = g_y < F(84) ? g_y + F(24) : g_y - F(24);
    game_gift(kind, x > F(300) ? F(300) : x, y);
    g_gift.aid = 1;
    if (--g_boss_aid.left) g_boss_aid.wait = BOSS_AID_GAP;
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
                g_foes[i].kind == K_WORM || g_foes[i].kind == K_CAR ? 2 : 1;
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
        /* Optional passes between the kill rewards. Offer the far lane so
         * staying at a favourite speed never requires a last-second dodge. */
        if ((g_clock == 20 * 70 || g_clock == 104 * 70) &&
            g_pilot == BY_KEYS && g_speed < MAX_SPEED && !g_gift.live)
            game_gift(G_SPEED, F(300), g_y < F(84) ? F(134) : F(34));
        if (g_stage == 4) {
            /* Fade only the scenery. Keep the pilot, incoming fire,
             * pickups and the tune alive through each held-page load. */
            switch (g_clock) {
            case LIFT_GALLERY - CROSS_FRAMES:
            case LIFT_ASCENT - CROSS_FRAMES:
            case LIFT_EXIT - CROSS_FRAMES:
                stage_depart();
                break;
            case LIFT_GALLERY:
            case LIFT_ASCENT:
            case LIFT_EXIT:
                stage_cross(time_of_day());
                break;
            }
        }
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
        if (g_boss_aid.wait) boss_aid();
        if (g_part_time > WARNING_FRAMES && !g_boss) {
            g_boss_aid.wait = 0;
            if (g_gift.aid) g_gift.live = 0;
            g_part_time = 0;
            memset(g_orbs, 0, sizeof(g_orbs));
            if (g_wave_at < WAVES) {
                g_part = P_CROSS;
                stage_depart();
                music(TUNE_STAGE + 8);
            } else {
                g_part = P_CLEAR;
                music(TUNE_WIN);
            }
        }
        break;
    case P_CROSS:
        /* Hold the route clock while the wreck sinks. Leave the location
         * name on the displayed page through the disk read. */
        if (g_part_time == CROSS_FRAMES) {
            g_reach = 1;
            g_clock++;
            stage_cross(time_of_day());
            g_part = P_FLY;
            g_part_time = REACH_TITLE_START;    /* already visible on departure */
            drop_gift(ROUTE_GIFTS, F(300), F(80));
        }
        break;
    case P_CLEAR:
        if (g_stage + 1 == STAGES && front_game()) {
            if (g_part_time == 110)
                front_victory(g_pilot == BY_DEMO ? 0 : g_score);
            break;
        }
        /* fall through */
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

static void step_effects(void)
{
    uint8_t i;

    for (i = 0; i < BLASTS; i++) {
        blast_t *b = &g_blasts[i];
        if (!b->live) continue;
        if (b->move == B_DRIFT) {
            b->x -= 16;
        } else if (b->move == B_SMOKE) {
            b->x -= 9;
            b->y -= 8;
        } else if (b->move == B_RISE) {
            b->y -= 6;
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

/* Speed passes are optional. Aim for the chevrons as they bob, leaving
 * the number hanging below them outside the pickup area. */
static int16_t gift_bob(void)
{
    return SIN(g_time * 2) >> 5;
}

void game_step(void)
{
    if (g_strike.left) g_strike.left--;
    if (g_ship_lost) {
        if (g_continue_time) step_continue();
        else {
            step_effects();
            step_wreck();
        }
        return;
    }
    if (g_one_up) g_one_up--;
    step_stage();
    if (g_late.seal && !--g_late.seal) g_late.chain = 0;
    if (g_part != P_OVER) step_player();
    step_shots();
    step_foes();
    step_beam();
    if (g_pilot == BY_KEYS) step_bomb();
    if (g_part != P_OVER) step_dangers();
    if (g_ship_lost) return;
    if (g_gift.live) {
        g_gift.x -= 14;
        if (g_gift.x < F(-16)) g_gift.live = 0;
        else if (g_part != P_OVER && within(g_gift.x, g_x, 26) &&
                 (g_gift.live == G_SPEED + 1 ?
                  within(g_gift.y + F(gift_bob()), g_y, 14) : within(g_gift.y, g_y, 18)))
            take_gift();
    }
    step_effects();
}

/*--- drawing --------------------------------------------------------------*/

static int16_t mirror_y(int16_t y)
{
    y = SURFACE - 6 + ((SURFACE - y) * 5 >> 4);
    return y > SURFACE + 18 ? SURFACE + 18 : y;
}

/* A boss comes out of the smoke part by part. To fly in from the right would
 * be too much work: clipped sprites take several times as long. */
static void draw_part(const foe_t *f, uint16_t part, draw_t draw)
{
    if (f->vx && left_edge(part) < f->vx * 2 - ENTER_FRAMES) return;
    draw(part, f->x >> 4, f->y >> 4);
}

/* Four steps around a hinge, with no jump from one extreme to the other. */
static uint8_t sway(uint16_t step)
{
    step &= 3;
    return step == 3 ? 1 : (uint8_t)step;
}

/* Wind up, fire, settle. The strong (2) exposure is still timed by
 * boss_pose. Only the mechanical parts follow the muzzle clock. */
static uint8_t snap(uint8_t t, uint8_t shot)
{
    uint8_t n = t + 7 - shot;
    return n >= 14 ? 0 : n < 5 || n >= 11 ? 1 : 2;
}

static void draw_boss(const foe_t *f)
{
#define PARTS(n) { SPR_##n, SPR_##n##_FRONT, SPR_##n##_BACK, SPR_##n##_END }
    static const struct { uint16_t first, front, back, end; } parts[] = {
        PARTS(CRAB), PARTS(ANGLER), PARTS(GALLEON), PARTS(LADLE),
        PARTS(FOUNDER), PARTS(KOI), PARTS(FOX)
    };
#undef PARTS
    uint8_t k = f->kind < K_EEL ? f->kind - K_CRAB :
                f->kind - K_GALLEON + BOSS_GALLEON;
    uint8_t t = (uint8_t)(f->age % 160);
    uint8_t pose = exposure(f,t), front = pose, back = sway(f->age >> 3);
    draw_t draw;
    uint16_t part;

    switch (f->kind) {
    case K_CRAB:
        if (g_special) front = snap(t, t < 70 ? 32 : 106);
        else if (t < 70) front = snap(t, t < 40 ? 30 : 50) != 0;
        else if (t >= 96 && t < 120) front = t < 101 || t >= 116 ? 2 : t < 106 || t >= 111;
        break;
    case K_ANGLER:
        back = sway(f->age >> (g_special ? 2 : 3));
        if (g_special) front = t >= 30 && t < 130 ? snap((t-28)%20,10) : 0;
        else if (t < 70) front = snap(t,t < 36 ? 24 : 48) != 0;
        else if (t >= 84 && t <= 146) front = 1 + (snap(t & 15,10) == 2);
        break;
    case K_GALLEON:
        if (g_special) {
            front = sway(t >> 3);
            back = t >= 28 && t < 92 ? snap((t-28)&15,8) : 0;
        } else {
            front = t >= 12 && t < 60 ? snap((t-12)&15,8) : 0;
            back = t >= 84 && t < 132 ? snap(t%12,6) : pose;
        }
        break;
    case K_LADLE:
        back = (f->age >> 2) % 3;
        if (g_special) front = t >= 72 && t <= 138 ? 2 : snap(t,36) != 0;
        else if (t < 70) front = snap(t,t < 34 ? 24 : 44) != 0;
        break;
    case K_FOUNDER:
        /* Return to rest after impact, never rewind the overhead lift. */
        if (g_special) front = t < 34 || t >= 98 ? 0 : ((t-34)&15) < 9 ? 1 : 2;
        else front = t < 69 || t >= 106 ? 0 : t < 85 ? 1 : 2;
        back = t < 70 ? (t >= 22 && snap((t-22)&15,8) != 0) : pose;
        break;
    case K_KOI:
        back = sway((f->age+4) >> (g_special ? 2 : 3));
        if (g_special) front = snap(t, t < 96 ? 78 : 110);
        else if (t < 70) front = (t >= 16 && (t < 56 || second_phase(f)) && snap((t-16)%20,10));
        else if (t >= 84 && t <= 146) front = 1 + (snap(t,t < 112 ? 90 : 134) != 0);
        break;
    case K_FOX:
        back = sway((f->age+8) >> 4);
        break;
    }
    if (f->dying) front = back = 2;
    draw = mark_boss(k, f->x >> 4, f->y >> 4) ? put_part : put;
    for (part = parts[k].first; part < parts[k].front; part++) draw_part(f,part,draw);
    for (; part < parts[k].back; part += 3) draw_part(f,part+front,draw);
    for (; part < parts[k].end; part += 3) draw_part(f,part+back,draw);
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
        else {
            put(SPR_EEL_BODY + (part > 6 ? 2 : part > 3), x >> 4, (y >> 4) - 5);
            /* Charge travels along the spine before the tail discharges. */
            if (g_special > 12 && part == 1 + (36-g_special)/3) cue(x, y-F(6));
        }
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
    if (!g_boss || g_boss->kind == K_EEL || g_continue_time) return;
    if (g_boss->kind >= K_CANTOR) {
        late_boss_picture(g_boss, cover);
        return;
    }
    if (!g_boss->vx) {                 /* only a complete silhouette can hide cells */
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
        turn = (uint8_t)(f->age % 78);
        put(SPR_BELLOWS + (turn < 32 ? 0 : turn < 48 ? 1 : 2), x, y);
        break;
    case K_WORM:
        draw_worm(f);
        break;
    case K_GOLEM:
        turn = (uint8_t)(f->age % 110);
        turn = turn >= 70 && turn < 86 ? 2 : turn >= 50 && turn < 70;
        for (step = 0; step < 4; step++) put(SPR_SLAB + step, x, y + 18);
        for (step = 0; step < 3; step++) {
            put(SPR_GOLEM + turn * 3 + step, x, y + 18);
        }
        break;
    case K_MOTH:
    case K_DARTER:
        turn = step & 3;
        put((f->kind == K_MOTH ? SPR_MOTH : SPR_DARTER) + (turn == 3 ? 1 : turn), x, y);
        break;
    case K_LANTERN:
        turn = (uint8_t)(f->age % 42);
        put(SPR_LANTERN + (turn < 8 ? 0 : turn < 16 ? 1 : 2), x, y);
        break;
    case K_LOTUS:
        turn = (uint8_t)(f->age % 84);
        put(SPR_LOTUS + (turn < 28 ? 0 : turn < 42 || turn > 68 ? 1 : 2), x, y);
        break;
    case K_EEL:
        draw_eel(f);
        break;
    case K_CRAB:
    case K_ANGLER:
    case K_GALLEON:
    case K_LADLE:
    case K_FOUNDER:
    case K_KOI:
    case K_FOX:
        draw_boss(f);
        break;
    default:
        if (IS_BOSS(f->kind)) {
            late_boss_picture(f, put);
            if (!g_special) draw_late_cues(f);
        } else draw_late_foe(f, x, y, step);
        break;
    }
}

static void draw_gift(void)
{
    int16_t x = g_gift.x >> 4;
    int16_t y = (g_gift.y >> 4) + gift_bob();
    uint8_t glint = (uint8_t)(g_time >> 2) & 15;

    if (g_gift.live == G_SPEED + 1) {
        /* Keep the chevrons in front of the hoop. Show the speed on offer. */
        put(SPR_RING + (g_time >> 2) % 6, x, y);
        put(SPR_GEM + G_SPEED, x, y);
        if (g_speed < MAX_SPEED) put(SPR_SPEED + g_speed, x, y + 15);
        return;
    }
    put(SPR_GEM + g_gift.live - 1, x, y);
    put(SPR_RING + (g_time >> 2) % 6, x, y);
    if (glint < 4) put(SPR_GLINT + glint, x + 6, y - 6);
}

static void draw_player(uint8_t pose)
{
    int16_t x = g_x >> 4, y = g_y >> 4;
    uint8_t i;

    if (g_part == P_OVER || g_ship_lost) return;
    for (i = 0; i < g_pods; i++) {
        int16_t px, py;
        pod_place(i, &px, &py);
        put(SPR_POD + ((g_time >> 2) & 3), px >> 4, py >> 4);
    }
    if (g_safe & 4 && !g_shield) return;        /* blinks after a hit */
    /* The hull rolls around the jet socket. The chin gun recoils four
     * pixels below that axis, on the same line as the player shots. */
    if (x >= LEFT) {
        uint8_t jet = g_burst && g_label.name == G_SPEED ? LEAN : g_jet;
        put(SPR_FLAME + (jet + 4) / 8 * 2 + (g_time >> 1 & 1), x - 21, y);
    }
    put(SPR_HERO + pose, x, y);
    put(SPR_GUN + (g_kick > 2 ? 1 : g_kick ? 2 : 0), x + 1, y + 4);
    if (g_beam) {
        int16_t at;
        uint16_t beam = SPR_BEAM + (g_beam - 1) * 2;
        beam += (g_time >> 1) & 1;
        for (at = x + 16; at < 296; at += 32) put(beam, at, y + 4);
        put(beam, 296, y + 4);              /* a later one would be clipped */
    } else if (g_kick > 2) {
        put(SPR_FLASH + (g_kick < 5), x + 16, y + 4);
    }
    /* Show the whole bubble briefly on pickup. The bow flickers for
     * the last two seconds, long enough to get out of a tight spot. */
    if (g_glow && !g_burst) {
        put(SPR_BUBBLE + ((g_time >> 2) & 3), x, y);
    } else if (g_shield > SHIELD_WARNING || (g_shield && (g_time & 8))) {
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

static void draw_bomb(void)
{
    int16_t x = g_bomb.x >> 4, y = g_bomb.y >> 4;
    int16_t r, front, inner;
    uint8_t t = g_bomb.age;

    if (t < BOMB_OPEN) {
        put(SPR_RING + (t >> 2), x, y);
        put(SPR_BOMB + ((t >> 1) & 3), x, y);
        return;
    }
    t -= BOMB_OPEN;
    if (t < 3) {
        put(SPR_BOMB_CORE, x, y);
        return;
    }
    /* A pair of rolling fireballs carries a white-hot pressure wave.
     * Hollow out the centre first. All pieces fit the fast unclipped
     * path, even if the bomb was thrown from the far right. */
    t -= 3;
    front = 10 + 8 * t;
    inner = t < 13 ? 0 : (t - 12) * 16;
    /* Start at the centre so neighbouring segments never open a gap.
     * Alternate the crests as they race away from the core. */
    for (r = inner + 16; r <= front + 8; r += 32) {
        int16_t crest = (r + 4 * t) & 32 ? 3 : -3;
        if (x - r >= 16) put(SPR_BOMB_WAVE, x - r, y - crest);
        if (x + r <= 304) put(SPR_BOMB_WAVE, x + r, y + crest);
    }
    if (!g_heavy && !g_boss) {
        uint16_t cel = SPR_BOOM + 2 + (t >> 2);
        put(cel, x, y - 2 * t - 8);
        put(cel, x, y + 2 * t + 8);
    }
    if (x - front >= 20) put(SPR_BOOM + 2 + (t >> 2), x - front, y);
    if (x + front <= 300) put(SPR_BOOM + 2 + (t >> 2), x + front, y);
    if (t < 16)
        put(SPR_BOMB_CORE + 1 + (t >= 3) + (t >= 7) + (t >= 11), x, y);
}

static void draw_status(void)
{
    uint8_t i;

    put(SPR_GEM + g_weapon, 12, 187);
    if (g_pilot == BY_KEYS) {
        for (i = 0; i < g_bombs; i++) put(SPR_BOMB_ICON, 12 + 11 * i, 171);
    }
    draw_bar(22, 185, ACTIVE_RANK, MAX_LEVEL);
    if (g_shield) {
        uint16_t tick = SHIELD_TICK;
        put(SPR_GEM + G_SHIELD, 73, 187);
        draw_bar(83, 185, 1 + (g_shield > tick) + (g_shield > 2 * tick), 3);
    }
    /* Keep lives and speed to the left of the boss meter. */
    if (g_lives > 2) {
        put(SPR_LIFE, 118, 187);
        put_number(g_lives, 139, 183);
    } else {
        for (i = 0; i < g_lives; i++) put(SPR_LIFE, 118 + i * 20, 187);
    }
    if (g_one_up && (g_one_up > 35 || (g_one_up & 4)))
        put_string("1UP", 128, 172, 1);
    put(SPR_SPEED + g_speed - 1, 158, 187);
    put_number(g_score / 10, 306, 183);
    if (g_boss && !g_boss->dying && g_boss->x < F(300)) {
        uint16_t maximum = health[g_boss->kind];
        uint8_t lit = (uint8_t)((g_boss->hp * 12 - 1) / maximum + 1);
        draw_bar(169, 185, lit, 12);
        /* Even a hit smaller than one segment registers on the meter. */
        if (g_strike.left > 2)
            put(SPR_GLINT + g_strike.left - 3, 165 + 8 * lit, 187);
    }
}

/* The puffs shrink with their age. There are none over the ship, which a
 * missile leaves from, nor across the border. */
static void draw_smoke(const shot_t *s)
{
    uint8_t i;
    /* With a full salvo keep each missile's rank colour and shed the
     * trailing ember on the same busy frames as the ship's reflection. */
    uint8_t puffs = g_heavy ? 1 : PUFFS;
    uint16_t plume = s->rank > 1 ? SPR_PLUME + (s->rank - 2) * 2 : SPR_PUFF;

    for (i = 0; i < puffs; i++) {
        int16_t x = s->trail[i].x, y = s->trail[i].y;
        if (x < F(8) || y < F(8)) continue;
        if (within(x, g_x, 28) && within(y, g_y, 16)) continue;
        put(plume + i, x >> 4, y >> 4);
    }
}

static void draw_continue(void)
{
    uint8_t seconds = (g_continue_time + 69) / 70;
    uint16_t tick = CONTINUE_FRAMES - g_continue_time;
    int16_t y = 44 + (SIN(tick * 2) >> 5);

    /* A preview of the replacement ship, with its single chin gun. */
    put(SPR_FLAME + 2 + ((tick >> 1) & 1), 139, y);
    put(SPR_HERO + LEAN / 4, 160, y);
    put(SPR_GUN, 161, y + 4);
    put_text(TEXT_PRESS_FIRE, 160, 71);
    put_string("TO CONTINUE", 160, 88, 1);
    put_string("CREDITS", 102, 110, 0);
    put(SPR_DIGIT + g_credits, 147, 106);
    put_string("TIME", 175, 110, 0);
    put_number(seconds, 211, 106);
    draw_bar(120, 122, seconds, 10);
    put_string("X  END RUN", 160, 147, 1);
    put_string("SCORE", 136, 187, 1);
    put_number(g_score / 10, 200, 183);
}

void game_draw(void)
{
    static const char * const names[G_FIVE + WEAPONS] = {
        "SKIP SHOT", "FAN SHOT", "LANCE", "HOMING", "SHIELD", "POD", "SPEED UP", "POWER UP", "BONUS",
        "DOUBLE SKIP", "FIVE WAY", "TWIN LANCE", "SPLIT LOCK",
        "NOVA SKIP", "SEVEN WAY", "PLASMA", "SWARM"
    };
    uint8_t i;

    /* One drawing per two steps of lean. Break ties away from level flight. */
    uint8_t pose = (g_bank + (g_bank > LEAN / 2)) >> 1;

    if (g_continue_time) {
        draw_continue();
        return;
    }
    clip_rows(SURFACE - 24, SURFACE + 28 > ROWS ? ROWS : SURFACE + 28);
    /* The wake of the largest bosses breaks it, which saves time. */
    if (SURFACE != LIFT_RAIL && g_y < F(SURFACE) && g_part != P_OVER && !g_ship_lost &&
        !g_heavy && !(g_boss && g_boss->kind >= K_GALLEON)) {
        put(SPR_HERO_MIRROR + pose, (g_x >> 4) + (SIN(g_time * 3) >> 6),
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
    if (g_boss && g_special) signature_cues(g_boss);
    if (g_late.seal) put(SPR_LATE_SEAL, SEAL_X, g_late.seal_y >> 4);
    if (g_gift.live) draw_gift();
    draw_player(pose);
    for (i = 0; i < SHOTS; i++) {
        const shot_t *s = &g_shots[i];
        int16_t x = s->x >> 4, y = s->y >> 4;
        if (s->kind == S_BOLT || s->kind == S_POD)
            put(SPR_BOLT + (s->kind == S_POD ? 0 : s->rank - 1), x, y);
        else if (s->kind == S_SKIP) {
            uint16_t bank = SPR_BANK + (s->rank - 1) * 2;
            put(bank + (s->vy <= 0), x, y);
        } else if (s->kind == S_MISSILE) {
            draw_smoke(s);
            put(SPR_MISSILE + (uint8_t)(((uint8_t)(s->angle + 10) * 12) >> 8),
                x, y);
        }
    }
    /* A low crash may cross the instruments. Layer the sparks over them. */
    if (g_ship_lost) draw_status();
    for (i = 0; i < BLASTS; i++) {
        const blast_t *b = &g_blasts[i];
        if (b->live) put(b->first + (b->age >> b->slow), b->x >> 4, b->y >> 4);
    }
    if (g_strike.left) {
        put(SPR_BURST + 6 - g_strike.left, g_strike.x, g_strike.y);
        if (g_strike.left > 2) put(SPR_GLINT + 2, g_strike.x, g_strike.y);
    }
    if (g_bomb.age) draw_bomb();
    if (g_ship_lost && !g_wreck.impact) {
        /* A loose wing shakes the whole airframe before it folds.
         * The flame and both flares stay on their sockets. */
        static const int8_t shake[] = {
            -1,-1, 0, 0, 1, 1, 0, 0, 0, 0,
             0,-1,-1, 0, 1, 1, 0, 0, -1,-1, 0, 1,
             1, 0,-1,-2,-1, 0, 2, 1,  0,-1,-1, 0
        };
        const int8_t *tail = exhaust[g_wreck.pose];
        int16_t x = g_wreck.x >> 4, y = g_wreck.y >> 4;
        uint8_t flame = g_wreck.pose >= 2 ? 2 : 0;
        if (g_wreck.age >= BURN_FRAMES - sizeof(shake) && g_wreck.age < BURN_FRAMES)
            y += shake[g_wreck.age - (BURN_FRAMES - sizeof(shake))];
        if (g_wreck.wing) {
            int16_t t = g_wreck.wing - 1;
            int16_t sx = (g_wreck.wing_x >> 4) - t;
            int16_t sy = (g_wreck.wing_y >> 4) + ((t * (t - 9)) >> 3);
            if (sx > 6 && sy < IMPACT_Y)
                put(SPR_WING_TIP + ((t >> 1) & 3), sx, sy);
        }
        put(SPR_WRECK + g_wreck.pose, x, y);
        put(SPR_FIRE_TRAIL + flame + ((g_wreck.age >> 1) & 1), x + tail[0], y + tail[1]);
        if (g_wreck.skid)
            put(SPR_SKID + ((g_wreck.skid >> 1) & 1), x + 5, IMPACT_Y);
        /* Show the initial hit over the hull. A second flare at the
         * wing root signals the loss of lift. */
        if (g_wreck.age < 14)
            put(SPR_POP + (g_wreck.age >> 1), x - 9, y - 2);
        else if (g_wreck.age >= BURN_FRAMES - 14 && g_wreck.age < BURN_FRAMES)
            put(SPR_POP + ((g_wreck.age - (BURN_FRAMES - 14)) >> 1), x - 15, y + 4);
    }
    for (i = 0; i < ORBS; i++) {
        if (g_orbs[i].live) {
            static const uint16_t shots[] = {
                0, SPR_ORB, SPR_SHELL, SPR_CINDER, SPR_SKIMMER, SPR_HARPOON,
                SPR_SPLITTER, SPR_SHARD, SPR_WISP, SPR_FIN, SPR_VOLT, SPR_SAW,
                SPR_PETAL, SPR_CHIME, SPR_POLLEN, SPR_ROCKET, SPR_PRISM
            };
            const orb_t *o = g_orbs + i;
            uint8_t blink = (o->live == O_SPLITTER && o->age >= 22) ||
                            (o->live == O_PRISM && o->age >= 16 && o->age <= 35) ? 1 : 4;
            put(shots[o->live] + !!(o->age & blink), o->x >> 4, o->y >> 4);
        }
    }
    if (g_label.left > 20 || g_label.left & 2) {
        static const char * const speeds[MAX_SPEED] = {
            "SPEED 1", "SPEED 2", "SPEED 3", "SPEED 4", "SPEED 5"
        };
        int16_t y = g_label.y >> 4;
        const char *text = g_label.name == G_SPEED ? speeds[g_speed - 1] : names[g_label.name];
        put_string(text, g_label.x >> 4, y < 5 ? 5 : y, 1);
    }
    if (g_part != P_FRONT && !g_ship_lost) draw_status();
    front_draw();
    if (g_part == P_FLY && g_clock > 20 && g_clock < 140) {
        put_text(TEXT_STAGE_1 + g_stage, 160, 64);
        put_string(stages[g_stage].name, 160, 84, 1);
    } else if ((g_part == P_CROSS && g_part_time > 10) ||
               (g_part == P_FLY && g_part_time >= REACH_TITLE_START &&
                g_part_time < 86 && g_reach)) {
        put_string(stages[g_stage].reach, 160, 52, 1);
    } else if (g_part == P_BOSS && g_part_time < WARNING_FRAMES &&
               (g_part_time + 37) % 45 < 32) {
        /* Stagger the lettering eight ticks behind each siren so a cold
         * start can finish its first palette and instrument updates. */
        put_text(TEXT_WARNING, 160, 70);
    } else if (g_part == P_CLEAR && g_stage + 1 < STAGES && g_part_time > 40) {
        put_text(TEXT_STAGE_CLEAR, 160, 70);
    } else if (g_part == P_OVER) {
        put_text(TEXT_GAME_OVER, 160, 70);
    }
}
