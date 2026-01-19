/*
 * test_camera.c - Unit tests for camera system
 *
 * Compile and run (host):
 *   cc -o test_camera tests/test_camera.c engine/src/camera/camera.c -Iengine/include && ./test_camera
 */

#include <stdio.h>
#include <string.h>
#include "retro/camera.h"

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  %-50s", #name); \
    test_##name(); \
    printf(" [PASS]\n"); \
    tests_passed++; \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf(" [FAIL]\n    Assertion failed: %s (line %d)\n", #cond, __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

#define ASSERT_EQ(a, b) do { \
    if ((a) != (b)) { \
        printf(" [FAIL]\n    Expected %d, got %d (line %d)\n", (int)(b), (int)(a), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

#define ASSERT_RANGE(val, min, max) do { \
    if ((val) < (min) || (val) > (max)) { \
        printf(" [FAIL]\n    Value %d not in range [%d, %d] (line %d)\n", \
               (int)(val), (int)(min), (int)(max), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

/*============================================================================
 * INITIALIZATION TESTS
 *============================================================================*/

TEST(init_sets_defaults)
{
    retro_camera_t cam;
    retro_camera_init(&cam, 320, 200);
    
    ASSERT_EQ(cam.width, 320);
    ASSERT_EQ(cam.height, 200);
    ASSERT_EQ(cam.x, 0);
    ASSERT_EQ(cam.y, 0);
    ASSERT_EQ(cam.mode, CAMERA_MODE_INSTANT);
    ASSERT_EQ(cam.smooth_speed, 8);
    ASSERT_EQ(cam.initialized, 1);
}

TEST(reset_clears_state)
{
    retro_camera_t cam;
    retro_camera_init(&cam, 320, 200);
    
    cam.x = 100;
    cam.y = 50;
    cam.lookahead_x = 20;
    cam.shake.duration = 10;
    
    retro_camera_reset(&cam);
    
    ASSERT_EQ(cam.x, 0);
    ASSERT_EQ(cam.y, 0);
    ASSERT_EQ(cam.lookahead_x, 0);
    ASSERT_EQ(cam.shake.duration, 0);
}

/*============================================================================
 * MANUAL MODE TESTS
 *============================================================================*/

TEST(manual_mode_no_tracking)
{
    retro_camera_t cam;
    int16_t target_x = 500, target_y = 300;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_MANUAL);
    retro_camera_set_target(&cam, &target_x, &target_y);
    retro_camera_set_position(&cam, 100, 50);
    
    retro_camera_update(&cam);
    
    /* Manual mode ignores target */
    ASSERT_EQ(cam.x, 100);
    ASSERT_EQ(cam.y, 50);
}

TEST(manual_move_adds_delta)
{
    retro_camera_t cam;
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_MANUAL);
    retro_camera_set_position(&cam, 100, 50);
    
    retro_camera_move(&cam, 10, -5);
    retro_camera_update(&cam);
    
    ASSERT_EQ(cam.x, 110);
    ASSERT_EQ(cam.y, 45);
}

/*============================================================================
 * INSTANT MODE TESTS
 *============================================================================*/

TEST(instant_centers_on_target)
{
    retro_camera_t cam;
    int16_t target_x = 500, target_y = 300;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_INSTANT);
    retro_camera_set_target(&cam, &target_x, &target_y);
    
    retro_camera_update(&cam);
    
    /* Target should be at screen center */
    /* cam.x = target_x - width/2 = 500 - 160 = 340 */
    ASSERT_EQ(cam.x, 340);
    ASSERT_EQ(cam.y, 200);  /* 300 - 100 = 200 */
}

TEST(instant_with_offset)
{
    retro_camera_t cam;
    int16_t target_x = 500, target_y = 300;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_target(&cam, &target_x, &target_y);
    retro_camera_set_offset(&cam, -8, -8);  /* Center 16x16 sprite */
    
    retro_camera_update(&cam);
    
    /* Offset adjusts target position */
    ASSERT_EQ(cam.x, 332);  /* (500-8) - 160 = 332 */
    ASSERT_EQ(cam.y, 192);  /* (300-8) - 100 = 192 */
}

TEST(instant_follows_moving_target)
{
    retro_camera_t cam;
    int16_t target_x = 100, target_y = 100;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_target(&cam, &target_x, &target_y);
    
    retro_camera_update(&cam);
    ASSERT_EQ(cam.x, -60);  /* 100 - 160 = -60 */
    
    /* Move target */
    target_x = 200;
    retro_camera_update(&cam);
    ASSERT_EQ(cam.x, 40);   /* 200 - 160 = 40 */
}

/*============================================================================
 * SMOOTH MODE TESTS
 *============================================================================*/

TEST(smooth_interpolates_toward_target)
{
    retro_camera_t cam;
    int16_t target_x = 320, target_y = 200;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_SMOOTH);
    retro_camera_set_smooth_speed(&cam, 8);  /* Medium speed */
    retro_camera_set_target(&cam, &target_x, &target_y);
    
    /* Start at origin */
    cam.x = 0;
    cam.y = 0;
    cam.target_cam_x = 0;
    cam.target_cam_y = 0;
    
    /* Goal is (320-160, 200-100) = (160, 100) */
    retro_camera_update(&cam);
    
    /* Should move partway toward goal */
    ASSERT(cam.x > 0 && cam.x < 160);
    ASSERT(cam.y > 0 && cam.y < 100);
}

TEST(smooth_reaches_target_eventually)
{
    retro_camera_t cam;
    int16_t target_x = 320, target_y = 200;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_SMOOTH);
    retro_camera_set_smooth_speed(&cam, 16);  /* Fast = instant */
    retro_camera_set_target(&cam, &target_x, &target_y);
    
    cam.target_cam_x = 0;
    cam.target_cam_y = 0;
    
    retro_camera_update(&cam);
    
    /* Speed 16 should reach target immediately */
    ASSERT_EQ(cam.x, 160);
    ASSERT_EQ(cam.y, 100);
}

/*============================================================================
 * DEAD ZONE MODE TESTS
 *============================================================================*/

TEST(deadzone_no_movement_inside_zone)
{
    retro_camera_t cam;
    int16_t target_x = 160, target_y = 100;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_DEADZONE);
    retro_camera_set_smooth_speed(&cam, 16);  /* Instant for testing */
    retro_camera_set_deadzone(&cam, 100, 100, 50, 50);  /* 120x100 zone */
    retro_camera_set_target(&cam, &target_x, &target_y);
    
    /* Position camera so target is in center of screen (in dead zone) */
    cam.target_cam_x = 0;
    cam.target_cam_y = 0;
    
    retro_camera_update(&cam);
    
    /* Target at screen (160,100), dead zone is 100-220 x 50-150 */
    /* Target is inside dead zone, camera shouldn't move */
    ASSERT_EQ(cam.x, 0);
    ASSERT_EQ(cam.y, 0);
}

TEST(deadzone_pushes_when_outside)
{
    retro_camera_t cam;
    int16_t target_x = 400, target_y = 100;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_DEADZONE);
    retro_camera_set_smooth_speed(&cam, 16);
    retro_camera_set_deadzone(&cam, 100, 100, 50, 50);
    retro_camera_set_target(&cam, &target_x, &target_y);
    
    cam.target_cam_x = 0;
    cam.target_cam_y = 0;
    
    retro_camera_update(&cam);
    
    /* Target at world 400, camera at 0 -> screen_x = 400 */
    /* Dead zone right edge at 320-100=220 */
    /* Target is past right edge, camera should push right */
    ASSERT(cam.x > 0);
}

/*============================================================================
 * LOOK-AHEAD MODE TESTS
 *============================================================================*/

TEST(lookahead_leads_in_direction)
{
    retro_camera_t cam;
    int16_t target_x = 200, target_y = 100;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_LOOKAHEAD);
    retro_camera_set_smooth_speed(&cam, 16);
    retro_camera_set_lookahead(&cam, 50, 30, 16);  /* Instant look-ahead */
    retro_camera_set_target(&cam, &target_x, &target_y);
    
    cam.prev_target_x = 200;
    cam.prev_target_y = 100;
    cam.target_cam_x = 40;  /* 200 - 160 */
    cam.target_cam_y = 0;   /* 100 - 100 */
    
    /* Move target right */
    target_x = 210;
    retro_camera_update(&cam);
    
    /* Look-ahead should add offset in direction of movement */
    /* Base: 210 - 160 = 50, plus look-ahead of 50 = 100 */
    ASSERT(cam.x > 50);  /* Should be more than just centered */
}

/*============================================================================
 * AUTO-SCROLL MODE TESTS
 *============================================================================*/

TEST(autoscroll_constant_velocity)
{
    retro_camera_t cam;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_AUTOSCROLL);
    retro_camera_set_autoscroll(&cam, 256, 0);  /* 1 pixel/frame right */
    
    cam.target_cam_x = 0;
    cam.target_cam_y = 0;
    cam.x = 0;
    cam.y = 0;
    
    retro_camera_update(&cam);
    ASSERT_EQ(cam.x, 1);
    
    retro_camera_update(&cam);
    ASSERT_EQ(cam.x, 2);
    
    retro_camera_update(&cam);
    ASSERT_EQ(cam.x, 3);
}

TEST(autoscroll_subpixel_accumulation)
{
    retro_camera_t cam;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_AUTOSCROLL);
    retro_camera_set_autoscroll(&cam, 128, 0);  /* 0.5 pixels/frame */
    
    cam.target_cam_x = 0;
    cam.target_cam_y = 0;
    cam.auto_accum_x = 0;
    
    retro_camera_update(&cam);
    ASSERT_EQ(cam.x, 0);  /* 0.5 rounds down */
    
    retro_camera_update(&cam);
    ASSERT_EQ(cam.x, 1);  /* 0.5 + 0.5 = 1 */
    
    retro_camera_update(&cam);
    ASSERT_EQ(cam.x, 1);  /* 1.5 */
    
    retro_camera_update(&cam);
    ASSERT_EQ(cam.x, 2);  /* 2.0 */
}

/*============================================================================
 * BOUNDS TESTS
 *============================================================================*/

TEST(bounds_clamp_minimum)
{
    retro_camera_t cam;
    int16_t target_x = 0, target_y = 0;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_target(&cam, &target_x, &target_y);
    retro_camera_set_bounds(&cam, 0, 0, 960, 600);
    
    retro_camera_update(&cam);
    
    /* Target at 0,0 would center at -160,-100 but bounds clamp to 0,0 */
    ASSERT_EQ(cam.x, 0);
    ASSERT_EQ(cam.y, 0);
}

TEST(bounds_clamp_maximum)
{
    retro_camera_t cam;
    int16_t target_x = 950, target_y = 590;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_target(&cam, &target_x, &target_y);
    retro_camera_set_bounds(&cam, 0, 0, 960, 600);
    
    retro_camera_update(&cam);
    
    /* Max scroll is (960-320, 600-200) = (640, 400) */
    ASSERT_EQ(cam.x, 640);
    ASSERT_EQ(cam.y, 400);
}

TEST(bounds_clear_allows_negative)
{
    retro_camera_t cam;
    int16_t target_x = 0, target_y = 0;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_target(&cam, &target_x, &target_y);
    retro_camera_set_bounds(&cam, 0, 0, 960, 600);
    retro_camera_clear_bounds(&cam);
    
    retro_camera_update(&cam);
    
    /* Without bounds, camera centers on target (goes negative) */
    ASSERT_EQ(cam.x, -160);
    ASSERT_EQ(cam.y, -100);
}

/*============================================================================
 * SHAKE TESTS
 *============================================================================*/

TEST(shake_displaces_camera)
{
    retro_camera_t cam;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_MANUAL);
    retro_camera_set_position(&cam, 100, 100);
    
    retro_camera_shake(&cam, 10, 30, SHAKE_TYPE_RANDOM);
    
    int displaced = 0;
    for (int i = 0; i < 10; i++) {
        retro_camera_update(&cam);
        if (cam.x != 100 || cam.y != 100) {
            displaced = 1;
            break;
        }
    }
    
    ASSERT(displaced);
}

TEST(shake_within_intensity)
{
    retro_camera_t cam;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_MANUAL);
    retro_camera_set_position(&cam, 100, 100);
    
    retro_camera_shake(&cam, 5, 100, SHAKE_TYPE_RANDOM);
    
    for (int i = 0; i < 50; i++) {
        retro_camera_update(&cam);
        ASSERT_RANGE(cam.x, 95, 105);
        ASSERT_RANGE(cam.y, 95, 105);
    }
}

TEST(shake_expires)
{
    retro_camera_t cam;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_MANUAL);
    retro_camera_set_position(&cam, 100, 100);
    
    retro_camera_shake(&cam, 10, 5, SHAKE_TYPE_RANDOM);
    ASSERT(retro_camera_is_shaking(&cam));
    
    for (int i = 0; i < 10; i++) {
        retro_camera_update(&cam);
    }
    
    ASSERT(!retro_camera_is_shaking(&cam));
    ASSERT_EQ(cam.x, 100);
    ASSERT_EQ(cam.y, 100);
}

TEST(shake_stop_immediate)
{
    retro_camera_t cam;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_MANUAL);
    retro_camera_set_position(&cam, 100, 100);
    
    retro_camera_shake(&cam, 10, 100, SHAKE_TYPE_RANDOM);
    retro_camera_update(&cam);
    
    retro_camera_shake_stop(&cam);
    retro_camera_update(&cam);
    
    ASSERT(!retro_camera_is_shaking(&cam));
    ASSERT_EQ(cam.x, 100);
    ASSERT_EQ(cam.y, 100);
}

/*============================================================================
 * UTILITY TESTS
 *============================================================================*/

TEST(world_to_screen_converts)
{
    retro_camera_t cam;
    int16_t sx, sy;
    
    retro_camera_init(&cam, 320, 200);
    cam.x = 100;
    cam.y = 50;
    
    retro_camera_world_to_screen(&cam, 150, 75, &sx, &sy);
    
    ASSERT_EQ(sx, 50);   /* 150 - 100 */
    ASSERT_EQ(sy, 25);   /* 75 - 50 */
}

TEST(rect_visible_inside)
{
    retro_camera_t cam;
    
    retro_camera_init(&cam, 320, 200);
    cam.x = 0;
    cam.y = 0;
    
    ASSERT(retro_camera_rect_visible(&cam, 10, 10, 16, 16));
    ASSERT(retro_camera_rect_visible(&cam, 300, 180, 16, 16));
}

TEST(rect_visible_outside)
{
    retro_camera_t cam;
    
    retro_camera_init(&cam, 320, 200);
    cam.x = 0;
    cam.y = 0;
    
    ASSERT(!retro_camera_rect_visible(&cam, -20, 10, 16, 16));
    ASSERT(!retro_camera_rect_visible(&cam, 330, 10, 16, 16));
    ASSERT(!retro_camera_rect_visible(&cam, 10, -20, 16, 16));
    ASSERT(!retro_camera_rect_visible(&cam, 10, 210, 16, 16));
}

TEST(rect_visible_partial)
{
    retro_camera_t cam;
    
    retro_camera_init(&cam, 320, 200);
    cam.x = 0;
    cam.y = 0;
    
    /* Partially visible (overlapping edges) */
    ASSERT(retro_camera_rect_visible(&cam, -8, 10, 16, 16));
    ASSERT(retro_camera_rect_visible(&cam, 312, 10, 16, 16));
}

TEST(get_center_calculates)
{
    retro_camera_t cam;
    int16_t cx, cy;
    
    retro_camera_init(&cam, 320, 200);
    cam.x = 100;
    cam.y = 50;
    
    retro_camera_get_center(&cam, &cx, &cy);
    
    ASSERT_EQ(cx, 260);  /* 100 + 160 */
    ASSERT_EQ(cy, 150);  /* 50 + 100 */
}

TEST(snap_to_target_instant)
{
    retro_camera_t cam;
    int16_t target_x = 500, target_y = 300;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_SMOOTH);
    retro_camera_set_smooth_speed(&cam, 1);  /* Very slow */
    retro_camera_set_target(&cam, &target_x, &target_y);
    
    /* Start far away */
    cam.x = 0;
    cam.y = 0;
    cam.target_cam_x = 0;
    cam.target_cam_y = 0;
    
    /* Snap should be instant */
    retro_camera_snap_to_target(&cam);
    
    ASSERT_EQ(cam.x, 340);  /* 500 - 160 */
    ASSERT_EQ(cam.y, 200);  /* 300 - 100 */
}

/*============================================================================
 * PLATFORMER MODE TESTS
 *============================================================================*/

TEST(platformer_follows_x_smoothly)
{
    retro_camera_t cam;
    int16_t target_x = 200, target_y = 100;
    int16_t initial_x;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_PLATFORMER);
    retro_camera_set_smooth_speed(&cam, 8);
    retro_camera_set_target(&cam, &target_x, &target_y);
    retro_camera_set_grounded(&cam, 1);
    retro_camera_snap_to_target(&cam);
    
    initial_x = cam.x;
    
    /* Move target right */
    target_x = 300;
    retro_camera_update(&cam);
    
    /* X should have moved toward new target */
    ASSERT(cam.x > initial_x);
    /* But not all the way (smooth) */
    ASSERT(cam.x < 300 - 160);
}

TEST(platformer_y_locked_when_airborne)
{
    retro_camera_t cam;
    int16_t target_x = 200, target_y = 100;
    int16_t ground_cam_y;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_PLATFORMER);
    retro_camera_set_smooth_speed(&cam, 16);  /* Fast to see effect */
    retro_camera_set_target(&cam, &target_x, &target_y);
    retro_camera_set_grounded(&cam, 1);
    retro_camera_snap_to_target(&cam);
    
    /* Record ground camera Y position */
    retro_camera_update(&cam);
    ground_cam_y = cam.y;
    
    /* Player jumps (no longer grounded) */
    retro_camera_set_grounded(&cam, 0);
    target_y = 50;  /* Jump up 50 pixels */
    
    /* Update several times */
    retro_camera_update(&cam);
    retro_camera_update(&cam);
    retro_camera_update(&cam);
    
    /* Camera Y should stay near ground position (locked) */
    ASSERT_RANGE(cam.y, ground_cam_y - 5, ground_cam_y + 5);
}

TEST(platformer_y_follows_when_grounded)
{
    retro_camera_t cam;
    int16_t target_x = 200, target_y = 100;
    int16_t cam_y_before;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_PLATFORMER);
    retro_camera_set_smooth_speed(&cam, 16);  /* Fast */
    retro_camera_set_target(&cam, &target_x, &target_y);
    retro_camera_set_grounded(&cam, 1);
    retro_camera_snap_to_target(&cam);
    
    retro_camera_update(&cam);
    
    /* Move to new ground level */
    target_y = 150;
    retro_camera_set_grounded(&cam, 1);  /* Still grounded */
    cam_y_before = cam.y;
    
    retro_camera_update(&cam);
    
    /* Camera Y should move toward new position */
    ASSERT(cam.y > cam_y_before);
}

/*============================================================================
 * SHMUP MODE TESTS
 *============================================================================*/

TEST(shmup_vertical_autoscrolls_y)
{
    retro_camera_t cam;
    int16_t target_x = 160, target_y = 100;
    int16_t initial_y;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_SHMUP);
    /* Vertical shmup: Y scrolls at 256 (1 pixel/frame), ±32px horizontal slack */
    retro_camera_set_shmup(&cam, 256, 32, 0, 8, 1);
    retro_camera_set_target(&cam, &target_x, &target_y);
    
    initial_y = cam.y;
    
    /* Update several frames */
    retro_camera_update(&cam);
    retro_camera_update(&cam);
    retro_camera_update(&cam);
    
    /* Y should have scrolled (3 pixels at 256 speed) */
    ASSERT_EQ(cam.y, initial_y + 3);
}

TEST(shmup_vertical_constrains_x)
{
    retro_camera_t cam;
    int16_t target_x = 160, target_y = 100;
    int16_t initial_x;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_SHMUP);
    /* ±32px horizontal slack */
    retro_camera_set_shmup(&cam, 0, 32, 0, 16, 1);  /* No Y scroll for this test */
    retro_camera_set_target(&cam, &target_x, &target_y);
    retro_camera_snap_to_target(&cam);
    
    initial_x = cam.x;
    
    /* Move target way off to the right (100 pixels) */
    target_x = 260;  /* +100 from 160 */
    
    /* Update to follow */
    retro_camera_update(&cam);
    retro_camera_update(&cam);
    retro_camera_update(&cam);
    retro_camera_update(&cam);
    
    /* X should have moved, but not more than 32 pixels from initial */
    ASSERT(cam.x > initial_x);  /* Moved right */
    ASSERT(cam.x <= initial_x + 32);  /* But clamped to slack */
}

TEST(shmup_horizontal_autoscrolls_x)
{
    retro_camera_t cam;
    int16_t target_x = 160, target_y = 100;
    int16_t initial_x;
    
    retro_camera_init(&cam, 320, 200);
    retro_camera_set_mode(&cam, CAMERA_MODE_SHMUP);
    /* Horizontal shmup: X scrolls at 128 (0.5 pixel/frame), ±40px vertical slack */
    retro_camera_set_shmup(&cam, 128, 0, 40, 8, 0);
    retro_camera_set_target(&cam, &target_x, &target_y);
    
    initial_x = cam.x;
    
    /* Update 4 frames = 2 pixels at 128 speed */
    retro_camera_update(&cam);
    retro_camera_update(&cam);
    retro_camera_update(&cam);
    retro_camera_update(&cam);
    
    ASSERT_EQ(cam.x, initial_x + 2);
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("\n=== Camera System Tests ===\n\n");
    
    printf("Initialization:\n");
    RUN_TEST(init_sets_defaults);
    RUN_TEST(reset_clears_state);
    
    printf("\nManual Mode:\n");
    RUN_TEST(manual_mode_no_tracking);
    RUN_TEST(manual_move_adds_delta);
    
    printf("\nInstant Mode:\n");
    RUN_TEST(instant_centers_on_target);
    RUN_TEST(instant_with_offset);
    RUN_TEST(instant_follows_moving_target);
    
    printf("\nSmooth Mode:\n");
    RUN_TEST(smooth_interpolates_toward_target);
    RUN_TEST(smooth_reaches_target_eventually);
    
    printf("\nDead Zone Mode:\n");
    RUN_TEST(deadzone_no_movement_inside_zone);
    RUN_TEST(deadzone_pushes_when_outside);
    
    printf("\nLook-Ahead Mode:\n");
    RUN_TEST(lookahead_leads_in_direction);
    
    printf("\nAuto-Scroll Mode:\n");
    RUN_TEST(autoscroll_constant_velocity);
    RUN_TEST(autoscroll_subpixel_accumulation);
    
    printf("\nBounds:\n");
    RUN_TEST(bounds_clamp_minimum);
    RUN_TEST(bounds_clamp_maximum);
    RUN_TEST(bounds_clear_allows_negative);
    
    printf("\nScreen Shake:\n");
    RUN_TEST(shake_displaces_camera);
    RUN_TEST(shake_within_intensity);
    RUN_TEST(shake_expires);
    RUN_TEST(shake_stop_immediate);
    
    printf("\nUtilities:\n");
    RUN_TEST(world_to_screen_converts);
    RUN_TEST(rect_visible_inside);
    RUN_TEST(rect_visible_outside);
    RUN_TEST(rect_visible_partial);
    RUN_TEST(get_center_calculates);
    RUN_TEST(snap_to_target_instant);
    
    printf("\nPlatformer Mode:\n");
    RUN_TEST(platformer_follows_x_smoothly);
    RUN_TEST(platformer_y_locked_when_airborne);
    RUN_TEST(platformer_y_follows_when_grounded);
    
    printf("\nShmup Mode:\n");
    RUN_TEST(shmup_vertical_autoscrolls_y);
    RUN_TEST(shmup_vertical_constrains_x);
    RUN_TEST(shmup_horizontal_autoscrolls_x);
    
    printf("\n=== Results: %d passed, %d failed ===\n\n", 
           tests_passed, tests_failed);
    
    return tests_failed > 0 ? 1 : 0;
}
