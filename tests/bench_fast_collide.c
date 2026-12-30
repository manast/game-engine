/*
 * bench_fast_collide.c - Benchmark: SoA fast_collide vs grid vs AoS brute force
 *
 * Compares three collision approaches for shmup-like workloads:
 *   1. fast_collide (SoA, packed-active, pre-computed bounds)
 *   2. Grid-based (retro_collision_t spatial grid)
 *   3. AoS brute force (simulating typical inline game code)
 *
 * Build (host):
 *   cc -O2 -o bench_fast_collide tests/bench_fast_collide.c \
 *      engine/src/collision/fast_collide.c \
 *      engine/src/collision/collision.c \
 *      -Iengine/include
 *
 * Run:
 *   ./bench_fast_collide
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "retro/fast_collide.h"
#include "retro/collision.h"

/*============================================================================
 * TIMING
 *============================================================================*/

typedef struct {
    clock_t start;
    clock_t end;
} bench_timer_t;

static void timer_start(bench_timer_t *t) { t->start = clock(); }
static void timer_stop(bench_timer_t *t)  { t->end = clock(); }

static double timer_elapsed_us(const bench_timer_t *t)
{
    return ((double)(t->end - t->start) / CLOCKS_PER_SEC) * 1000000.0;
}

static double timer_per_frame_us(const bench_timer_t *t, int frames)
{
    return timer_elapsed_us(t) / (double)frames;
}

/*============================================================================
 * AoS BRUTE FORCE (simulating typical inline game code)
 *============================================================================*/

#define AOS_MAX_BULLETS 64
#define AOS_MAX_ENEMIES 32

typedef struct {
    int16_t x, y;
    uint8_t w, h;
    uint8_t active;
    void *user_data;
} aos_entity_t;

typedef struct {
    aos_entity_t bullets[AOS_MAX_BULLETS];
    aos_entity_t enemies[AOS_MAX_ENEMIES];
    int16_t player_x, player_y, player_w, player_h;
} aos_state_t;

static volatile int g_aos_hits;

static void aos_check_bullets_enemies(aos_state_t *s,
                                       int num_bullets, int num_enemies)
{
    int b, e;
    for (b = 0; b < num_bullets; b++) {
        aos_entity_t *bp = &s->bullets[b];
        int16_t br, bb;
        if (!bp->active) continue;
        br = bp->x + bp->w;
        bb = bp->y + bp->h;
        for (e = 0; e < num_enemies; e++) {
            aos_entity_t *ep = &s->enemies[e];
            if (!ep->active) continue;
            if (bp->x < ep->x + ep->w &&
                br > ep->x &&
                bp->y < ep->y + ep->h &&
                bb > ep->y) {
                g_aos_hits++;
            }
        }
    }
}

static void aos_check_enemies_player(aos_state_t *s, int num_enemies)
{
    int e;
    int16_t pr = s->player_x + s->player_w;
    int16_t pb = s->player_y + s->player_h;
    for (e = 0; e < num_enemies; e++) {
        aos_entity_t *ep = &s->enemies[e];
        if (!ep->active) continue;
        if (ep->x < pr &&
            ep->x + ep->w > s->player_x &&
            ep->y < pb &&
            ep->y + ep->h > s->player_y) {
            g_aos_hits++;
        }
    }
}

/*============================================================================
 * HIT CALLBACKS (for fast_collide - count only)
 *============================================================================*/

static volatile int g_fc_hits;

static int fc_bullet_enemy_hit(uint8_t b, uint8_t e,
                                void *bd, void *ed, void *user)
{
    (void)b; (void)e; (void)bd; (void)ed; (void)user;
    g_fc_hits++;
    return 0;  /* Don't remove (benchmark consistency) */
}

static void fc_enemy_player_hit(uint8_t e, void *ed, void *user)
{
    (void)e; (void)ed; (void)user;
    g_fc_hits++;
}

/*============================================================================
 * RANDOM POSITIONS
 *============================================================================*/

static uint32_t g_rng = 12345;

static int16_t rng_range(int16_t lo, int16_t hi)
{
    g_rng = g_rng * 1103515245 + 12345;
    return lo + (int16_t)((g_rng >> 16) % (uint16_t)(hi - lo));
}

/*============================================================================
 * BENCHMARK SCENARIOS
 *============================================================================*/

typedef struct {
    const char *name;
    int num_bullets;
    int num_enemies;
} scenario_t;

static const scenario_t scenarios[] = {
    {"20 bullets x  8 enemies",  20,  8},
    {"30 bullets x 15 enemies",  30, 15},
    {"40 bullets x 20 enemies",  40, 20},
    {"50 bullets x 30 enemies",  50, 30},
    {"64 bullets x 32 enemies",  64, 32},
};
#define NUM_SCENARIOS (sizeof(scenarios) / sizeof(scenarios[0]))

#define FRAMES 100000

static void run_benchmark(const scenario_t *sc)
{
    bench_timer_t timer;
    int f, i;
    int nb = sc->num_bullets;
    int ne = sc->num_enemies;

    printf("\n  --- %s (%d pairs + %d player checks) ---\n",
           sc->name, nb * ne, ne);

    /*--------------------------------------------------------------------
     * 1. FAST COLLIDE (SoA)
     *--------------------------------------------------------------------*/
    {
        retro_bullet_array_t bullets;
        retro_enemy_array_t enemies;
        retro_player_box_t player;

        retro_fast_collide_init_bullets(&bullets);
        retro_fast_collide_init_enemies(&enemies);

        /* Populate */
        for (i = 0; i < nb; i++) {
            retro_fast_collide_add_bullet(&bullets,
                rng_range(0, 300), rng_range(0, 180), 8, 16, NULL);
        }
        for (i = 0; i < ne; i++) {
            retro_fast_collide_add_enemy(&enemies,
                rng_range(0, 280), rng_range(0, 160), 32, 32, NULL);
        }
        retro_fast_collide_set_player(&player, 150, 160, 16, 16);

        g_fc_hits = 0;

        timer_start(&timer);
        for (f = 0; f < FRAMES; f++) {
            /* Simulate small movement */
            for (i = 0; i < nb; i++) {
                bullets.y[i] -= 2;
                if (bullets.y[i] < -16) bullets.y[i] = 200;
            }
            for (i = 0; i < ne; i++) {
                enemies.y[i] += 1;
                if (enemies.y[i] > 200) enemies.y[i] = -32;
            }

            retro_fast_collide_prepare_bullets(&bullets);
            retro_fast_collide_prepare_enemies(&enemies);

            retro_fast_collide_bullets_vs_enemies(&bullets, &enemies,
                                                   fc_bullet_enemy_hit, NULL);
            retro_fast_collide_enemies_vs_player(&enemies, &player,
                                                  fc_enemy_player_hit, NULL);
        }
        timer_stop(&timer);

        printf("  SoA fast_collide:   %8.2f us/frame  (%d hits)\n",
               timer_per_frame_us(&timer, FRAMES), g_fc_hits);
    }

    /*--------------------------------------------------------------------
     * 2. AoS BRUTE FORCE (typical inline)
     *--------------------------------------------------------------------*/
    {
        aos_state_t state;
        memset(&state, 0, sizeof(state));

        g_rng = 12345;  /* Reset RNG for same positions */

        for (i = 0; i < nb; i++) {
            state.bullets[i].x = rng_range(0, 300);
            state.bullets[i].y = rng_range(0, 180);
            state.bullets[i].w = 8;
            state.bullets[i].h = 16;
            state.bullets[i].active = 1;
        }
        for (i = 0; i < ne; i++) {
            state.enemies[i].x = rng_range(0, 280);
            state.enemies[i].y = rng_range(0, 160);
            state.enemies[i].w = 32;
            state.enemies[i].h = 32;
            state.enemies[i].active = 1;
        }
        state.player_x = 150; state.player_y = 160;
        state.player_w = 16; state.player_h = 16;

        g_aos_hits = 0;

        timer_start(&timer);
        for (f = 0; f < FRAMES; f++) {
            /* Simulate same movement */
            for (i = 0; i < nb; i++) {
                state.bullets[i].y -= 2;
                if (state.bullets[i].y < -16) state.bullets[i].y = 200;
            }
            for (i = 0; i < ne; i++) {
                state.enemies[i].y += 1;
                if (state.enemies[i].y > 200) state.enemies[i].y = -32;
            }

            aos_check_bullets_enemies(&state, nb, ne);
            aos_check_enemies_player(&state, ne);
        }
        timer_stop(&timer);

        printf("  AoS brute force:    %8.2f us/frame  (%d hits)\n",
               timer_per_frame_us(&timer, FRAMES), g_aos_hits);
    }

    /*--------------------------------------------------------------------
     * 3. GRID-BASED (retro_collision_t)
     *--------------------------------------------------------------------*/
    {
        retro_collision_t col;
        retro_collision_config_t cfg = {
            .world_width = 384, .world_height = 240,
            .cell_size = 32,
            .tile_collision_map = NULL,
            .tile_map_width = 0, .tile_map_height = 0,
            .tile_size = 16
        };
        retro_collision_box_t bullet_boxes[AOS_MAX_BULLETS];
        retro_collision_box_t enemy_boxes[AOS_MAX_ENEMIES];
        retro_collision_result_t results[8];
        volatile int grid_hits = 0;

        retro_collision_init(&col, &cfg);

        g_rng = 12345;  /* Same positions */

        for (i = 0; i < nb; i++) {
            retro_collision_box_init(&bullet_boxes[i],
                rng_range(0, 300), rng_range(0, 180), 8, 16,
                COLLISION_LAYER_BULLET, COLLISION_LAYER_ENEMY);
            retro_collision_add(&col, &bullet_boxes[i]);
        }
        for (i = 0; i < ne; i++) {
            retro_collision_box_init(&enemy_boxes[i],
                rng_range(0, 280), rng_range(0, 160), 32, 32,
                COLLISION_LAYER_ENEMY, COLLISION_LAYER_BULLET);
            retro_collision_add(&col, &enemy_boxes[i]);
        }

        timer_start(&timer);
        for (f = 0; f < FRAMES; f++) {
            /* Move + update grid */
            for (i = 0; i < nb; i++) {
                bullet_boxes[i].aabb.y -= 2;
                if (bullet_boxes[i].aabb.y < -16) bullet_boxes[i].aabb.y = 200;
                retro_collision_update(&col, &bullet_boxes[i]);
            }
            for (i = 0; i < ne; i++) {
                enemy_boxes[i].aabb.y += 1;
                if (enemy_boxes[i].aabb.y > 200) enemy_boxes[i].aabb.y = -32;
                retro_collision_update(&col, &enemy_boxes[i]);
            }

            /* Test each bullet */
            for (i = 0; i < nb; i++) {
                int hits = retro_collision_test_box(&col, &bullet_boxes[i],
                                                     results, 8);
                grid_hits += hits;
            }
        }
        timer_stop(&timer);

        printf("  Grid collision:     %8.2f us/frame  (%d hits)\n",
               timer_per_frame_us(&timer, FRAMES), (int)grid_hits);
    }
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    int s;

    printf("\n");
    printf("======================================================\n");
    printf("  Shmup Collision Benchmark (%d frames per scenario)\n", FRAMES);
    printf("======================================================\n");
    printf("  Comparing: SoA fast_collide vs AoS brute force vs Grid\n");

    for (s = 0; s < (int)NUM_SCENARIOS; s++) {
        run_benchmark(&scenarios[s]);
    }

    printf("\n======================================================\n");
    printf("  Benchmark complete\n");
    printf("======================================================\n\n");

    return 0;
}
