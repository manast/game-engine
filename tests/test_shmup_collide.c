/*
 * test_shmup_collide.c - Unit tests for shmup collision integration layer
 *
 * Tests the bridge between fast_collide and projectile/spawn/composite systems.
 * Verifies sync, callback invocation, and the full update pipeline.
 *
 * Build: Host compilation (not DOS)
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "retro/shmup_collide.h"

/* The focused host target does not link the hardware-facing projectile unit. */
void retro_projectile_despawn(retro_projectile_pool_t *pool,
                              retro_projectile_t *projectile)
{
    if (!pool || !projectile || !projectile->active) return;
    projectile->active = 0;
    pool->active_count--;
}

/*============================================================================
 * TEST FRAMEWORK
 *============================================================================*/

static int g_tests_passed = 0;
static int g_tests_failed = 0;

#define TEST(name) static void name(void)
#define RUN_TEST(name) do {          \
    printf("  %-50s ", #name);       \
    name();                          \
    printf("[PASS]\n");              \
    g_tests_passed++;                \
} while(0)

#define ASSERT_EQ(a, b) do {                         \
    if ((a) != (b)) {                                \
        printf("[FAIL] %s:%d: %d != %d\n",           \
               __FILE__, __LINE__, (int)(a), (int)(b)); \
        g_tests_failed++;                            \
        return;                                      \
    }                                                \
} while(0)

#define ASSERT_TRUE(cond) do {                       \
    if (!(cond)) {                                   \
        printf("[FAIL] %s:%d: condition false\n",    \
               __FILE__, __LINE__);                  \
        g_tests_failed++;                            \
        return;                                      \
    }                                                \
} while(0)

#define ASSERT_NOT_NULL(p) ASSERT_TRUE((p) != NULL)

/*============================================================================
 * TEST HELPERS
 *============================================================================*/

/* Demo-specific anim states (mirroring shmup_pageflip.c) */
#define ANIM_STATE_ALIVE     0
#define ANIM_STATE_EXPLODING 1
#define ANIM_STATE_DEAD      2

static void init_pool(retro_projectile_pool_t *pool, uint16_t capacity)
{
    memset(pool, 0, sizeof(*pool));
    pool->capacity = capacity;
}

static void add_bullet(retro_projectile_pool_t *pool, int16_t x, int16_t y)
{
    uint16_t i;
    for (i = 0; i < pool->capacity; i++) {
        if (!pool->projectiles[i].active) {
            pool->projectiles[i].x = x;
            pool->projectiles[i].y = y;
            pool->projectiles[i].active = 1;
            pool->active_count++;
            return;
        }
    }
}

static void init_manager(retro_spawn_manager_t *mgr)
{
    memset(mgr, 0, sizeof(*mgr));
}

static void add_enemy(retro_spawn_manager_t *mgr,
                      retro_composite_actor_t *actors,
                      uint8_t slot,
                      int16_t screen_x, int16_t screen_y,
                      uint8_t anim_state)
{
    mgr->enemies[slot].state = ENEMY_STATE_ACTIVE;
    mgr->enemies[slot].screen_x = screen_x;
    mgr->enemies[slot].screen_y = screen_y;
    actors[slot].anim_state = anim_state;
}

/*============================================================================
 * CALLBACK TRACKING
 *============================================================================*/

static int g_be_hit_count;
static uint8_t g_be_bullet_indices[64];
static uint8_t g_be_enemy_indices[64];
static void *g_be_bullet_data[64];
static void *g_be_enemy_data[64];
static int g_be_consume;  /* What on_bullet_enemy returns */

static int on_bullet_enemy_test(uint8_t bi, uint8_t ei,
                                 void *bd, void *ed, void *user)
{
    if (g_be_hit_count < 64) {
        g_be_bullet_indices[g_be_hit_count] = bi;
        g_be_enemy_indices[g_be_hit_count] = ei;
        g_be_bullet_data[g_be_hit_count] = bd;
        g_be_enemy_data[g_be_hit_count] = ed;
    }
    g_be_hit_count++;
    return g_be_consume;
}

static int g_ep_hit_count;
static void *g_ep_enemy_data[32];

static void on_enemy_player_test(uint8_t ei, void *ed, void *user)
{
    if (g_ep_hit_count < 32) {
        g_ep_enemy_data[g_ep_hit_count] = ed;
    }
    g_ep_hit_count++;
}

static void reset_callbacks(void)
{
    g_be_hit_count = 0;
    g_ep_hit_count = 0;
    g_be_consume = 1;
    memset(g_be_bullet_data, 0, sizeof(g_be_bullet_data));
    memset(g_be_enemy_data, 0, sizeof(g_be_enemy_data));
    memset(g_ep_enemy_data, 0, sizeof(g_ep_enemy_data));
}

/*============================================================================
 * TESTS: Initialization
 *============================================================================*/

TEST(test_init_zeroes)
{
    retro_shmup_collider_t col;
    /* Set to garbage */
    memset(&col, 0xFF, sizeof(col));
    retro_shmup_collider_init(&col);
    ASSERT_EQ(col.bullets.count, 0);
    ASSERT_EQ(col.enemies.count, 0);
    ASSERT_EQ(col.bullet_enemy_hits, 0);
    ASSERT_EQ(col.enemy_player_hits, 0);
    ASSERT_EQ(col.enemy_bullet_player_hits, 0);
    ASSERT_EQ(col.synced_bullets, 0);
    ASSERT_EQ(col.synced_enemy_bullets, 0);
    ASSERT_EQ(col.synced_enemies, 0);
    ASSERT_TRUE(col.on_bullet_enemy == NULL);
    ASSERT_TRUE(col.on_enemy_player == NULL);
}

/*============================================================================
 * TESTS: Bullet sync
 *============================================================================*/

TEST(test_sync_bullets_empty_pool)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;

    retro_shmup_collider_init(&col);
    col.bullet_w = 16;
    col.bullet_h = 16;
    init_pool(&pool, 8);

    retro_shmup_collider_sync_bullets(&col, &pool, 0);
    ASSERT_EQ(col.bullets.count, 0);
    ASSERT_EQ(col.synced_bullets, 0);
}

TEST(test_sync_bullets_active_only)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;

    retro_shmup_collider_init(&col);
    col.bullet_w = 16;
    col.bullet_h = 16;
    init_pool(&pool, 8);

    /* Add 3 bullets, leave gaps */
    pool.projectiles[0].active = 1;
    pool.projectiles[0].x = 100; pool.projectiles[0].y = 200;
    pool.projectiles[2].active = 1;
    pool.projectiles[2].x = 150; pool.projectiles[2].y = 250;
    pool.projectiles[5].active = 1;
    pool.projectiles[5].x = 200; pool.projectiles[5].y = 300;

    retro_shmup_collider_sync_bullets(&col, &pool, 0);
    ASSERT_EQ(col.bullets.count, 3);
    ASSERT_EQ(col.synced_bullets, 3);
}

TEST(test_sync_bullets_world_to_screen_y)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    int16_t scroll_y = 500;

    retro_shmup_collider_init(&col);
    col.bullet_w = 16;
    col.bullet_h = 16;
    init_pool(&pool, 4);

    pool.projectiles[0].active = 1;
    pool.projectiles[0].x = 100;
    pool.projectiles[0].y = 600;  /* world Y */

    retro_shmup_collider_sync_bullets(&col, &pool, scroll_y);
    ASSERT_EQ(col.bullets.count, 1);
    ASSERT_EQ(col.bullets.x[0], 100);
    ASSERT_EQ(col.bullets.y[0], 100);  /* 600 - 500 = 100 screen Y */
}

TEST(test_sync_bullets_world_to_screen_xy)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;

    retro_shmup_collider_init(&col);
    col.bullet_w = 16;
    col.bullet_h = 16;
    init_pool(&pool, 4);

    pool.projectiles[0].active = 1;
    pool.projectiles[0].x = 148;
    pool.projectiles[0].y = 620;

    retro_shmup_collider_sync_bullets_ex(&col, &pool, 48, 500);
    ASSERT_EQ(col.bullets.count, 1);
    ASSERT_EQ(col.bullets.x[0], 100);
    ASSERT_EQ(col.bullets.y[0], 120);
}

TEST(test_sync_bullets_user_data_is_projectile_ptr)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;

    retro_shmup_collider_init(&col);
    col.bullet_w = 8;
    col.bullet_h = 8;
    init_pool(&pool, 4);

    pool.projectiles[1].active = 1;
    pool.projectiles[1].x = 50;
    pool.projectiles[1].y = 60;

    retro_shmup_collider_sync_bullets(&col, &pool, 0);
    ASSERT_EQ(col.bullets.count, 1);
    /* user_data should be pointer to the projectile */
    ASSERT_TRUE(col.bullets.user_data[0] == (void *)&pool.projectiles[1]);
}

TEST(test_sync_bullets_dimensions)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;

    retro_shmup_collider_init(&col);
    col.bullet_w = 12;
    col.bullet_h = 8;
    init_pool(&pool, 4);

    pool.projectiles[0].active = 1;
    pool.projectiles[0].x = 10;
    pool.projectiles[0].y = 20;

    retro_shmup_collider_sync_bullets(&col, &pool, 0);
    ASSERT_EQ(col.bullets.w[0], 12);
    ASSERT_EQ(col.bullets.h[0], 8);
}

/*============================================================================
 * TESTS: Enemy sync
 *============================================================================*/

TEST(test_sync_enemies_empty)
{
    retro_shmup_collider_t col;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.enemy_w = 32;
    col.enemy_h = 32;
    col.alive_state = ANIM_STATE_ALIVE;
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    retro_shmup_collider_sync_enemies(&col, &mgr, actors, 4);
    ASSERT_EQ(col.enemies.count, 0);
    ASSERT_EQ(col.synced_enemies, 0);
}

TEST(test_sync_enemies_active_only)
{
    retro_shmup_collider_t col;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.enemy_w = 32;
    col.enemy_h = 32;
    col.alive_state = ANIM_STATE_ALIVE;
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    /* Slot 0: active + alive */
    add_enemy(&mgr, actors, 0, 100, 50, ANIM_STATE_ALIVE);
    /* Slot 1: inactive */
    /* Slot 2: active + alive */
    add_enemy(&mgr, actors, 2, 200, 80, ANIM_STATE_ALIVE);
    /* Slot 3: active but EXPLODING (should be skipped) */
    add_enemy(&mgr, actors, 3, 300, 90, ANIM_STATE_EXPLODING);

    retro_shmup_collider_sync_enemies(&col, &mgr, actors, 4);
    ASSERT_EQ(col.enemies.count, 2);
    ASSERT_EQ(col.synced_enemies, 2);
}

TEST(test_sync_enemies_skips_exploding)
{
    retro_shmup_collider_t col;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[2];

    retro_shmup_collider_init(&col);
    col.enemy_w = 32;
    col.enemy_h = 32;
    col.alive_state = ANIM_STATE_ALIVE;
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    /* Both active, but one is exploding */
    add_enemy(&mgr, actors, 0, 100, 50, ANIM_STATE_EXPLODING);
    add_enemy(&mgr, actors, 1, 200, 80, ANIM_STATE_ALIVE);

    retro_shmup_collider_sync_enemies(&col, &mgr, actors, 2);
    ASSERT_EQ(col.enemies.count, 1);
    /* The synced enemy should be actors[1] */
    ASSERT_TRUE(col.enemies.user_data[0] == (void *)&actors[1]);
}

TEST(test_sync_enemies_user_data_is_actor_ptr)
{
    retro_shmup_collider_t col;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.enemy_w = 32;
    col.enemy_h = 32;
    col.alive_state = ANIM_STATE_ALIVE;
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    add_enemy(&mgr, actors, 2, 150, 60, ANIM_STATE_ALIVE);

    retro_shmup_collider_sync_enemies(&col, &mgr, actors, 4);
    ASSERT_EQ(col.enemies.count, 1);
    ASSERT_TRUE(col.enemies.user_data[0] == (void *)&actors[2]);
}

TEST(test_sync_enemies_screen_coords)
{
    retro_shmup_collider_t col;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[2];

    retro_shmup_collider_init(&col);
    col.enemy_w = 32;
    col.enemy_h = 32;
    col.alive_state = ANIM_STATE_ALIVE;
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    add_enemy(&mgr, actors, 0, 123, 456, ANIM_STATE_ALIVE);

    retro_shmup_collider_sync_enemies(&col, &mgr, actors, 2);
    ASSERT_EQ(col.enemies.x[0], 123);
    ASSERT_EQ(col.enemies.y[0], 456);
}

/*============================================================================
 * TESTS: Full update pipeline
 *============================================================================*/

TEST(test_update_no_entities_no_hits)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_bullet_enemy = on_bullet_enemy_test;
    col.on_enemy_player = on_enemy_player_test;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 100, 100, 0);

    ASSERT_EQ(col.bullet_enemy_hits, 0);
    ASSERT_EQ(col.enemy_player_hits, 0);
    ASSERT_EQ(g_be_hit_count, 0);
    ASSERT_EQ(g_ep_hit_count, 0);
}

TEST(test_update_bullet_hits_enemy)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_bullet_enemy = on_bullet_enemy_test;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();

    /* Bullet at (100, 600) world. scroll_y = 500 → screen (100, 100) */
    add_bullet(&pool, 100, 600);
    /* Enemy at screen (105, 105) with 32×32 box */
    add_enemy(&mgr, actors, 0, 105, 105, ANIM_STATE_ALIVE);

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 0, 0, 500);

    ASSERT_EQ(col.bullet_enemy_hits, 1);
    ASSERT_EQ(g_be_hit_count, 1);
    /* Verify user_data pointers */
    ASSERT_TRUE(g_be_bullet_data[0] == (void *)&pool.projectiles[0]);
    ASSERT_TRUE(g_be_enemy_data[0] == (void *)&actors[0]);
}

TEST(test_update_ex_camera_xy_hits_without_mutating_world_position)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32; col.enemy_h = 32;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_bullet_enemy = on_bullet_enemy_test;
    init_pool(&pool, 4);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();

    add_bullet(&pool, 150, 600);
    add_enemy(&mgr, actors, 0, 105, 105, ANIM_STATE_ALIVE);

    retro_shmup_collider_update_ex(&col, &pool, &mgr, actors, 4,
        0, 0, 50, 500);

    ASSERT_EQ(col.bullet_enemy_hits, 1);
    ASSERT_EQ(pool.projectiles[0].x, 150);
    ASSERT_EQ(pool.projectiles[0].y, 600);
}

TEST(test_update_bullet_misses_enemy)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_bullet_enemy = on_bullet_enemy_test;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();

    /* Bullet at screen (10, 10), enemy at (200, 200) - far apart */
    add_bullet(&pool, 10, 10);
    add_enemy(&mgr, actors, 0, 200, 200, ANIM_STATE_ALIVE);

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 0, 0, 0);

    ASSERT_EQ(col.bullet_enemy_hits, 0);
    ASSERT_EQ(g_be_hit_count, 0);
}

TEST(test_update_enemy_hits_player)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_enemy_player = on_enemy_player_test;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();

    /* Player at (100, 100), enemy overlapping at (90, 90) */
    add_enemy(&mgr, actors, 0, 90, 90, ANIM_STATE_ALIVE);

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 100, 100, 0);

    ASSERT_EQ(col.enemy_player_hits, 1);
    ASSERT_EQ(g_ep_hit_count, 1);
    ASSERT_TRUE(g_ep_enemy_data[0] == (void *)&actors[0]);
}

TEST(test_update_enemy_misses_player)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_enemy_player = on_enemy_player_test;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();

    /* Player at (100, 100), enemy far away at (0, 0) */
    add_enemy(&mgr, actors, 0, 0, 0, ANIM_STATE_ALIVE);

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 100, 100, 0);

    ASSERT_EQ(col.enemy_player_hits, 0);
    ASSERT_EQ(g_ep_hit_count, 0);
}

TEST(test_update_multiple_bullets_multiple_enemies)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_bullet_enemy = on_bullet_enemy_test;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();
    g_be_consume = 1;  /* Bullets consumed on hit */

    /* 2 bullets, 2 enemies */
    add_bullet(&pool, 50, 50);    /* Will hit enemy at (50, 50) */
    add_bullet(&pool, 200, 200);  /* Will hit enemy at (200, 200) */
    add_enemy(&mgr, actors, 0, 50, 50, ANIM_STATE_ALIVE);
    add_enemy(&mgr, actors, 1, 200, 200, ANIM_STATE_ALIVE);

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 0, 0, 0);

    ASSERT_EQ(col.bullet_enemy_hits, 2);
    ASSERT_EQ(g_be_hit_count, 2);
}

TEST(test_update_exploding_enemy_ignored)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_bullet_enemy = on_bullet_enemy_test;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();

    /* Bullet and enemy overlap, but enemy is exploding */
    add_bullet(&pool, 100, 100);
    add_enemy(&mgr, actors, 0, 100, 100, ANIM_STATE_EXPLODING);

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 0, 0, 0);

    ASSERT_EQ(col.bullet_enemy_hits, 0);
    ASSERT_EQ(col.synced_enemies, 0);  /* Exploding enemy not synced */
}

TEST(test_update_no_callback_no_crash)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    /* No callbacks set */
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    /* Overlapping bullet and enemy, but no callbacks - should not crash */
    add_bullet(&pool, 100, 100);
    add_enemy(&mgr, actors, 0, 100, 100, ANIM_STATE_ALIVE);

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 100, 100, 0);

    ASSERT_EQ(col.bullet_enemy_hits, 0);
    ASSERT_EQ(col.enemy_player_hits, 0);
}

TEST(test_update_piercing_bullet)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_bullet_enemy = on_bullet_enemy_test;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();
    g_be_consume = 0;  /* Piercing - bullet not consumed */

    /* One bullet overlapping two enemies */
    add_bullet(&pool, 100, 100);
    add_enemy(&mgr, actors, 0, 100, 100, ANIM_STATE_ALIVE);
    add_enemy(&mgr, actors, 1, 105, 100, ANIM_STATE_ALIVE);

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 0, 0, 0);

    /* Piercing bullet should hit BOTH enemies */
    ASSERT_EQ(g_be_hit_count, 2);
    ASSERT_EQ(col.bullet_enemy_hits, 2);
}

TEST(test_update_player_box_correct)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[2];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 20; col.player_h = 24;
    col.alive_state = ANIM_STATE_ALIVE;
    init_pool(&pool, 4);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 2, 50, 60, 0);

    ASSERT_EQ(col.player.x, 50);
    ASSERT_EQ(col.player.y, 60);
    ASSERT_EQ(col.player.right, 70);   /* 50 + 20 */
    ASSERT_EQ(col.player.bottom, 84);  /* 60 + 24 */
}

TEST(test_update_synced_counts)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    add_bullet(&pool, 10, 10);
    add_bullet(&pool, 20, 20);
    add_enemy(&mgr, actors, 0, 100, 100, ANIM_STATE_ALIVE);
    add_enemy(&mgr, actors, 1, 200, 200, ANIM_STATE_ALIVE);
    add_enemy(&mgr, actors, 2, 300, 300, ANIM_STATE_EXPLODING);  /* Not synced */

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 0, 0, 0);

    ASSERT_EQ(col.synced_bullets, 2);
    ASSERT_EQ(col.synced_enemies, 2);
}

TEST(test_update_scroll_y_affects_collision)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_bullet_enemy = on_bullet_enemy_test;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();

    /* Bullet at world (100, 1100), enemy at screen (100, 100) */
    add_bullet(&pool, 100, 1100);
    add_enemy(&mgr, actors, 0, 100, 100, ANIM_STATE_ALIVE);

    /* With scroll_y=1000: bullet screen Y = 1100-1000 = 100 → overlaps */
    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 0, 0, 1000);
    ASSERT_EQ(col.bullet_enemy_hits, 1);

    /* With scroll_y=0: bullet screen Y = 1100 → far from enemy at 100 */
    reset_callbacks();
    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 0, 0, 0);
    ASSERT_EQ(col.bullet_enemy_hits, 0);
}

TEST(test_update_both_bullet_enemy_and_enemy_player)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    col.on_bullet_enemy = on_bullet_enemy_test;
    col.on_enemy_player = on_enemy_player_test;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));
    reset_callbacks();
    g_be_consume = 1;

    /* Two enemies: one hit by bullet, one touching player */
    add_bullet(&pool, 50, 50);
    add_enemy(&mgr, actors, 0, 50, 50, ANIM_STATE_ALIVE);    /* Bullet target */
    add_enemy(&mgr, actors, 1, 100, 100, ANIM_STATE_ALIVE);  /* Player overlap */

    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 105, 105, 0);

    ASSERT_EQ(col.bullet_enemy_hits, 1);
    ASSERT_EQ(g_be_hit_count, 1);
    /* Note: enemy hit by bullet is removed from SoA, so only
     * the remaining enemy is tested against player */
    ASSERT_TRUE(col.enemy_player_hits >= 1);
    ASSERT_EQ(g_ep_hit_count, (int)col.enemy_player_hits);
}

/*============================================================================
 * TESTS: Enemy bullets vs player
 *============================================================================*/

TEST(test_enemy_bullet_hits_player_and_is_consumed)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    uint8_t hits;

    retro_shmup_collider_init(&col);
    col.enemy_bullet_w = 8; col.enemy_bullet_h = 8;
    col.player_w = 20; col.player_h = 24;
    col.on_enemy_bullet_player = on_enemy_player_test;
    init_pool(&pool, 4);
    reset_callbacks();

    /* World Y 560 becomes screen Y 60 after scroll conversion. */
    add_bullet(&pool, 55, 560);
    hits = retro_shmup_collider_update_enemy_bullets(
        &col, &pool, 50, 50, 500);

    ASSERT_EQ(hits, 1);
    ASSERT_EQ(col.enemy_bullet_player_hits, 1);
    ASSERT_EQ(col.synced_enemy_bullets, 1);
    ASSERT_EQ(g_ep_hit_count, 1);
    ASSERT_TRUE(g_ep_enemy_data[0] == (void *)&pool.projectiles[0]);
    ASSERT_EQ(pool.projectiles[0].active, 0);
    ASSERT_EQ(pool.active_count, 0);
}

TEST(test_enemy_bullet_ex_camera_xy_hits_without_mutating_world_position)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;

    retro_shmup_collider_init(&col);
    col.enemy_bullet_w = 8; col.enemy_bullet_h = 8;
    col.player_w = 20; col.player_h = 24;
    init_pool(&pool, 4);

    add_bullet(&pool, 155, 560);
    ASSERT_EQ(retro_shmup_collider_update_enemy_bullets_ex(
        &col, &pool, 50, 50, 100, 500), 1);
    ASSERT_EQ(pool.projectiles[0].x, 155);
    ASSERT_EQ(pool.projectiles[0].y, 560);
    ASSERT_EQ(pool.projectiles[0].active, 0);
}

TEST(test_enemy_bullet_miss_remains_active)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;

    retro_shmup_collider_init(&col);
    col.enemy_bullet_w = 8; col.enemy_bullet_h = 8;
    col.player_w = 20; col.player_h = 24;
    col.on_enemy_bullet_player = on_enemy_player_test;
    init_pool(&pool, 4);
    reset_callbacks();

    add_bullet(&pool, 200, 200);
    ASSERT_EQ(retro_shmup_collider_update_enemy_bullets(
        &col, &pool, 50, 50, 0), 0);
    ASSERT_EQ(g_ep_hit_count, 0);
    ASSERT_EQ(pool.projectiles[0].active, 1);
    ASSERT_EQ(pool.active_count, 1);
}

TEST(test_enemy_bullet_hit_without_callback_is_consumed)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;

    retro_shmup_collider_init(&col);
    col.enemy_bullet_w = 8; col.enemy_bullet_h = 8;
    col.player_w = 16; col.player_h = 16;
    init_pool(&pool, 2);

    add_bullet(&pool, 100, 100);
    ASSERT_EQ(retro_shmup_collider_update_enemy_bullets(
        &col, &pool, 100, 100, 0), 1);
    ASSERT_EQ(pool.projectiles[0].active, 0);
    ASSERT_EQ(pool.active_count, 0);
}

/*============================================================================
 * TESTS: Edge cases
 *============================================================================*/

TEST(test_inactive_enemy_not_synced)
{
    retro_shmup_collider_t col;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.enemy_w = 32;
    col.enemy_h = 32;
    col.alive_state = ANIM_STATE_ALIVE;
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    /* Enemy slot is not ACTIVE (default INACTIVE) but anim state is ALIVE */
    actors[0].anim_state = ANIM_STATE_ALIVE;

    retro_shmup_collider_sync_enemies(&col, &mgr, actors, 4);
    ASSERT_EQ(col.enemies.count, 0);
}

TEST(test_dying_enemy_not_synced)
{
    retro_shmup_collider_t col;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.enemy_w = 32;
    col.enemy_h = 32;
    col.alive_state = ANIM_STATE_ALIVE;
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    /* Enemy in DYING state (spawn manager-level state) */
    mgr.enemies[0].state = ENEMY_STATE_DYING;
    actors[0].anim_state = ANIM_STATE_ALIVE;

    retro_shmup_collider_sync_enemies(&col, &mgr, actors, 4);
    ASSERT_EQ(col.enemies.count, 0);
}

TEST(test_rebuilds_each_frame)
{
    retro_shmup_collider_t col;
    retro_projectile_pool_t pool;
    retro_spawn_manager_t mgr;
    retro_composite_actor_t actors[4];

    retro_shmup_collider_init(&col);
    col.bullet_w = 16; col.bullet_h = 16;
    col.enemy_w = 32;  col.enemy_h = 32;
    col.player_w = 16; col.player_h = 16;
    col.alive_state = ANIM_STATE_ALIVE;
    init_pool(&pool, 8);
    init_manager(&mgr);
    memset(actors, 0, sizeof(actors));

    /* Frame 1: 2 bullets, 1 enemy */
    add_bullet(&pool, 10, 10);
    add_bullet(&pool, 20, 20);
    add_enemy(&mgr, actors, 0, 100, 100, ANIM_STATE_ALIVE);
    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 0, 0, 0);
    ASSERT_EQ(col.synced_bullets, 2);
    ASSERT_EQ(col.synced_enemies, 1);

    /* Frame 2: deactivate one bullet, add another enemy */
    pool.projectiles[0].active = 0;
    add_enemy(&mgr, actors, 1, 200, 200, ANIM_STATE_ALIVE);
    retro_shmup_collider_update(&col, &pool, &mgr, actors, 4, 0, 0, 0);
    ASSERT_EQ(col.synced_bullets, 1);  /* Only 1 active now */
    ASSERT_EQ(col.synced_enemies, 2);  /* 2 enemies now */
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("=== shmup_collide unit tests ===\n\n");

    /* Init tests */
    printf("[Initialization]\n");
    RUN_TEST(test_init_zeroes);

    /* Bullet sync tests */
    printf("\n[Bullet Sync]\n");
    RUN_TEST(test_sync_bullets_empty_pool);
    RUN_TEST(test_sync_bullets_active_only);
    RUN_TEST(test_sync_bullets_world_to_screen_y);
    RUN_TEST(test_sync_bullets_world_to_screen_xy);
    RUN_TEST(test_sync_bullets_user_data_is_projectile_ptr);
    RUN_TEST(test_sync_bullets_dimensions);

    /* Enemy sync tests */
    printf("\n[Enemy Sync]\n");
    RUN_TEST(test_sync_enemies_empty);
    RUN_TEST(test_sync_enemies_active_only);
    RUN_TEST(test_sync_enemies_skips_exploding);
    RUN_TEST(test_sync_enemies_user_data_is_actor_ptr);
    RUN_TEST(test_sync_enemies_screen_coords);

    /* Full update tests */
    printf("\n[Full Update Pipeline]\n");
    RUN_TEST(test_update_no_entities_no_hits);
    RUN_TEST(test_update_bullet_hits_enemy);
    RUN_TEST(test_update_ex_camera_xy_hits_without_mutating_world_position);
    RUN_TEST(test_update_bullet_misses_enemy);
    RUN_TEST(test_update_enemy_hits_player);
    RUN_TEST(test_update_enemy_misses_player);
    RUN_TEST(test_update_multiple_bullets_multiple_enemies);
    RUN_TEST(test_update_exploding_enemy_ignored);
    RUN_TEST(test_update_no_callback_no_crash);
    RUN_TEST(test_update_piercing_bullet);
    RUN_TEST(test_update_player_box_correct);
    RUN_TEST(test_update_synced_counts);
    RUN_TEST(test_update_scroll_y_affects_collision);
    RUN_TEST(test_update_both_bullet_enemy_and_enemy_player);

    printf("\n[Enemy Bullets vs Player]\n");
    RUN_TEST(test_enemy_bullet_hits_player_and_is_consumed);
    RUN_TEST(test_enemy_bullet_ex_camera_xy_hits_without_mutating_world_position);
    RUN_TEST(test_enemy_bullet_miss_remains_active);
    RUN_TEST(test_enemy_bullet_hit_without_callback_is_consumed);

    /* Edge cases */
    printf("\n[Edge Cases]\n");
    RUN_TEST(test_inactive_enemy_not_synced);
    RUN_TEST(test_dying_enemy_not_synced);
    RUN_TEST(test_rebuilds_each_frame);

    /* Summary */
    printf("\n=== Results: %d passed, %d failed ===\n",
           g_tests_passed, g_tests_failed);

    return g_tests_failed > 0 ? 1 : 0;
}
