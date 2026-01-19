/*
 * test_path.c - Unit tests for the keyframe path system
 * 
 * Tests path initialization, interpolation, modes (ONCE/LOOP/PINGPONG),
 * and control functions (pause/resume/set_time).
 * 
 * Build: Host compilation (not DOS)
 * Run: ./build/bin/test_path
 */

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "retro/path.h"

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

/* Simple 2-keyframe path: (0,0) at t=0 to (100,50) at t=10 */
static const retro_path_keyframe_t simple_path[] = {
    { 0, 0, 0 },
    { 100, 50, 10 }
};
#define SIMPLE_PATH_COUNT 2

/* 3-keyframe path for more complex tests */
static const retro_path_keyframe_t three_point_path[] = {
    { 0, 0, 0 },
    { 100, 0, 10 },
    { 100, 100, 20 }
};
#define THREE_POINT_COUNT 3

/* 4-keyframe loop path */
static const retro_path_keyframe_t square_path[] = {
    { 0, 0, 0 },
    { 100, 0, 10 },
    { 100, 100, 20 },
    { 0, 100, 30 }
};
#define SQUARE_PATH_COUNT 4

/* Path with non-zero start time */
static const retro_path_keyframe_t delayed_start_path[] = {
    { 50, 50, 5 },    /* First keyframe at t=5 */
    { 150, 100, 15 }  /* Second keyframe at t=15 */
};
#define DELAYED_START_COUNT 2

/*============================================================================
 * INITIALIZATION TESTS
 *============================================================================*/

TEST(init_sets_defaults)
{
    retro_path_t path;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    ASSERT_EQ(path.keyframe_count, 2);
    ASSERT_EQ(path.current_keyframe, 1);  /* Heading toward keyframe 1 */
    ASSERT_EQ(path.current_time, 0);
    ASSERT_EQ(path.state, RETRO_PATH_PLAYING);
    ASSERT_EQ(path.mode, RETRO_PATH_ONCE);
    ASSERT_EQ(path.direction, 1);
    
    /* Initial position should be first keyframe */
    ASSERT_EQ(path.current_x, 0);
    ASSERT_EQ(path.current_y, 0);
}

TEST(init_different_modes)
{
    retro_path_t path;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_LOOP);
    ASSERT_EQ(path.mode, RETRO_PATH_LOOP);
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_PINGPONG);
    ASSERT_EQ(path.mode, RETRO_PATH_PINGPONG);
}

TEST(reset_restores_initial_state)
{
    retro_path_t path;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Advance the path */
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    ASSERT(path.current_time > 0);
    
    /* Reset */
    retro_path_reset(&path);
    
    ASSERT_EQ(path.current_time, 0);
    ASSERT_EQ(path.current_keyframe, 1);
    ASSERT_EQ(path.state, RETRO_PATH_PLAYING);
    ASSERT_EQ(path.current_x, 0);
    ASSERT_EQ(path.current_y, 0);
}

/*============================================================================
 * INTERPOLATION TESTS
 *============================================================================*/

TEST(interpolation_at_start)
{
    retro_path_t path;
    int16_t x, y;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    retro_path_get_position(&path, &x, &y);
    
    /* At t=0, should be at first keyframe */
    ASSERT_EQ(x, 0);
    ASSERT_EQ(y, 0);
}

TEST(interpolation_midpoint)
{
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Advance to t=5 (midpoint between 0 and 10) */
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    /* At t=5, should be at (50, 25) - halfway */
    ASSERT_EQ(x, 50);
    ASSERT_EQ(y, 25);
}

TEST(interpolation_at_end)
{
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Advance to t=10 (end) */
    for (i = 0; i < 10; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    /* At t=10, should be at end keyframe */
    ASSERT_EQ(x, 100);
    ASSERT_EQ(y, 50);
}

TEST(interpolation_quarter_point)
{
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Advance to t=2 (20% of the way from 0 to 10) */
    for (i = 0; i < 2; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    /* At t=2: x = 0 + (100-0)*2/10 = 20, y = 0 + (50-0)*2/10 = 10 */
    ASSERT_EQ(x, 20);
    ASSERT_EQ(y, 10);
}

TEST(interpolation_multi_segment)
{
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, three_point_path, THREE_POINT_COUNT, RETRO_PATH_ONCE);
    
    /* Advance to t=5 (midpoint of first segment) */
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &x, &y);
    ASSERT_EQ(x, 50);  /* Halfway from 0 to 100 */
    ASSERT_EQ(y, 0);   /* Y stays at 0 */
    
    /* Advance to t=15 (midpoint of second segment) */
    for (i = 0; i < 10; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &x, &y);
    ASSERT_EQ(x, 100);  /* X stays at 100 */
    ASSERT_EQ(y, 50);   /* Halfway from 0 to 100 */
}

TEST(interpolation_negative_values)
{
    static const retro_path_keyframe_t neg_path[] = {
        { -50, -100, 0 },
        { 50, 100, 10 }
    };
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, neg_path, 2, RETRO_PATH_ONCE);
    
    /* At start */
    retro_path_get_position(&path, &x, &y);
    ASSERT_EQ(x, -50);
    ASSERT_EQ(y, -100);
    
    /* At midpoint */
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &x, &y);
    ASSERT_EQ(x, 0);   /* -50 + (50-(-50))*5/10 = -50 + 50 = 0 */
    ASSERT_EQ(y, 0);   /* -100 + (100-(-100))*5/10 = -100 + 100 = 0 */
}

/*============================================================================
 * ONCE MODE TESTS
 *============================================================================*/

TEST(once_mode_finishes)
{
    retro_path_t path;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    ASSERT_EQ(retro_path_is_finished(&path), 0);
    
    /* Advance past end */
    for (i = 0; i < 15; i++) {
        retro_path_update(&path);
    }
    
    ASSERT_EQ(retro_path_is_finished(&path), 1);
    ASSERT_EQ(path.state, RETRO_PATH_FINISHED);
}

TEST(once_mode_stops_at_end)
{
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Advance way past end */
    for (i = 0; i < 100; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    /* Should stay at last keyframe */
    ASSERT_EQ(x, 100);
    ASSERT_EQ(y, 50);
}

/*============================================================================
 * LOOP MODE TESTS
 *============================================================================*/

TEST(loop_mode_wraps)
{
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_LOOP);
    
    /* Advance to end (t=10) */
    for (i = 0; i < 10; i++) {
        retro_path_update(&path);
    }
    
    /* Should have looped, now at beginning again */
    ASSERT_EQ(retro_path_is_finished(&path), 0);
    
    /* Advance a bit more */
    for (i = 0; i < 2; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    /* Should be at t=2 equivalent position (looped) */
    ASSERT_EQ(x, 20);
    ASSERT_EQ(y, 10);
}

TEST(loop_mode_multiple_loops)
{
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_LOOP);
    
    /* Run through 3 complete loops + 5 frames */
    for (i = 0; i < 35; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    /* Should be at t=5 equivalent (halfway) */
    ASSERT_EQ(x, 50);
    ASSERT_EQ(y, 25);
    ASSERT_EQ(retro_path_is_finished(&path), 0);
}

/*============================================================================
 * PINGPONG MODE TESTS
 *============================================================================*/

TEST(pingpong_mode_reverses)
{
    retro_path_t path;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_PINGPONG);
    
    /* Advance to end (t=10) */
    for (i = 0; i < 10; i++) {
        retro_path_update(&path);
    }
    
    /* Should have reversed direction */
    ASSERT_EQ(path.direction, -1);
    ASSERT_EQ(retro_path_is_finished(&path), 0);
}

TEST(pingpong_returns_to_start)
{
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_PINGPONG);
    
    /* Go forward (10 frames) then backward (10 frames) = back to start */
    for (i = 0; i < 20; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    /* Should be back at start */
    ASSERT_EQ(x, 0);
    ASSERT_EQ(y, 0);
    ASSERT_EQ(path.direction, 1);  /* Going forward again */
}

/*============================================================================
 * PAUSE/RESUME TESTS
 *============================================================================*/

TEST(pause_stops_update)
{
    retro_path_t path;
    int16_t x1, y1, x2, y2;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Advance a bit */
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &x1, &y1);
    
    /* Pause */
    retro_path_pause(&path);
    ASSERT_EQ(path.state, RETRO_PATH_PAUSED);
    
    /* Try to advance */
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &x2, &y2);
    
    /* Position should not have changed */
    ASSERT_EQ(x1, x2);
    ASSERT_EQ(y1, y2);
}

TEST(resume_continues_update)
{
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Advance a bit */
    for (i = 0; i < 3; i++) {
        retro_path_update(&path);
    }
    
    /* Pause and resume */
    retro_path_pause(&path);
    retro_path_resume(&path);
    ASSERT_EQ(path.state, RETRO_PATH_PLAYING);
    
    /* Advance more */
    for (i = 0; i < 2; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    /* Should be at t=5 total */
    ASSERT_EQ(x, 50);
    ASSERT_EQ(y, 25);
}

TEST(pause_only_from_playing)
{
    retro_path_t path;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Finish the path */
    path.state = RETRO_PATH_FINISHED;
    
    /* Try to pause - should have no effect */
    retro_path_pause(&path);
    ASSERT_EQ(path.state, RETRO_PATH_FINISHED);
}

TEST(resume_only_from_paused)
{
    retro_path_t path;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Try to resume while playing - should have no effect */
    retro_path_resume(&path);
    ASSERT_EQ(path.state, RETRO_PATH_PLAYING);
    
    /* Finish the path */
    path.state = RETRO_PATH_FINISHED;
    
    /* Try to resume from finished - should have no effect */
    retro_path_resume(&path);
    ASSERT_EQ(path.state, RETRO_PATH_FINISHED);
}

/*============================================================================
 * SET_TIME TESTS
 *============================================================================*/

TEST(set_time_changes_position)
{
    retro_path_t path;
    int16_t x, y;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Jump to t=5 */
    retro_path_set_time(&path, 5);
    
    ASSERT_EQ(path.current_time, 5);
    
    /* Update to calculate new position */
    retro_path_update(&path);
    retro_path_get_position(&path, &x, &y);
    
    /* Should be near midpoint (t=6 now after update) */
    ASSERT_EQ(x, 60);
    ASSERT_EQ(y, 30);
}

TEST(set_time_finds_correct_segment)
{
    retro_path_t path;
    
    retro_path_init(&path, three_point_path, THREE_POINT_COUNT, RETRO_PATH_ONCE);
    
    /* Jump to t=15 (second segment) */
    retro_path_set_time(&path, 15);
    
    /* Should be targeting keyframe 2 */
    ASSERT_EQ(path.current_keyframe, 2);
}

TEST(set_time_resumes_from_paused)
{
    retro_path_t path;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Pause */
    retro_path_pause(&path);
    ASSERT_EQ(path.state, RETRO_PATH_PAUSED);
    
    /* Set time - should stay paused */
    retro_path_set_time(&path, 5);
    ASSERT_EQ(path.state, RETRO_PATH_PAUSED);
}

TEST(set_time_from_finished)
{
    retro_path_t path;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Finish the path */
    for (i = 0; i < 20; i++) {
        retro_path_update(&path);
    }
    ASSERT_EQ(path.state, RETRO_PATH_FINISHED);
    
    /* Set time - should resume playing */
    retro_path_set_time(&path, 5);
    ASSERT_EQ(path.state, RETRO_PATH_PLAYING);
}

/*============================================================================
 * RESET VS SET_TIME TESTS
 * 
 * IMPORTANT DISCOVERY: set_time() does NOT update current_x/y immediately!
 * It only sets current_time and current_keyframe. The position is updated
 * on the next call to retro_path_update().
 * 
 * reset() DOES update current_x/y to keyframe 0's position immediately.
 * 
 * This matters when respawning enemies or restarting paths - use reset()
 * not set_time(0) to ensure the path starts at the correct position.
 *============================================================================*/

TEST(reset_updates_position_immediately)
{
    retro_path_t path;
    int i;
    int16_t x, y;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_LOOP);
    
    /* Advance path to middle */
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &x, &y);
    ASSERT(x > 0);  /* Should have moved from (0,0) */
    
    /* Reset - position should be at keyframe 0 IMMEDIATELY (no update needed) */
    retro_path_reset(&path);
    retro_path_get_position(&path, &x, &y);
    
    ASSERT_EQ(x, 0);
    ASSERT_EQ(y, 0);
}

TEST(set_time_zero_does_not_update_position)
{
    retro_path_t path;
    int i;
    int16_t x, y;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_LOOP);
    
    /* Advance path to middle */
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &x, &y);
    
    /* Save the current position */
    int16_t old_x = x;
    int16_t old_y = y;
    ASSERT(old_x > 0);  /* Sanity check - should have moved */
    
    /* set_time(0) does NOT update current_x/y - this is the documented behavior */
    retro_path_set_time(&path, 0);
    retro_path_get_position(&path, &x, &y);
    
    /* Position is UNCHANGED until update() is called */
    ASSERT_EQ(x, old_x);
    ASSERT_EQ(y, old_y);
    
    /* Time IS changed */
    ASSERT_EQ(path.current_time, 0);
}

TEST(set_time_zero_then_update_moves_to_start)
{
    retro_path_t path;
    int i;
    int16_t x, y;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_LOOP);
    
    /* Advance path to middle */
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    
    /* set_time(0) then update() */
    retro_path_set_time(&path, 0);
    retro_path_update(&path);  /* NOW position is calculated */
    retro_path_get_position(&path, &x, &y);
    
    /* After update, position is at t=1 (interpolated from keyframe 0 toward 1) */
    ASSERT_EQ(path.current_time, 1);
    ASSERT_EQ(x, 10);  /* 10% of the way to (100,50) */
    ASSERT_EQ(y, 5);
}

TEST(reset_vs_set_time_for_respawn)
{
    retro_path_t path;
    int i;
    int16_t reset_x, reset_y;
    int16_t settime_x, settime_y;
    
    /* Test 1: Using reset() - CORRECT for respawning */
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_LOOP);
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    
    retro_path_reset(&path);
    retro_path_get_position(&path, &reset_x, &reset_y);
    /* Position is immediately at keyframe 0 */
    ASSERT_EQ(reset_x, 0);
    ASSERT_EQ(reset_y, 0);
    
    /* Test 2: Using set_time(0) - WRONG for respawning without update */
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_LOOP);
    for (i = 0; i < 5; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &settime_x, &settime_y);
    int16_t mid_x = settime_x;  /* Save middle position */
    
    retro_path_set_time(&path, 0);
    retro_path_get_position(&path, &settime_x, &settime_y);
    /* Position is NOT at keyframe 0 - still at old position! */
    ASSERT_EQ(settime_x, mid_x);  /* This is the bug that caused shmup issues */
}

/*============================================================================
 * GET_POSITION TESTS
 *============================================================================*/

TEST(get_position_null_safe)
{
    retro_path_t path;
    int16_t x, y;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Should not crash with NULL parameters */
    retro_path_get_position(&path, NULL, NULL);
    retro_path_get_position(&path, &x, NULL);
    retro_path_get_position(&path, NULL, &y);
    
    ASSERT_EQ(x, 0);
    ASSERT_EQ(y, 0);
}

/*============================================================================
 * EDGE CASE TESTS
 *============================================================================*/

TEST(single_keyframe_path)
{
    static const retro_path_keyframe_t single[] = {
        { 42, 24, 0 }
    };
    retro_path_t path;
    int16_t x, y;
    
    retro_path_init(&path, single, 1, RETRO_PATH_ONCE);
    
    /* Should stay at single keyframe */
    retro_path_get_position(&path, &x, &y);
    ASSERT_EQ(x, 42);
    ASSERT_EQ(y, 24);
    
    /* Update should not crash */
    retro_path_update(&path);
    
    retro_path_get_position(&path, &x, &y);
    ASSERT_EQ(x, 42);
    ASSERT_EQ(y, 24);
}

TEST(zero_duration_segment)
{
    static const retro_path_keyframe_t instant[] = {
        { 0, 0, 0 },
        { 100, 100, 0 },  /* Same time as first - instant jump */
        { 200, 200, 10 }
    };
    retro_path_t path;
    int16_t x, y;
    
    retro_path_init(&path, instant, 3, RETRO_PATH_ONCE);
    
    /* First update should handle zero-duration segment */
    retro_path_update(&path);
    retro_path_get_position(&path, &x, &y);
    
    /* Should have passed through the instant keyframe */
    /* Position depends on implementation - just verify no crash */
    ASSERT(x >= 0 && x <= 200);
    ASSERT(y >= 0 && y <= 200);
}

TEST(large_coordinates)
{
    static const retro_path_keyframe_t large[] = {
        { -16000, -16000, 0 },
        { 16000, 16000, 100 }
    };
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, large, 2, RETRO_PATH_ONCE);
    
    /* Midpoint */
    for (i = 0; i < 50; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    /* Should be at (0, 0) - midpoint */
    ASSERT_EQ(x, 0);
    ASSERT_EQ(y, 0);
}

TEST(max_keyframes)
{
    static const retro_path_keyframe_t max_path[RETRO_PATH_MAX_KEYFRAMES] = {
        { 0, 0, 0 },
        { 10, 0, 1 },
        { 20, 0, 2 },
        { 30, 0, 3 },
        { 40, 0, 4 },
        { 50, 0, 5 },
        { 60, 0, 6 },
        { 70, 0, 7 },
        { 80, 0, 8 },
        { 90, 0, 9 },
        { 100, 0, 10 },
        { 110, 0, 11 },
        { 120, 0, 12 },
        { 130, 0, 13 },
        { 140, 0, 14 },
        { 150, 0, 15 }
    };
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, max_path, RETRO_PATH_MAX_KEYFRAMES, RETRO_PATH_ONCE);
    
    /* Advance to end */
    for (i = 0; i < 20; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    /* Should be at last keyframe */
    ASSERT_EQ(x, 150);
    ASSERT_EQ(y, 0);
}

/*============================================================================
 * IS_FINISHED TESTS
 *============================================================================*/

TEST(is_finished_once_mode)
{
    retro_path_t path;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_ONCE);
    
    ASSERT_EQ(retro_path_is_finished(&path), 0);
    
    /* Advance to end */
    for (i = 0; i < 15; i++) {
        retro_path_update(&path);
    }
    
    ASSERT_EQ(retro_path_is_finished(&path), 1);
}

TEST(is_finished_loop_mode_never)
{
    retro_path_t path;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_LOOP);
    
    /* Run many loops */
    for (i = 0; i < 100; i++) {
        retro_path_update(&path);
        ASSERT_EQ(retro_path_is_finished(&path), 0);
    }
}

TEST(is_finished_pingpong_mode_never)
{
    retro_path_t path;
    int i;
    
    retro_path_init(&path, simple_path, SIMPLE_PATH_COUNT, RETRO_PATH_PINGPONG);
    
    /* Run many cycles */
    for (i = 0; i < 100; i++) {
        retro_path_update(&path);
        ASSERT_EQ(retro_path_is_finished(&path), 0);
    }
}

/*============================================================================
 * MULTI-SEGMENT PATH TESTS
 *============================================================================*/

TEST(three_segment_traverse)
{
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, square_path, SQUARE_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* At start */
    retro_path_get_position(&path, &x, &y);
    ASSERT_EQ(x, 0);
    ASSERT_EQ(y, 0);
    
    /* After first segment (t=10) */
    for (i = 0; i < 10; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &x, &y);
    ASSERT_EQ(x, 100);
    ASSERT_EQ(y, 0);
    
    /* After second segment (t=20) */
    for (i = 0; i < 10; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &x, &y);
    ASSERT_EQ(x, 100);
    ASSERT_EQ(y, 100);
    
    /* After third segment (t=30) */
    for (i = 0; i < 10; i++) {
        retro_path_update(&path);
    }
    retro_path_get_position(&path, &x, &y);
    ASSERT_EQ(x, 0);
    ASSERT_EQ(y, 100);
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("Running path system tests...\n\n");
    
    printf("Initialization tests:\n");
    RUN_TEST(init_sets_defaults);
    RUN_TEST(init_different_modes);
    RUN_TEST(reset_restores_initial_state);
    
    printf("\nInterpolation tests:\n");
    RUN_TEST(interpolation_at_start);
    RUN_TEST(interpolation_midpoint);
    RUN_TEST(interpolation_at_end);
    RUN_TEST(interpolation_quarter_point);
    RUN_TEST(interpolation_multi_segment);
    RUN_TEST(interpolation_negative_values);
    
    printf("\nONCE mode tests:\n");
    RUN_TEST(once_mode_finishes);
    RUN_TEST(once_mode_stops_at_end);
    
    printf("\nLOOP mode tests:\n");
    RUN_TEST(loop_mode_wraps);
    RUN_TEST(loop_mode_multiple_loops);
    
    printf("\nPINGPONG mode tests:\n");
    RUN_TEST(pingpong_mode_reverses);
    RUN_TEST(pingpong_returns_to_start);
    
    printf("\nPause/resume tests:\n");
    RUN_TEST(pause_stops_update);
    RUN_TEST(resume_continues_update);
    RUN_TEST(pause_only_from_playing);
    RUN_TEST(resume_only_from_paused);
    
    printf("\nSet time tests:\n");
    RUN_TEST(set_time_changes_position);
    RUN_TEST(set_time_finds_correct_segment);
    RUN_TEST(set_time_resumes_from_paused);
    RUN_TEST(set_time_from_finished);
    
    printf("\nReset vs set_time tests:\n");
    RUN_TEST(reset_updates_position_immediately);
    RUN_TEST(set_time_zero_does_not_update_position);
    RUN_TEST(set_time_zero_then_update_moves_to_start);
    RUN_TEST(reset_vs_set_time_for_respawn);
    
    printf("\nGet position tests:\n");
    RUN_TEST(get_position_null_safe);
    
    printf("\nEdge case tests:\n");
    RUN_TEST(single_keyframe_path);
    RUN_TEST(zero_duration_segment);
    RUN_TEST(large_coordinates);
    RUN_TEST(max_keyframes);
    
    printf("\nIs finished tests:\n");
    RUN_TEST(is_finished_once_mode);
    RUN_TEST(is_finished_loop_mode_never);
    RUN_TEST(is_finished_pingpong_mode_never);
    
    printf("\nMulti-segment path tests:\n");
    RUN_TEST(three_segment_traverse);
    
    printf("\n========================================\n");
    printf("Tests: %d/%d passed\n", g_tests_passed, g_tests_run);
    printf("========================================\n");
    
    return g_tests_passed == g_tests_run ? 0 : 1;
}
