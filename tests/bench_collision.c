/*
 * bench_collision.c - Performance benchmarks for collision detection system
 * 
 * Measures:
 * - AABB test throughput
 * - Spatial grid insert/remove/update performance
 * - Box-to-box collision query with varying sprite counts
 * - Tile collision query performance
 * 
 * Build (host):
 *   cc -O2 -o bench_collision tests/bench_collision.c engine/src/collision/collision.c -Iengine/include
 * 
 * Run:
 *   ./bench_collision
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "retro/collision.h"

/*============================================================================
 * TIMING UTILITIES
 *============================================================================*/

/* Simple cross-platform timing using clock() */
typedef struct {
    clock_t start;
    clock_t end;
} bench_timer_t;

static void timer_start(bench_timer_t *t)
{
    t->start = clock();
}

static void timer_stop(bench_timer_t *t)
{
    t->end = clock();
}

static double timer_elapsed_ms(const bench_timer_t *t)
{
    return ((double)(t->end - t->start) / CLOCKS_PER_SEC) * 1000.0;
}

static double timer_ops_per_sec(const bench_timer_t *t, int ops)
{
    double secs = (double)(t->end - t->start) / CLOCKS_PER_SEC;
    if (secs <= 0) return 0;
    return (double)ops / secs;
}

#define BENCH_HEADER(name) \
    printf("\n=== %s ===\n", name)

#define BENCH_RESULT(name, ops, timer) \
    printf("  %-35s %8d ops  %8.2f ms  %10.0f ops/sec\n", \
           name, (int)(ops), timer_elapsed_ms(&timer), timer_ops_per_sec(&timer, ops))

/*============================================================================
 * BENCHMARK: AABB INTERSECTION
 *============================================================================*/

void bench_aabb_intersection(void)
{
    bench_timer_t timer;
    retro_aabb_t a = {100, 100, 16, 16};
    retro_aabb_t b = {110, 110, 16, 16};
    volatile int result = 0;
    int i;
    const int ITERATIONS = 1000000;
    
    BENCH_HEADER("AABB Intersection");
    
    /* Warm up */
    for (i = 0; i < 1000; i++) {
        result += retro_aabb_intersects(&a, &b);
    }
    
    /* Benchmark simple test */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        result += retro_aabb_intersects(&a, &b);
    }
    timer_stop(&timer);
    
    BENCH_RESULT("retro_aabb_intersects", ITERATIONS, timer);
    
    /* Benchmark extended test (with overlap calculation) */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        int16_t ox, oy;
        result += retro_aabb_intersects_ex(&a, &b, &ox, &oy);
    }
    timer_stop(&timer);
    
    BENCH_RESULT("retro_aabb_intersects_ex", ITERATIONS, timer);
    
    /* Benchmark resolve */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        int16_t rx, ry;
        result += retro_aabb_resolve(&a, &b, &rx, &ry);
    }
    timer_stop(&timer);
    
    BENCH_RESULT("retro_aabb_resolve", ITERATIONS, timer);
    
    (void)result;  /* Prevent optimization */
}

/*============================================================================
 * BENCHMARK: SPATIAL GRID OPERATIONS
 *============================================================================*/

void bench_grid_operations(void)
{
    bench_timer_t timer;
    retro_collision_t col;
    retro_collision_config_t cfg = {960, 320, 16, NULL, 0, 0, 16};
    retro_collision_box_t boxes[100];
    int i;
    const int ITERATIONS = 10000;
    
    BENCH_HEADER("Spatial Grid Operations");
    
    retro_collision_init(&col, &cfg);
    
    /* Initialize boxes */
    for (i = 0; i < 100; i++) {
        retro_collision_box_init(&boxes[i], 
                                  (i % 50) * 16,  /* Spread across world */
                                  (i / 50) * 80 + 50,
                                  16, 16,
                                  COLLISION_LAYER_ENEMY, COLLISION_LAYER_ALL);
    }
    
    /* Benchmark add */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        retro_collision_reset(&col);
        for (int j = 0; j < 100; j++) {
            retro_collision_add(&col, &boxes[j]);
        }
    }
    timer_stop(&timer);
    
    BENCH_RESULT("grid add (100 boxes)", ITERATIONS, timer);
    
    /* Add all boxes for subsequent tests */
    retro_collision_reset(&col);
    for (i = 0; i < 100; i++) {
        retro_collision_add(&col, &boxes[i]);
    }
    
    /* Benchmark update (no cell change) */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        for (int j = 0; j < 100; j++) {
            /* Small move within same cell */
            boxes[j].aabb.x += (i % 2) ? 1 : -1;
            retro_collision_update(&col, &boxes[j]);
        }
    }
    timer_stop(&timer);
    
    BENCH_RESULT("grid update (same cell)", ITERATIONS, timer);
    
    /* Benchmark update (with cell changes) */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        for (int j = 0; j < 100; j++) {
            /* Larger move likely to change cells */
            boxes[j].aabb.x += 20;
            if (boxes[j].aabb.x > 900) boxes[j].aabb.x = 10;
            retro_collision_update(&col, &boxes[j]);
        }
    }
    timer_stop(&timer);
    
    BENCH_RESULT("grid update (cell changes)", ITERATIONS, timer);
}

/*============================================================================
 * BENCHMARK: COLLISION QUERIES
 *============================================================================*/

void bench_collision_queries(void)
{
    bench_timer_t timer;
    retro_collision_t col;
    retro_collision_config_t cfg = {960, 320, 16, NULL, 0, 0, 16};
    retro_collision_box_t boxes[100];
    retro_collision_result_t results[16];
    volatile int total_hits = 0;
    int i;
    const int ITERATIONS = 10000;
    
    BENCH_HEADER("Collision Queries");
    
    retro_collision_init(&col, &cfg);
    
    /* Create clustered boxes (more collisions) */
    for (i = 0; i < 100; i++) {
        retro_collision_box_init(&boxes[i],
                                  100 + (i % 10) * 12,  /* Clustered */
                                  100 + (i / 10) * 12,
                                  16, 16,
                                  COLLISION_LAYER_ENEMY, COLLISION_LAYER_ALL);
        retro_collision_add(&col, &boxes[i]);
    }
    
    /* Benchmark: test each box against others */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        for (int j = 0; j < 100; j++) {
            int hits = retro_collision_test_box(&col, &boxes[j], results, 16);
            total_hits += hits;
        }
    }
    timer_stop(&timer);
    
    printf("  Clustered (100 boxes, many overlaps):\n");
    BENCH_RESULT("  test_box × 100", ITERATIONS, timer);
    
    /* Reset and create sparse boxes (fewer collisions) */
    retro_collision_reset(&col);
    
    for (i = 0; i < 100; i++) {
        retro_collision_box_init(&boxes[i],
                                  (i % 30) * 30,   /* Spread out */
                                  (i / 30) * 100,
                                  16, 16,
                                  COLLISION_LAYER_ENEMY, COLLISION_LAYER_ALL);
        retro_collision_add(&col, &boxes[i]);
    }
    
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        for (int j = 0; j < 100; j++) {
            int hits = retro_collision_test_box(&col, &boxes[j], results, 16);
            total_hits += hits;
        }
    }
    timer_stop(&timer);
    
    printf("  Sparse (100 boxes, few overlaps):\n");
    BENCH_RESULT("  test_box × 100", ITERATIONS, timer);
    
    (void)total_hits;
}

/*============================================================================
 * BENCHMARK: TILE COLLISION
 *============================================================================*/

void bench_tile_collision(void)
{
    bench_timer_t timer;
    retro_collision_t col;
    uint8_t tile_map[60 * 20];  /* 60x20 tiles */
    retro_collision_config_t cfg = {
        .world_width = 960,
        .world_height = 320,
        .cell_size = 16,
        .tile_collision_map = tile_map,
        .tile_map_width = 60,
        .tile_map_height = 20,
        .tile_size = 16
    };
    retro_collision_box_t box;
    retro_collision_result_t result;
    volatile int total_hits = 0;
    int i;
    const int ITERATIONS = 100000;
    
    BENCH_HEADER("Tile Collision");
    
    /* Create a ground layer (bottom 2 rows solid) */
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    for (i = 0; i < 60; i++) {
        tile_map[18 * 60 + i] = TILE_COLLISION_SOLID;
        tile_map[19 * 60 + i] = TILE_COLLISION_SOLID;
    }
    /* Add some floating platforms */
    for (i = 10; i < 20; i++) {
        tile_map[10 * 60 + i] = TILE_COLLISION_PLATFORM;
    }
    
    retro_collision_init(&col, &cfg);
    retro_collision_box_init(&box, 100, 200, 16, 16, COLLISION_LAYER_PLAYER, 0);
    
    /* Benchmark: tile collision test (no collision) */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        box.aabb.x = 100 + (i % 700);
        box.aabb.y = 100;  /* Above ground */
        total_hits += retro_collision_test_tiles(&col, &box, &result);
    }
    timer_stop(&timer);
    
    BENCH_RESULT("test_tiles (no hit)", ITERATIONS, timer);
    
    /* Benchmark: tile collision test (with collision) */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        box.aabb.x = 100 + (i % 700);
        box.aabb.y = 280;  /* On ground */
        total_hits += retro_collision_test_tiles(&col, &box, &result);
    }
    timer_stop(&timer);
    
    BENCH_RESULT("test_tiles (on ground)", ITERATIONS, timer);
    
    /* Benchmark: tile lookup */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        total_hits += (int)retro_collision_get_tile(&col, i % 960, (i * 7) % 320);
    }
    timer_stop(&timer);
    
    BENCH_RESULT("get_tile (random)", ITERATIONS, timer);
    
    (void)total_hits;
}

/*============================================================================
 * BENCHMARK: MOVEMENT WITH COLLISION
 *============================================================================*/

void bench_movement(void)
{
    bench_timer_t timer;
    retro_collision_t col;
    uint8_t tile_map[60 * 20];
    retro_collision_config_t cfg = {960, 320, 16, tile_map, 60, 20, 16};
    retro_collision_box_t box;
    retro_move_result_t result;
    int i;
    const int ITERATIONS = 100000;
    
    BENCH_HEADER("Movement with Collision Response");
    
    /* Ground and some walls */
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    for (i = 0; i < 60; i++) {
        tile_map[19 * 60 + i] = TILE_COLLISION_SOLID;  /* Ground */
    }
    for (i = 0; i < 20; i++) {
        tile_map[i * 60 + 30] = TILE_COLLISION_SOLID;  /* Vertical wall */
    }
    
    retro_collision_init(&col, &cfg);
    retro_collision_box_init(&box, 100, 260, 16, 16, COLLISION_LAYER_PLAYER, 0);
    
    /* Benchmark: move with no collision */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        box.aabb.x = 100;
        box.aabb.y = 100;
        retro_collision_move(&col, &box, 5, 0, &result);
    }
    timer_stop(&timer);
    
    BENCH_RESULT("move (no collision)", ITERATIONS, timer);
    
    /* Benchmark: move with tile collision */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        box.aabb.x = 100;
        box.aabb.y = 280;  /* On ground */
        retro_collision_move(&col, &box, 5, 10, &result);  /* Try to move down */
    }
    timer_stop(&timer);
    
    BENCH_RESULT("move (ground collision)", ITERATIONS, timer);
    
    /* Benchmark: move_and_slide */
    timer_start(&timer);
    for (i = 0; i < ITERATIONS; i++) {
        box.aabb.x = 450;  /* Near wall */
        box.aabb.y = 100;
        retro_collision_move_and_slide(&col, &box, 20, 10, &result);
    }
    timer_stop(&timer);
    
    BENCH_RESULT("move_and_slide (wall)", ITERATIONS, timer);
}

/*============================================================================
 * BENCHMARK: SCALING (different sprite counts)
 *============================================================================*/

void bench_scaling(void)
{
    bench_timer_t timer;
    retro_collision_t col;
    retro_collision_config_t cfg = {960, 320, 16, NULL, 0, 0, 16};
    retro_collision_box_t boxes[200];
    retro_collision_result_t results[16];
    int counts[] = {10, 25, 50, 100, 200};
    int num_counts = sizeof(counts) / sizeof(counts[0]);
    const int FRAMES = 1000;  /* Simulate 1000 frames */
    int c, i, j;
    
    BENCH_HEADER("Scaling with Sprite Count (per frame)");
    
    printf("  Simulating %d frames, testing all sprites each frame\n\n", FRAMES);
    
    for (c = 0; c < num_counts; c++) {
        int count = counts[c];
        volatile int total_hits = 0;
        char label[64];
        
        retro_collision_init(&col, &cfg);
        
        /* Create sprites spread across world */
        for (i = 0; i < count; i++) {
            int x = (i * 37) % 900;  /* Pseudo-random spread */
            int y = (i * 17) % 280;
            retro_collision_box_init(&boxes[i], x, y, 16, 16,
                                      COLLISION_LAYER_ENEMY, COLLISION_LAYER_ALL);
            retro_collision_add(&col, &boxes[i]);
        }
        
        timer_start(&timer);
        for (i = 0; i < FRAMES; i++) {
            /* Each frame: move all sprites, then test all collisions */
            for (j = 0; j < count; j++) {
                /* Simulate movement */
                boxes[j].aabb.x += (j % 3) - 1;
                boxes[j].aabb.y += ((j + i) % 3) - 1;
                
                /* Keep in bounds */
                if (boxes[j].aabb.x < 0) boxes[j].aabb.x = 0;
                if (boxes[j].aabb.x > 900) boxes[j].aabb.x = 900;
                if (boxes[j].aabb.y < 0) boxes[j].aabb.y = 0;
                if (boxes[j].aabb.y > 280) boxes[j].aabb.y = 280;
                
                retro_collision_update(&col, &boxes[j]);
            }
            
            /* Test collisions */
            for (j = 0; j < count; j++) {
                int hits = retro_collision_test_box(&col, &boxes[j], results, 16);
                total_hits += hits;
            }
        }
        timer_stop(&timer);
        
        sprintf(label, "%3d sprites", count);
        
        printf("  %s:  %8.2f ms total  %8.2f ms/frame  %10.0f tests/sec\n",
               label,
               timer_elapsed_ms(&timer),
               timer_elapsed_ms(&timer) / FRAMES,
               timer_ops_per_sec(&timer, FRAMES * count));
        
        (void)total_hits;
    }
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("\n");
    printf("╔══════════════════════════════════════════════════════════════╗\n");
    printf("║        Collision Detection System - Performance Benchmarks   ║\n");
    printf("╚══════════════════════════════════════════════════════════════╝\n");
    
    bench_aabb_intersection();
    bench_grid_operations();
    bench_collision_queries();
    bench_tile_collision();
    bench_movement();
    bench_scaling();
    
    printf("\n=== Benchmark Complete ===\n\n");
    
    return 0;
}
