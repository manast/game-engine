/*
 * test_spawn.c - Unit tests for the spawn system
 * 
 * Tests trigger-based spawning, enemy pool management,
 * and spawn manager functionality.
 * 
 * Build: Host compilation (not DOS)
 * Run: ./build/bin/test_spawn
 */

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "retro/spawn.h"

/*============================================================================
 * TEST UTILITIES
 *============================================================================*/

static int g_tests_run = 0;
static int g_tests_passed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  %s... ", #name); \
    test_##name(); \
    g_tests_run++; \
    g_tests_passed++; \
    printf("PASSED\n"); \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf("FAILED at line %d: %s\n", __LINE__, #cond); \
        assert(cond); \
    } \
} while(0)

#define ASSERT_EQ(a, b) do { \
    if ((a) != (b)) { \
        printf("FAILED at line %d: %s == %s (%d != %d)\n", \
               __LINE__, #a, #b, (int)(a), (int)(b)); \
        assert((a) == (b)); \
    } \
} while(0)

/*============================================================================
 * TEST DATA
 *============================================================================*/

/* Enemy types for testing */
#define ENEMY_FIGHTER   0
#define ENEMY_BOMBER    1
#define ENEMY_BOSS      2

/* Path IDs for testing */
#define PATH_STRAIGHT   0
#define PATH_DIVE       1
#define PATH_CURVE      2

/* Simple test level */
static const retro_spawn_def_t test_spawns[] = {
    /* trigger_y, spawn_x, spawn_y, type, path, flags, delay */
    { 100, 160, -16, ENEMY_FIGHTER, PATH_DIVE, 0, 0 },
    { 150,  80, -16, ENEMY_FIGHTER, PATH_CURVE, 0, 0 },
    { 150, 240, -16, ENEMY_FIGHTER, PATH_CURVE, SPAWN_FLAG_MIRROR_X, 0 },
    { 200, 160, -16, ENEMY_BOMBER, PATH_STRAIGHT, 0, 0 },
    { 500, 160, -32, ENEMY_BOSS, PATH_STRAIGHT, SPAWN_FLAG_BOSS, 0 },
};
#define TEST_SPAWN_COUNT (sizeof(test_spawns) / sizeof(test_spawns[0]))

/* Delayed spawn test data */
static const retro_spawn_def_t delayed_spawns[] = {
    { 100, 160, -16, ENEMY_FIGHTER, PATH_DIVE, 0, 0 },
    { 100, 120, -16, ENEMY_FIGHTER, PATH_DIVE, 0, 10 },
    { 100, 200, -16, ENEMY_FIGHTER, PATH_DIVE, 0, 20 },
};
#define DELAYED_SPAWN_COUNT 3

/*============================================================================
 * CALLBACK TRACKING
 *============================================================================*/

static int g_spawn_callback_count = 0;
static int g_update_callback_count = 0;
static retro_spawn_def_t g_last_spawn_def;

static int8_t test_spawn_callback(const retro_spawn_def_t *def, 
                                  int16_t scroll_y, 
                                  void *user_data)
{
    g_spawn_callback_count++;
    g_last_spawn_def = *def;
    
    /* Find and activate slot */
    retro_spawn_manager_t *mgr = (retro_spawn_manager_t *)user_data;
    int8_t slot = retro_spawn_manager_find_free_slot(mgr);
    if (slot >= 0) {
        retro_spawn_manager_activate_slot(mgr, (uint8_t)slot, def, scroll_y);
    }
    return slot;
}

static uint8_t test_update_callback(retro_enemy_slot_t *enemy,
                                    int16_t scroll_y,
                                    void *user_data)
{
    g_update_callback_count++;
    
    /* Keep active if on screen */
    if (enemy->screen_y > 250) {
        return 0;  /* Deactivate */
    }
    return 1;  /* Keep active */
}

static void reset_callback_tracking(void)
{
    g_spawn_callback_count = 0;
    g_update_callback_count = 0;
    memset(&g_last_spawn_def, 0, sizeof(g_last_spawn_def));
}

/*============================================================================
 * INITIALIZATION TESTS
 *============================================================================*/

TEST(manager_init)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    ASSERT_EQ(mgr.spawn_count, TEST_SPAWN_COUNT);
    ASSERT_EQ(mgr.next_spawn_index, 0);
    ASSERT_EQ(mgr.active_count, 0);
    ASSERT_EQ(mgr.spawning_enabled, 1);
    ASSERT(mgr.spawns == test_spawns);
    
    /* All slots should be inactive */
    for (int i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        ASSERT_EQ(mgr.enemies[i].state, ENEMY_STATE_INACTIVE);
    }
}

TEST(manager_init_null_spawns)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, NULL, 0);
    
    ASSERT(mgr.spawns == NULL);
    ASSERT_EQ(mgr.spawn_count, 0);
    ASSERT_EQ(mgr.next_spawn_index, 0);
}

TEST(manager_reset)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* Simulate some activity */
    mgr.next_spawn_index = 3;
    mgr.active_count = 2;
    mgr.enemies[0].state = ENEMY_STATE_ACTIVE;
    mgr.enemies[1].state = ENEMY_STATE_ACTIVE;
    
    retro_spawn_manager_reset(&mgr);
    
    ASSERT_EQ(mgr.next_spawn_index, 0);
    ASSERT_EQ(mgr.active_count, 0);
    
    /* All slots should be inactive */
    for (int i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        ASSERT_EQ(mgr.enemies[i].state, ENEMY_STATE_INACTIVE);
    }
}

/*============================================================================
 * SPAWN TRIGGERING TESTS
 *============================================================================*/

TEST(spawn_not_triggered_before_position)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* Update with scroll before first trigger */
    retro_spawn_manager_update(&mgr, 50);
    
    ASSERT_EQ(mgr.active_count, 0);
    ASSERT_EQ(mgr.next_spawn_index, 0);
}

TEST(spawn_triggered_at_position)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* Update with scroll at first trigger */
    retro_spawn_manager_update(&mgr, 100);
    
    ASSERT_EQ(mgr.active_count, 1);
    ASSERT_EQ(mgr.next_spawn_index, 1);
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_ACTIVE);
    ASSERT_EQ(mgr.enemies[0].enemy_type, ENEMY_FIGHTER);
    ASSERT_EQ(mgr.enemies[0].screen_x, 160);
    ASSERT_EQ(mgr.enemies[0].screen_y, -16);
}

TEST(spawn_triggered_past_position)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* Update with scroll past first trigger */
    retro_spawn_manager_update(&mgr, 120);
    
    ASSERT_EQ(mgr.active_count, 1);
    ASSERT_EQ(mgr.next_spawn_index, 1);
}

TEST(spawn_multiple_same_trigger)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* Update past trigger_y=150 (two spawns at same trigger) */
    retro_spawn_manager_update(&mgr, 160);
    
    /* Should have first spawn (100) + two spawns (150) = 3 */
    ASSERT_EQ(mgr.active_count, 3);
    ASSERT_EQ(mgr.next_spawn_index, 3);
}

TEST(spawn_all_triggered)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* Update past all triggers */
    retro_spawn_manager_update(&mgr, 600);
    
    ASSERT_EQ(mgr.active_count, 5);
    ASSERT_EQ(mgr.next_spawn_index, TEST_SPAWN_COUNT);
}

TEST(spawn_is_triggered_utility)
{
    ASSERT_EQ(retro_spawn_is_triggered(&test_spawns[0], 50), 0);
    ASSERT_EQ(retro_spawn_is_triggered(&test_spawns[0], 100), 1);
    ASSERT_EQ(retro_spawn_is_triggered(&test_spawns[0], 150), 1);
}

/*============================================================================
 * SLOT MANAGEMENT TESTS
 *============================================================================*/

TEST(find_free_slot)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* First free slot should be 0 */
    ASSERT_EQ(retro_spawn_manager_find_free_slot(&mgr), 0);
    
    /* Occupy slot 0 */
    mgr.enemies[0].state = ENEMY_STATE_ACTIVE;
    ASSERT_EQ(retro_spawn_manager_find_free_slot(&mgr), 1);
    
    /* Occupy all slots */
    for (int i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        mgr.enemies[i].state = ENEMY_STATE_ACTIVE;
    }
    ASSERT_EQ(retro_spawn_manager_find_free_slot(&mgr), -1);
}

TEST(activate_slot)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    retro_spawn_manager_activate_slot(&mgr, 0, &test_spawns[0], 100);
    
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_ACTIVE);
    ASSERT_EQ(mgr.enemies[0].enemy_type, ENEMY_FIGHTER);
    ASSERT_EQ(mgr.enemies[0].path_id, PATH_DIVE);
    ASSERT_EQ(mgr.enemies[0].screen_x, 160);
    ASSERT_EQ(mgr.enemies[0].screen_y, -16);
    ASSERT_EQ(mgr.active_count, 1);
}

TEST(deactivate_slot)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    retro_spawn_manager_activate_slot(&mgr, 0, &test_spawns[0], 100);
    ASSERT_EQ(mgr.active_count, 1);
    
    retro_spawn_manager_deactivate_slot(&mgr, 0);
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_INACTIVE);
    ASSERT_EQ(mgr.active_count, 0);
}

TEST(kill_enemy)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    retro_spawn_manager_activate_slot(&mgr, 0, &test_spawns[0], 100);
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_ACTIVE);
    
    retro_spawn_manager_kill_enemy(&mgr, 0);
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_DYING);
    /* Active count unchanged until deactivated */
    ASSERT_EQ(mgr.active_count, 1);
}

/*============================================================================
 * CALLBACK TESTS
 *============================================================================*/

TEST(spawn_callback_called)
{
    retro_spawn_manager_t mgr;
    
    reset_callback_tracking();
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_set_spawn_callback(&mgr, test_spawn_callback, &mgr);
    
    retro_spawn_manager_update(&mgr, 100);
    
    ASSERT_EQ(g_spawn_callback_count, 1);
    ASSERT_EQ(g_last_spawn_def.trigger_y, 100);
    ASSERT_EQ(g_last_spawn_def.enemy_type, ENEMY_FIGHTER);
}

TEST(spawn_callback_multiple)
{
    retro_spawn_manager_t mgr;
    
    reset_callback_tracking();
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_set_spawn_callback(&mgr, test_spawn_callback, &mgr);
    
    /* Trigger all spawns */
    retro_spawn_manager_update(&mgr, 600);
    
    ASSERT_EQ(g_spawn_callback_count, TEST_SPAWN_COUNT);
}

TEST(update_callback_called)
{
    retro_spawn_manager_t mgr;
    
    reset_callback_tracking();
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_set_update_callback(&mgr, test_update_callback);
    
    /* Spawn one enemy - update happens BEFORE spawn, so no callback yet */
    retro_spawn_manager_update(&mgr, 100);
    ASSERT_EQ(mgr.active_count, 1);
    ASSERT_EQ(g_update_callback_count, 0);  /* New enemy not updated same frame */
    
    /* Next update - callback called for the spawned enemy */
    retro_spawn_manager_update(&mgr, 100);
    ASSERT_EQ(g_update_callback_count, 1);
    
    /* One more update */
    retro_spawn_manager_update(&mgr, 100);
    ASSERT_EQ(g_update_callback_count, 2);
}

TEST(update_callback_deactivates)
{
    retro_spawn_manager_t mgr;
    
    reset_callback_tracking();
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_set_update_callback(&mgr, test_update_callback);
    
    /* Spawn enemy */
    retro_spawn_manager_update(&mgr, 100);
    ASSERT_EQ(mgr.active_count, 1);
    
    /* Move enemy off screen (callback will return 0) */
    mgr.enemies[0].screen_y = 300;
    retro_spawn_manager_update(&mgr, 100);
    
    ASSERT_EQ(mgr.active_count, 0);
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_INACTIVE);
}

/*============================================================================
 * SPAWN DELAY TESTS
 *============================================================================*/

TEST(spawn_delay)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, delayed_spawns, DELAYED_SPAWN_COUNT);
    
    /* All trigger at 100 */
    retro_spawn_manager_update(&mgr, 100);
    
    /* First has no delay - should be active */
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_ACTIVE);
    
    /* Second and third have delays - should be spawning */
    ASSERT_EQ(mgr.enemies[1].state, ENEMY_STATE_SPAWNING);
    ASSERT_EQ(mgr.enemies[1].spawn_delay, 10);
    
    ASSERT_EQ(mgr.enemies[2].state, ENEMY_STATE_SPAWNING);
    ASSERT_EQ(mgr.enemies[2].spawn_delay, 20);
}

TEST(spawn_delay_countdown)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, delayed_spawns, DELAYED_SPAWN_COUNT);
    
    /* Trigger spawns */
    retro_spawn_manager_update(&mgr, 100);
    ASSERT_EQ(mgr.enemies[1].spawn_delay, 10);
    
    /* Update 5 times - delay goes from 10 to 5 */
    for (int i = 0; i < 5; i++) {
        retro_spawn_manager_update(&mgr, 100);
    }
    ASSERT_EQ(mgr.enemies[1].spawn_delay, 5);
    ASSERT_EQ(mgr.enemies[1].state, ENEMY_STATE_SPAWNING);
    
    /* Update 5 more times - delay goes from 5 to 0 */
    for (int i = 0; i < 5; i++) {
        retro_spawn_manager_update(&mgr, 100);
    }
    ASSERT_EQ(mgr.enemies[1].spawn_delay, 0);
    ASSERT_EQ(mgr.enemies[1].state, ENEMY_STATE_SPAWNING);  /* Still spawning at 0 */
    
    /* One more update to transition to active */
    retro_spawn_manager_update(&mgr, 100);
    ASSERT_EQ(mgr.enemies[1].state, ENEMY_STATE_ACTIVE);
}

/*============================================================================
 * FLAGS TESTS
 *============================================================================*/

TEST(spawn_with_flags)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* Spawn with MIRROR_X flag (third spawn) */
    retro_spawn_manager_update(&mgr, 160);
    
    ASSERT_EQ(mgr.enemies[2].flags, SPAWN_FLAG_MIRROR_X);
}

TEST(spawn_boss_flag)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* Spawn boss (last spawn) */
    retro_spawn_manager_update(&mgr, 600);
    
    /* Find boss slot */
    int boss_slot = -1;
    for (int i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        if (mgr.enemies[i].flags & SPAWN_FLAG_BOSS) {
            boss_slot = i;
            break;
        }
    }
    ASSERT(boss_slot >= 0);
    ASSERT_EQ(mgr.enemies[boss_slot].enemy_type, ENEMY_BOSS);
}

/*============================================================================
 * ENABLE/DISABLE TESTS
 *============================================================================*/

TEST(spawning_disabled)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* Disable spawning */
    retro_spawn_manager_enable(&mgr, 0);
    
    retro_spawn_manager_update(&mgr, 600);
    
    /* Nothing should spawn */
    ASSERT_EQ(mgr.active_count, 0);
    ASSERT_EQ(mgr.next_spawn_index, 0);
}

TEST(spawning_reenabled)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    retro_spawn_manager_enable(&mgr, 0);
    retro_spawn_manager_update(&mgr, 100);
    ASSERT_EQ(mgr.active_count, 0);
    
    retro_spawn_manager_enable(&mgr, 1);
    retro_spawn_manager_update(&mgr, 100);
    ASSERT_EQ(mgr.active_count, 1);
}

/*============================================================================
 * COORDINATE CONVERSION TESTS
 *============================================================================*/

TEST(screen_to_world)
{
    int16_t world_x, world_y;
    
    retro_spawn_screen_to_world(100, 50, 200, 300, &world_x, &world_y);
    
    ASSERT_EQ(world_x, 300);
    ASSERT_EQ(world_y, 350);
}

TEST(world_to_screen)
{
    int16_t screen_x, screen_y;
    
    retro_spawn_world_to_screen(300, 350, 200, 300, &screen_x, &screen_y);
    
    ASSERT_EQ(screen_x, 100);
    ASSERT_EQ(screen_y, 50);
}

TEST(coordinate_roundtrip)
{
    int16_t world_x, world_y;
    int16_t screen_x, screen_y;
    int16_t scroll_x = 150, scroll_y = 250;
    
    /* Screen -> World -> Screen */
    retro_spawn_screen_to_world(80, 60, scroll_x, scroll_y, &world_x, &world_y);
    retro_spawn_world_to_screen(world_x, world_y, scroll_x, scroll_y, &screen_x, &screen_y);
    
    ASSERT_EQ(screen_x, 80);
    ASSERT_EQ(screen_y, 60);
}

/*============================================================================
 * POOL CAPACITY TESTS
 *============================================================================*/

TEST(pool_full)
{
    retro_spawn_manager_t mgr;
    
    /* Create spawn data with more than RETRO_SPAWN_MAX_ACTIVE enemies */
    retro_spawn_def_t many_spawns[20];
    for (int i = 0; i < 20; i++) {
        many_spawns[i].trigger_y = 100;
        many_spawns[i].spawn_x = 160;
        many_spawns[i].spawn_y = -16;
        many_spawns[i].enemy_type = ENEMY_FIGHTER;
        many_spawns[i].path_id = PATH_STRAIGHT;
        many_spawns[i].flags = 0;
        many_spawns[i].delay = 0;
    }
    
    retro_spawn_manager_init(&mgr, many_spawns, 20);
    retro_spawn_manager_update(&mgr, 100);
    
    /* Should max out at RETRO_SPAWN_MAX_ACTIVE */
    ASSERT_EQ(mgr.active_count, RETRO_SPAWN_MAX_ACTIVE);
}

TEST(slot_reuse)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    /* Spawn first enemy */
    retro_spawn_manager_update(&mgr, 100);
    ASSERT_EQ(mgr.active_count, 1);
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_ACTIVE);
    
    /* Deactivate it */
    retro_spawn_manager_deactivate_slot(&mgr, 0);
    ASSERT_EQ(mgr.active_count, 0);
    
    /* Next spawn should reuse slot 0 */
    retro_spawn_manager_update(&mgr, 160);
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_ACTIVE);
}

/*============================================================================
 * QUERY TESTS
 *============================================================================*/

TEST(active_count)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    ASSERT_EQ(retro_spawn_manager_active_count(&mgr), 0);
    
    retro_spawn_manager_update(&mgr, 100);
    ASSERT_EQ(retro_spawn_manager_active_count(&mgr), 1);
    
    retro_spawn_manager_update(&mgr, 160);
    ASSERT_EQ(retro_spawn_manager_active_count(&mgr), 3);
}

TEST(get_enemies)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    
    retro_enemy_slot_t *enemies = retro_spawn_manager_get_enemies(&mgr);
    
    ASSERT(enemies == mgr.enemies);
    ASSERT(enemies != NULL);
}

/*============================================================================
 * DEATH AND EXIT TESTS
 *============================================================================*/

TEST(kill_enemy_sets_dying_and_timer)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_update(&mgr, 100);
    
    /* Enemy should be active */
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_ACTIVE);
    
    /* Kill enemy */
    retro_spawn_manager_kill_enemy(&mgr, 0);
    
    /* Should now be dying with default timer (30 frames) */
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_DYING);
    ASSERT_EQ(mgr.enemies[0].death_timer, 30);
    ASSERT_EQ(mgr.enemies[0].anim_frame, 0);
}

TEST(kill_enemy_ex_custom_duration)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_update(&mgr, 100);
    
    /* Kill with custom duration */
    retro_spawn_manager_kill_enemy_ex(&mgr, 0, 60);
    
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_DYING);
    ASSERT_EQ(mgr.enemies[0].death_timer, 60);
}

TEST(death_complete_when_timer_zero)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_update(&mgr, 100);
    
    /* Kill with short duration */
    retro_spawn_manager_kill_enemy_ex(&mgr, 0, 3);
    
    ASSERT_EQ(retro_enemy_death_complete(&mgr.enemies[0]), 0);  /* Not complete yet */
    
    /* Manually decrement timer to simulate frames */
    mgr.enemies[0].death_timer = 0;
    
    ASSERT_EQ(retro_enemy_death_complete(&mgr.enemies[0]), 1);  /* Now complete */
}

TEST(death_complete_requires_dying_state)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_update(&mgr, 100);
    
    /* Active enemy with timer=0 should NOT report death complete */
    mgr.enemies[0].death_timer = 0;
    ASSERT_EQ(retro_enemy_death_complete(&mgr.enemies[0]), 0);
}

TEST(set_exiting)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_update(&mgr, 100);
    
    /* Set to exiting */
    retro_spawn_manager_set_exiting(&mgr, 0);
    
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_EXITING);
    ASSERT_EQ(mgr.enemies[0].anim_frame, 0);  /* Reset for exit animation */
}

TEST(set_exiting_from_dying)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_update(&mgr, 100);
    
    /* Kill enemy first */
    retro_spawn_manager_kill_enemy(&mgr, 0);
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_DYING);
    
    /* Can transition from dying to exiting (e.g., death anim done, now exit) */
    retro_spawn_manager_set_exiting(&mgr, 0);
    ASSERT_EQ(mgr.enemies[0].state, ENEMY_STATE_EXITING);
}

TEST(is_offscreen_checks_all_edges)
{
    retro_enemy_slot_t enemy;
    
    /* On screen */
    enemy.screen_x = 160;
    enemy.screen_y = 100;
    ASSERT_EQ(retro_enemy_is_offscreen(&enemy, 16), 0);
    
    /* Off bottom */
    enemy.screen_y = 220;
    ASSERT_EQ(retro_enemy_is_offscreen(&enemy, 16), 1);
    
    /* Off top */
    enemy.screen_y = -20;
    ASSERT_EQ(retro_enemy_is_offscreen(&enemy, 16), 1);
    
    /* Off right */
    enemy.screen_y = 100;
    enemy.screen_x = 340;
    ASSERT_EQ(retro_enemy_is_offscreen(&enemy, 16), 1);
    
    /* Off left */
    enemy.screen_x = -20;
    ASSERT_EQ(retro_enemy_is_offscreen(&enemy, 16), 1);
}

TEST(is_offscreen_respects_margin)
{
    retro_enemy_slot_t enemy;
    
    /* Just at edge with small margin - not off screen */
    enemy.screen_x = 160;
    enemy.screen_y = 210;  /* 200 + 10 margin = 210 threshold */
    ASSERT_EQ(retro_enemy_is_offscreen(&enemy, 10), 0);
    
    /* Past edge with margin */
    enemy.screen_y = 215;
    ASSERT_EQ(retro_enemy_is_offscreen(&enemy, 10), 1);
    
    /* Larger margin keeps it on screen */
    ASSERT_EQ(retro_enemy_is_offscreen(&enemy, 20), 0);
}

TEST(death_timer_and_anim_frame_init)
{
    retro_spawn_manager_t mgr;
    
    retro_spawn_manager_init(&mgr, test_spawns, TEST_SPAWN_COUNT);
    retro_spawn_manager_update(&mgr, 100);
    
    /* New enemy should have timer and frame initialized to 0 */
    ASSERT_EQ(mgr.enemies[0].death_timer, 0);
    ASSERT_EQ(mgr.enemies[0].anim_frame, 0);
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("Running spawn system tests...\n\n");
    
    printf("Initialization tests:\n");
    RUN_TEST(manager_init);
    RUN_TEST(manager_init_null_spawns);
    RUN_TEST(manager_reset);
    
    printf("\nSpawn triggering tests:\n");
    RUN_TEST(spawn_not_triggered_before_position);
    RUN_TEST(spawn_triggered_at_position);
    RUN_TEST(spawn_triggered_past_position);
    RUN_TEST(spawn_multiple_same_trigger);
    RUN_TEST(spawn_all_triggered);
    RUN_TEST(spawn_is_triggered_utility);
    
    printf("\nSlot management tests:\n");
    RUN_TEST(find_free_slot);
    RUN_TEST(activate_slot);
    RUN_TEST(deactivate_slot);
    RUN_TEST(kill_enemy);
    
    printf("\nCallback tests:\n");
    RUN_TEST(spawn_callback_called);
    RUN_TEST(spawn_callback_multiple);
    RUN_TEST(update_callback_called);
    RUN_TEST(update_callback_deactivates);
    
    printf("\nSpawn delay tests:\n");
    RUN_TEST(spawn_delay);
    RUN_TEST(spawn_delay_countdown);
    
    printf("\nFlags tests:\n");
    RUN_TEST(spawn_with_flags);
    RUN_TEST(spawn_boss_flag);
    
    printf("\nEnable/disable tests:\n");
    RUN_TEST(spawning_disabled);
    RUN_TEST(spawning_reenabled);
    
    printf("\nCoordinate conversion tests:\n");
    RUN_TEST(screen_to_world);
    RUN_TEST(world_to_screen);
    RUN_TEST(coordinate_roundtrip);
    
    printf("\nPool capacity tests:\n");
    RUN_TEST(pool_full);
    RUN_TEST(slot_reuse);
    
    printf("\nQuery tests:\n");
    RUN_TEST(active_count);
    RUN_TEST(get_enemies);
    
    printf("\nDeath and exit tests:\n");
    RUN_TEST(kill_enemy_sets_dying_and_timer);
    RUN_TEST(kill_enemy_ex_custom_duration);
    RUN_TEST(death_complete_when_timer_zero);
    RUN_TEST(death_complete_requires_dying_state);
    RUN_TEST(set_exiting);
    RUN_TEST(set_exiting_from_dying);
    RUN_TEST(is_offscreen_checks_all_edges);
    RUN_TEST(is_offscreen_respects_margin);
    RUN_TEST(death_timer_and_anim_frame_init);
    
    printf("\n========================================\n");
    printf("Tests: %d/%d passed\n", g_tests_passed, g_tests_run);
    printf("========================================\n");
    
    return g_tests_passed == g_tests_run ? 0 : 1;
}
