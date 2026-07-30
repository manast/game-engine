/*
 * test_fast_collide.c - Unit tests for SoA fast collision detection
 *
 * Build (host):
 *   cc -o test_fast_collide tests/test_fast_collide.c \
 *      engine/src/collision/fast_collide.c -Iengine/include
 */

#include <stdio.h>
#include <string.h>
#include "retro/fast_collide.h"

/*============================================================================
 * TEST FRAMEWORK
 *============================================================================*/

static int g_tests_passed = 0;
static int g_tests_failed = 0;

#define ASSERT_EQ(a, b) do { \
    if ((a) != (b)) { \
        printf("  FAIL at line %d: %d != %d\n", __LINE__, (int)(a), (int)(b)); \
        g_tests_failed++; \
        return; \
    } \
} while(0)

#define ASSERT_NEQ(a, b) do { \
    if ((a) == (b)) { \
        printf("  FAIL at line %d: %d == %d (expected different)\n", __LINE__, (int)(a), (int)(b)); \
        g_tests_failed++; \
        return; \
    } \
} while(0)

#define ASSERT_TRUE(x) ASSERT_EQ(!!(x), 1)
#define ASSERT_FALSE(x) ASSERT_EQ(!!(x), 0)

#define ASSERT_NULL(x) do { \
    if ((x) != NULL) { \
        printf("  FAIL at line %d: expected NULL\n", __LINE__); \
        g_tests_failed++; \
        return; \
    } \
} while(0)

#define RUN_TEST(fn) do { \
    printf("  %-55s", #fn "..."); \
    fn(); \
    if (g_tests_failed == _prev_failed) { printf("[PASS]\n"); g_tests_passed++; } \
    else { printf("\n"); } \
    _prev_failed = g_tests_failed; \
} while(0)

static int _prev_failed = 0;

/*============================================================================
 * CALLBACK STATE
 *============================================================================*/

static int g_hit_count;
static uint8_t g_last_bullet_idx;
static uint8_t g_last_enemy_idx;
static void *g_last_bullet_data;
static void *g_last_enemy_data;
static int g_consume_bullet;  /* Return value for hit callback */

static void reset_hit_state(void)
{
    g_hit_count = 0;
    g_last_bullet_idx = 0xFF;
    g_last_enemy_idx = 0xFF;
    g_last_bullet_data = NULL;
    g_last_enemy_data = NULL;
    g_consume_bullet = 0;
}

static int on_bullet_enemy_hit(uint8_t b, uint8_t e,
                                void *bd, void *ed, void *user)
{
    g_hit_count++;
    g_last_bullet_idx = b;
    g_last_enemy_idx = e;
    g_last_bullet_data = bd;
    g_last_enemy_data = ed;
    (void)user;
    return g_consume_bullet;
}

static int g_player_hit_count;
static uint8_t g_player_hit_enemy_idx;

static void on_enemy_player_hit(uint8_t e, void *ed, void *user)
{
    g_player_hit_count++;
    g_player_hit_enemy_idx = e;
    (void)ed; (void)user;
}

/*============================================================================
 * BULLET ARRAY TESTS
 *============================================================================*/

static void test_bullet_init(void)
{
    retro_bullet_array_t b;
    retro_fast_collide_init_bullets(&b);
    ASSERT_EQ(b.count, 0);
}

static void test_bullet_add(void)
{
    retro_bullet_array_t b;
    retro_fast_collide_init_bullets(&b);

    uint8_t idx = retro_fast_collide_add_bullet(&b, 100, 200, 8, 16, (void*)42);
    ASSERT_EQ(idx, 0);
    ASSERT_EQ(b.count, 1);
    ASSERT_EQ(b.x[0], 100);
    ASSERT_EQ(b.y[0], 200);
    ASSERT_EQ(b.w[0], 8);
    ASSERT_EQ(b.h[0], 16);
    ASSERT_EQ((intptr_t)b.user_data[0], 42);
}

static void test_bullet_add_full(void)
{
    retro_bullet_array_t b;
    int i;
    retro_fast_collide_init_bullets(&b);

    for (i = 0; i < FAST_COLLIDE_MAX_BULLETS; i++) {
        uint8_t idx = retro_fast_collide_add_bullet(&b, i, i, 8, 8, NULL);
        ASSERT_EQ(idx, i);
    }
    ASSERT_EQ(b.count, FAST_COLLIDE_MAX_BULLETS);

    /* Should fail when full */
    uint8_t overflow = retro_fast_collide_add_bullet(&b, 0, 0, 8, 8, NULL);
    ASSERT_EQ(overflow, 0xFF);
    ASSERT_EQ(b.count, FAST_COLLIDE_MAX_BULLETS);
}

static void test_bullet_remove_last(void)
{
    retro_bullet_array_t b;
    retro_fast_collide_init_bullets(&b);

    retro_fast_collide_add_bullet(&b, 10, 20, 8, 8, (void*)1);
    retro_fast_collide_add_bullet(&b, 30, 40, 8, 8, (void*)2);
    ASSERT_EQ(b.count, 2);

    /* Remove last element */
    retro_fast_collide_remove_bullet(&b, 1);
    ASSERT_EQ(b.count, 1);
    ASSERT_EQ(b.x[0], 10);  /* First unchanged */
    ASSERT_EQ((intptr_t)b.user_data[0], 1);
}

static void test_bullet_remove_swap(void)
{
    retro_bullet_array_t b;
    retro_fast_collide_init_bullets(&b);

    retro_fast_collide_add_bullet(&b, 10, 20, 8, 8, (void*)1);
    retro_fast_collide_add_bullet(&b, 30, 40, 8, 8, (void*)2);
    retro_fast_collide_add_bullet(&b, 50, 60, 8, 8, (void*)3);
    ASSERT_EQ(b.count, 3);

    /* Remove first: swap with last */
    retro_fast_collide_remove_bullet(&b, 0);
    ASSERT_EQ(b.count, 2);
    /* Element 0 is now the old element 2 (swapped) */
    ASSERT_EQ(b.x[0], 50);
    ASSERT_EQ(b.y[0], 60);
    ASSERT_EQ((intptr_t)b.user_data[0], 3);
    /* Element 1 unchanged */
    ASSERT_EQ(b.x[1], 30);
    ASSERT_EQ((intptr_t)b.user_data[1], 2);
}

static void test_bullet_move(void)
{
    retro_bullet_array_t b;
    retro_fast_collide_init_bullets(&b);
    retro_fast_collide_add_bullet(&b, 100, 200, 8, 16, NULL);

    retro_fast_collide_move_bullet(&b, 0, 150, 180);
    ASSERT_EQ(b.x[0], 150);
    ASSERT_EQ(b.y[0], 180);
}

static void test_bullet_prepare(void)
{
    retro_bullet_array_t b;
    retro_fast_collide_init_bullets(&b);
    retro_fast_collide_add_bullet(&b, 100, 50, 8, 16, NULL);
    retro_fast_collide_add_bullet(&b, 200, 75, 12, 20, NULL);

    retro_fast_collide_prepare_bullets(&b);

    ASSERT_EQ(b.right[0], 108);
    ASSERT_EQ(b.bottom[0], 66);
    ASSERT_EQ(b.right[1], 212);
    ASSERT_EQ(b.bottom[1], 95);
}

/*============================================================================
 * ENEMY ARRAY TESTS
 *============================================================================*/

static void test_enemy_init(void)
{
    retro_enemy_array_t e;
    retro_fast_collide_init_enemies(&e);
    ASSERT_EQ(e.count, 0);
}

static void test_enemy_add_remove(void)
{
    retro_enemy_array_t e;
    retro_fast_collide_init_enemies(&e);

    uint8_t i0 = retro_fast_collide_add_enemy(&e, 50, 60, 32, 32, (void*)10);
    uint8_t i1 = retro_fast_collide_add_enemy(&e, 150, 80, 32, 32, (void*)20);
    ASSERT_EQ(i0, 0);
    ASSERT_EQ(i1, 1);
    ASSERT_EQ(e.count, 2);

    retro_fast_collide_remove_enemy(&e, 0);
    ASSERT_EQ(e.count, 1);
    ASSERT_EQ(e.x[0], 150);  /* Swapped with last */
    ASSERT_EQ((intptr_t)e.user_data[0], 20);
}

/*============================================================================
 * PLAYER BOX TESTS
 *============================================================================*/

static void test_player_set(void)
{
    retro_player_box_t p;
    retro_fast_collide_set_player(&p, 100, 150, 16, 24);
    ASSERT_EQ(p.x, 100);
    ASSERT_EQ(p.y, 150);
    ASSERT_EQ(p.right, 116);
    ASSERT_EQ(p.bottom, 174);
}

/*============================================================================
 * COLLISION TESTS - BULLETS vs ENEMIES
 *============================================================================*/

static void test_no_collision_no_entities(void)
{
    retro_bullet_array_t bullets;
    retro_enemy_array_t enemies;
    retro_fast_collide_init_bullets(&bullets);
    retro_fast_collide_init_enemies(&enemies);
    retro_fast_collide_prepare_bullets(&bullets);
    retro_fast_collide_prepare_enemies(&enemies);

    reset_hit_state();
    int hits = retro_fast_collide_bullets_vs_enemies(&bullets, &enemies,
                                                      on_bullet_enemy_hit, NULL);
    ASSERT_EQ(hits, 0);
    ASSERT_EQ(g_hit_count, 0);
}

static void test_no_collision_far_apart(void)
{
    retro_bullet_array_t bullets;
    retro_enemy_array_t enemies;
    retro_fast_collide_init_bullets(&bullets);
    retro_fast_collide_init_enemies(&enemies);

    retro_fast_collide_add_bullet(&bullets, 0, 0, 8, 16, NULL);
    retro_fast_collide_add_enemy(&enemies, 200, 200, 32, 32, NULL);

    retro_fast_collide_prepare_bullets(&bullets);
    retro_fast_collide_prepare_enemies(&enemies);

    reset_hit_state();
    int hits = retro_fast_collide_bullets_vs_enemies(&bullets, &enemies,
                                                      on_bullet_enemy_hit, NULL);
    ASSERT_EQ(hits, 0);
}

static void test_single_collision(void)
{
    retro_bullet_array_t bullets;
    retro_enemy_array_t enemies;
    retro_fast_collide_init_bullets(&bullets);
    retro_fast_collide_init_enemies(&enemies);

    /* Bullet at (100, 100) 8x16, enemy at (105, 110) 32x32 → overlap */
    retro_fast_collide_add_bullet(&bullets, 100, 100, 8, 16, (void*)0xAA);
    retro_fast_collide_add_enemy(&enemies, 105, 110, 32, 32, (void*)0xBB);

    retro_fast_collide_prepare_bullets(&bullets);
    retro_fast_collide_prepare_enemies(&enemies);

    reset_hit_state();
    int hits = retro_fast_collide_bullets_vs_enemies(&bullets, &enemies,
                                                      on_bullet_enemy_hit, NULL);
    ASSERT_EQ(hits, 1);
    ASSERT_EQ(g_hit_count, 1);
    ASSERT_EQ(g_last_bullet_idx, 0);
    ASSERT_EQ(g_last_enemy_idx, 0);
    ASSERT_EQ((intptr_t)g_last_bullet_data, 0xAA);
    ASSERT_EQ((intptr_t)g_last_enemy_data, 0xBB);
}

static void test_multiple_collisions(void)
{
    retro_bullet_array_t bullets;
    retro_enemy_array_t enemies;
    retro_fast_collide_init_bullets(&bullets);
    retro_fast_collide_init_enemies(&enemies);

    /* Two bullets overlapping the same enemy */
    retro_fast_collide_add_bullet(&bullets, 100, 100, 8, 16, NULL);
    retro_fast_collide_add_bullet(&bullets, 110, 105, 8, 16, NULL);
    retro_fast_collide_add_enemy(&enemies, 95, 95, 32, 32, NULL);

    retro_fast_collide_prepare_bullets(&bullets);
    retro_fast_collide_prepare_enemies(&enemies);

    reset_hit_state();
    int hits = retro_fast_collide_bullets_vs_enemies(&bullets, &enemies,
                                                      on_bullet_enemy_hit, NULL);
    ASSERT_EQ(hits, 2);
}

static void test_bullet_consumed_correct_remaining(void)
{
    retro_bullet_array_t bullets;
    retro_enemy_array_t enemies;
    retro_fast_collide_init_bullets(&bullets);
    retro_fast_collide_init_enemies(&enemies);

    /* Bullet 0 at (100,100) hits enemy → consumed, swapped with bullet 2 */
    retro_fast_collide_add_bullet(&bullets, 100, 100, 8, 16, (void*)1);
    retro_fast_collide_add_bullet(&bullets, 200, 200, 8, 16, (void*)2);
    retro_fast_collide_add_bullet(&bullets, 300, 300, 8, 16, (void*)3);
    retro_fast_collide_add_enemy(&enemies, 100, 100, 32, 32, NULL);

    retro_fast_collide_prepare_bullets(&bullets);
    retro_fast_collide_prepare_enemies(&enemies);

    reset_hit_state();
    g_consume_bullet = 1;
    retro_fast_collide_bullets_vs_enemies(&bullets, &enemies,
                                           on_bullet_enemy_hit, NULL);
    ASSERT_EQ(bullets.count, 2);
    /* Remaining: bullet 1 (200,200) and bullet 2 or a swap. Since we iterate 
     * in reverse, bullet 2 is checked first (no hit), then bullet 1 (no hit),
     * then bullet 0 (hit → removed). Swap-with-last puts bullet 2 at idx 0. */
    /* After removal of idx 0: [300,300] at 0, [200,200] at 1 */
    ASSERT_EQ(bullets.x[0], 300);
    ASSERT_EQ(bullets.x[1], 200);
}

static void test_edge_overlap_touching(void)
{
    retro_bullet_array_t bullets;
    retro_enemy_array_t enemies;
    retro_fast_collide_init_bullets(&bullets);
    retro_fast_collide_init_enemies(&enemies);

    /* Bullet right edge = enemy left edge → NOT overlapping (strict <, >) */
    retro_fast_collide_add_bullet(&bullets, 0, 0, 8, 16, NULL);
    retro_fast_collide_add_enemy(&enemies, 8, 0, 32, 32, NULL);

    retro_fast_collide_prepare_bullets(&bullets);
    retro_fast_collide_prepare_enemies(&enemies);

    reset_hit_state();
    int hits = retro_fast_collide_bullets_vs_enemies(&bullets, &enemies,
                                                      on_bullet_enemy_hit, NULL);
    ASSERT_EQ(hits, 0);  /* Touching but not overlapping */
}

static void test_edge_overlap_1px(void)
{
    retro_bullet_array_t bullets;
    retro_enemy_array_t enemies;
    retro_fast_collide_init_bullets(&bullets);
    retro_fast_collide_init_enemies(&enemies);

    /* Bullet right edge 1px into enemy → overlapping */
    retro_fast_collide_add_bullet(&bullets, 0, 0, 9, 16, NULL);
    retro_fast_collide_add_enemy(&enemies, 8, 0, 32, 32, NULL);

    retro_fast_collide_prepare_bullets(&bullets);
    retro_fast_collide_prepare_enemies(&enemies);

    reset_hit_state();
    int hits = retro_fast_collide_bullets_vs_enemies(&bullets, &enemies,
                                                      on_bullet_enemy_hit, NULL);
    ASSERT_EQ(hits, 1);
}

static void test_null_callback(void)
{
    retro_bullet_array_t bullets;
    retro_enemy_array_t enemies;
    retro_fast_collide_init_bullets(&bullets);
    retro_fast_collide_init_enemies(&enemies);

    retro_fast_collide_add_bullet(&bullets, 100, 100, 8, 16, NULL);
    retro_fast_collide_add_enemy(&enemies, 100, 100, 32, 32, NULL);

    retro_fast_collide_prepare_bullets(&bullets);
    retro_fast_collide_prepare_enemies(&enemies);

    /* NULL callback should still count hits without crashing */
    int hits = retro_fast_collide_bullets_vs_enemies(&bullets, &enemies,
                                                      NULL, NULL);
    ASSERT_EQ(hits, 1);
}

/*============================================================================
 * COLLISION TESTS - ENEMIES vs PLAYER
 *============================================================================*/

static void test_enemy_vs_player_no_hit(void)
{
    retro_enemy_array_t enemies;
    retro_player_box_t player;
    retro_fast_collide_init_enemies(&enemies);

    retro_fast_collide_add_enemy(&enemies, 200, 200, 32, 32, NULL);
    retro_fast_collide_prepare_enemies(&enemies);
    retro_fast_collide_set_player(&player, 0, 0, 16, 16);

    g_player_hit_count = 0;
    int hits = retro_fast_collide_enemies_vs_player(&enemies, &player,
                                                     on_enemy_player_hit, NULL);
    ASSERT_EQ(hits, 0);
}

static void test_enemy_vs_player_hit(void)
{
    retro_enemy_array_t enemies;
    retro_player_box_t player;
    retro_fast_collide_init_enemies(&enemies);

    retro_fast_collide_add_enemy(&enemies, 100, 100, 32, 32, NULL);
    retro_fast_collide_prepare_enemies(&enemies);
    retro_fast_collide_set_player(&player, 110, 115, 16, 16);

    g_player_hit_count = 0;
    int hits = retro_fast_collide_enemies_vs_player(&enemies, &player,
                                                     on_enemy_player_hit, NULL);
    ASSERT_EQ(hits, 1);
    ASSERT_EQ(g_player_hit_count, 1);
    ASSERT_EQ(g_player_hit_enemy_idx, 0);
}

static void test_multiple_enemies_vs_player(void)
{
    retro_enemy_array_t enemies;
    retro_player_box_t player;
    retro_fast_collide_init_enemies(&enemies);

    /* 3 enemies, 2 overlap player */
    retro_fast_collide_add_enemy(&enemies, 100, 100, 32, 32, NULL);
    retro_fast_collide_add_enemy(&enemies, 500, 500, 32, 32, NULL);  /* Far away */
    retro_fast_collide_add_enemy(&enemies, 110, 110, 32, 32, NULL);
    retro_fast_collide_prepare_enemies(&enemies);
    retro_fast_collide_set_player(&player, 115, 115, 16, 16);

    g_player_hit_count = 0;
    int hits = retro_fast_collide_enemies_vs_player(&enemies, &player,
                                                     on_enemy_player_hit, NULL);
    ASSERT_EQ(hits, 2);
}

/*============================================================================
 * COLLISION TESTS - BULLETS vs PLAYER
 *============================================================================*/

static void test_bullets_vs_player_hit(void)
{
    retro_bullet_array_t bullets;
    retro_player_box_t player;
    retro_fast_collide_init_bullets(&bullets);

    retro_fast_collide_add_bullet(&bullets, 100, 100, 8, 16, NULL);
    retro_fast_collide_add_bullet(&bullets, 300, 300, 8, 16, NULL);  /* Miss */
    retro_fast_collide_prepare_bullets(&bullets);
    retro_fast_collide_set_player(&player, 95, 105, 16, 16);

    g_player_hit_count = 0;
    int hits = retro_fast_collide_bullets_vs_player(&bullets, &player,
                                                     on_enemy_player_hit, NULL);
    ASSERT_EQ(hits, 1);
}

/*============================================================================
 * STRESS / CAPACITY TESTS
 *============================================================================*/

static void test_full_capacity_collision(void)
{
    retro_bullet_array_t bullets;
    retro_enemy_array_t enemies;
    int i;
    retro_fast_collide_init_bullets(&bullets);
    retro_fast_collide_init_enemies(&enemies);

    /* All 64 bullets and 32 enemies at same position → 64*32 = 2048 hits */
    for (i = 0; i < FAST_COLLIDE_MAX_BULLETS; i++) {
        retro_fast_collide_add_bullet(&bullets, 100, 100, 8, 16, NULL);
    }
    for (i = 0; i < FAST_COLLIDE_MAX_ENEMIES; i++) {
        retro_fast_collide_add_enemy(&enemies, 100, 100, 32, 32, NULL);
    }

    retro_fast_collide_prepare_bullets(&bullets);
    retro_fast_collide_prepare_enemies(&enemies);

    reset_hit_state();
    int hits = retro_fast_collide_bullets_vs_enemies(&bullets, &enemies,
                                                      on_bullet_enemy_hit, NULL);
    ASSERT_EQ(hits, FAST_COLLIDE_MAX_BULLETS * FAST_COLLIDE_MAX_ENEMIES);
}

static void test_remove_out_of_bounds(void)
{
    retro_bullet_array_t bullets;
    retro_fast_collide_init_bullets(&bullets);

    retro_fast_collide_add_bullet(&bullets, 10, 20, 8, 8, NULL);
    ASSERT_EQ(bullets.count, 1);

    /* Remove with invalid index should be no-op */
    retro_fast_collide_remove_bullet(&bullets, 5);
    ASSERT_EQ(bullets.count, 1);

    retro_fast_collide_remove_bullet(&bullets, 0xFF);
    ASSERT_EQ(bullets.count, 1);
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("\n");
    printf("=====================\n");
    printf("test_fast_collide\n");
    printf("=====================\n\n");

    /* Bullet management */
    RUN_TEST(test_bullet_init);
    RUN_TEST(test_bullet_add);
    RUN_TEST(test_bullet_add_full);
    RUN_TEST(test_bullet_remove_last);
    RUN_TEST(test_bullet_remove_swap);
    RUN_TEST(test_bullet_move);
    RUN_TEST(test_bullet_prepare);

    /* Enemy management */
    RUN_TEST(test_enemy_init);
    RUN_TEST(test_enemy_add_remove);

    /* Player */
    RUN_TEST(test_player_set);

    /* Bullets vs Enemies */
    RUN_TEST(test_no_collision_no_entities);
    RUN_TEST(test_no_collision_far_apart);
    RUN_TEST(test_single_collision);
    RUN_TEST(test_multiple_collisions);
    RUN_TEST(test_bullet_consumed_correct_remaining);
    RUN_TEST(test_edge_overlap_touching);
    RUN_TEST(test_edge_overlap_1px);
    RUN_TEST(test_null_callback);

    /* Enemies vs Player */
    RUN_TEST(test_enemy_vs_player_no_hit);
    RUN_TEST(test_enemy_vs_player_hit);
    RUN_TEST(test_multiple_enemies_vs_player);

    /* Bullets vs Player */
    RUN_TEST(test_bullets_vs_player_hit);

    /* Stress tests */
    RUN_TEST(test_full_capacity_collision);
    RUN_TEST(test_remove_out_of_bounds);

    printf("\n=====================\n");
    printf("Tests passed: %d\nTests failed: %d\n", g_tests_passed, g_tests_failed);
    printf("=== Results: %d passed, %d failed ===\n", g_tests_passed, g_tests_failed);

    return g_tests_failed > 0 ? 1 : 0;
}
