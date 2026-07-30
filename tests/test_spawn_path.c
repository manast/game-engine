/*
 * test_spawn_path.c - Unit tests for enemy spawn, path, and viewport culling
 * 
 * Tests the high-level game logic that should work across render pipelines.
 * Key principle: Viewport culling in world coordinates is the SINGLE source
 * of truth for visibility. Screen coordinates are derived and guaranteed valid.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "retro/path.h"

/*============================================================================
 * TEST FRAMEWORK
 *============================================================================*/
static int g_tests_run = 0;
static int g_tests_passed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  %s... ", #name); \
    test_##name(); \
    g_tests_run++; \
    g_tests_passed++; \
    printf("PASS\n"); \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf("FAIL\n    Assertion failed: %s\n    at %s:%d\n", \
               #cond, __FILE__, __LINE__); \
        exit(1); \
    } \
} while(0)

#define ASSERT_EQ(a, b) do { \
    int _a = (a), _b = (b); \
    if (_a != _b) { \
        printf("FAIL\n    Expected %s == %s, got %d != %d\n    at %s:%d\n", \
               #a, #b, _a, _b, __FILE__, __LINE__); \
        exit(1); \
    } \
} while(0)

/*============================================================================
 * SIMULATED GAME CONSTANTS (matching shmup_demo2.c)
 *============================================================================*/
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define SCREEN_STRIDE    256

/*============================================================================
 * SIMULATED ENEMY SPAWN DEFINITION
 *============================================================================*/
typedef struct {
    int16_t trigger_world_y;    /* Camera Y that triggers spawn */
    int16_t spawn_world_x;      /* World X where enemy spawns */
    int16_t spawn_world_y;      /* World Y where enemy spawns */
} test_spawn_def_t;

/*============================================================================
 * SIMULATED ENEMY STATE
 *============================================================================*/
typedef enum {
    ENEMY_INACTIVE = 0,
    ENEMY_ACTIVE = 1
} test_enemy_state_t;

typedef struct {
    test_enemy_state_t state;
    int16_t spawn_world_x;
    int16_t spawn_world_y;
    int16_t world_x;
    int16_t world_y;
    uint8_t triggered;
    uint8_t visible;        /* Set by viewport culling */
} test_enemy_t;

/*============================================================================
 * SIMULATED CAMERA / VIEWPORT
 *============================================================================*/
typedef struct {
    int16_t x;
    int16_t y;
    uint16_t width;
    uint16_t height;
} test_viewport_t;

/*============================================================================
 * VIEWPORT CULLING - WORLD COORDINATES (Single Source of Truth)
 * 
 * This function determines if an entity is visible within the viewport.
 * All coordinates are in WORLD space. If this returns true, the entity's
 * screen coordinates are GUARANTEED to be within [0, width) and [0, height).
 * 
 * sprite_width/height: Size of sprite for fully-on-screen check
 *============================================================================*/
static int viewport_is_visible(const test_viewport_t *vp,
                               int16_t world_x, int16_t world_y,
                               uint16_t sprite_width, uint16_t sprite_height) {
    /* Viewport bounds in world coordinates */
    int16_t vp_left = vp->x;
    int16_t vp_top = vp->y;
    int16_t vp_right = vp->x + vp->width - sprite_width;
    int16_t vp_bottom = vp->y + vp->height - sprite_height;
    
    /* Entity must be fully within viewport for valid screen coords */
    return (world_x >= vp_left && world_x <= vp_right &&
            world_y >= vp_top && world_y <= vp_bottom);
}

/*============================================================================
 * VIEWPORT CULLING - With margin for "about to exit" detection
 *============================================================================*/
static int viewport_is_within_margin(const test_viewport_t *vp,
                                     int16_t world_x, int16_t world_y,
                                     uint16_t sprite_width, uint16_t sprite_height,
                                     int16_t margin) {
    /* Extended bounds with margin */
    int16_t vp_left = vp->x - margin;
    int16_t vp_top = vp->y - margin;
    int16_t vp_right = vp->x + vp->width - sprite_width + margin;
    int16_t vp_bottom = vp->y + vp->height - sprite_height + margin;
    
    return (world_x >= vp_left && world_x <= vp_right &&
            world_y >= vp_top && world_y <= vp_bottom);
}

/*============================================================================
 * COORDINATE CONVERSION - World to Screen
 * PRECONDITION: Entity has passed viewport culling (is_visible == true)
 * POSTCONDITION: screen coords are in [0, SCREEN_WIDTH/HEIGHT - sprite_size)
 *============================================================================*/
static void world_to_screen(int16_t world_x, int16_t world_y,
                            int16_t camera_x, int16_t camera_y,
                            int16_t *screen_x, int16_t *screen_y) {
    *screen_x = world_x - camera_x;
    *screen_y = world_y - camera_y;
}

/*============================================================================
 * LEGACY - For backward compatibility with old tests
 *============================================================================*/
static int is_off_screen(int16_t screen_x, int16_t screen_y, int16_t margin) {
    if (screen_y > SCREEN_HEIGHT + margin) return 1;
    if (screen_y < -margin) return 1;
    if (screen_x > SCREEN_WIDTH + margin) return 1;
    if (screen_x < -margin) return 1;
    return 0;
}

/*============================================================================
 * PATH TESTS
 *============================================================================*/

/* Test path from shmup_demo2.c */
static const retro_path_keyframe_t g_test_path[] = {
    { 0, 0, 0 },          /* Start at spawn */
    { -120, 60, 90 },     /* Move left and down */
    { 100, 100, 180 },    /* Sweep to right */
    { -40, 120, 270 },    /* Curve back left */
    { 0, 240, 360 }       /* Exit down */
};
#define TEST_PATH_COUNT 5

TEST(path_init) {
    retro_path_t path;
    retro_path_init(&path, g_test_path, TEST_PATH_COUNT, RETRO_PATH_ONCE);
    
    ASSERT_EQ(path.state, RETRO_PATH_PLAYING);
    ASSERT_EQ(path.current_time, 0);
    ASSERT_EQ(path.current_x, 0);
    ASSERT_EQ(path.current_y, 0);
}

TEST(path_at_time_0) {
    retro_path_t path;
    int16_t x, y;
    
    retro_path_init(&path, g_test_path, TEST_PATH_COUNT, RETRO_PATH_ONCE);
    retro_path_get_position(&path, &x, &y);
    
    ASSERT_EQ(x, 0);
    ASSERT_EQ(y, 0);
}

TEST(path_at_end) {
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, g_test_path, TEST_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Advance to end of path (360 frames) */
    for (i = 0; i < 360; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    printf("(end pos: %d,%d, state=%d, time=%u) ", x, y, path.state, path.current_time);
    
    ASSERT_EQ(x, 0);
    ASSERT_EQ(y, 240);
    ASSERT_EQ(path.state, RETRO_PATH_FINISHED);
}

TEST(path_stays_finished) {
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, g_test_path, TEST_PATH_COUNT, RETRO_PATH_ONCE);
    
    /* Advance past end of path */
    for (i = 0; i < 400; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    printf("(pos after 400: %d,%d, state=%d, time=%u) ", x, y, path.state, path.current_time);
    
    /* Should stay at end position */
    ASSERT_EQ(x, 0);
    ASSERT_EQ(y, 240);
    ASSERT_EQ(path.state, RETRO_PATH_FINISHED);
}

TEST(path_loop_wraps) {
    retro_path_t path;
    int16_t x, y;
    int i;
    
    retro_path_init(&path, g_test_path, TEST_PATH_COUNT, RETRO_PATH_LOOP);
    
    /* Advance past end - should loop back */
    for (i = 0; i < 361; i++) {
        retro_path_update(&path);
    }
    
    retro_path_get_position(&path, &x, &y);
    
    printf("(loop pos at 361: %d,%d, time=%u) ", x, y, path.current_time);
    
    /* Should be near start again */
    ASSERT(path.current_time < 10);  /* Wrapped around */
}

/*============================================================================
 * COORDINATE CONVERSION TESTS
 *============================================================================*/

TEST(world_to_screen_basic) {
    int16_t sx, sy;
    
    /* Camera at origin, object at (100, 100) */
    world_to_screen(100, 100, 0, 0, &sx, &sy);
    ASSERT_EQ(sx, 100);
    ASSERT_EQ(sy, 100);
}

TEST(world_to_screen_with_scroll) {
    int16_t sx, sy;
    
    /* Camera scrolled up (camera.y = 1300), object at world (160, 1400) */
    world_to_screen(160, 1400, 0, 1300, &sx, &sy);
    ASSERT_EQ(sx, 160);
    ASSERT_EQ(sy, 100);  /* 1400 - 1300 = 100 */
}

TEST(world_to_screen_negative) {
    int16_t sx, sy;
    
    /* Object above camera view */
    world_to_screen(160, 1200, 0, 1300, &sx, &sy);
    ASSERT_EQ(sx, 160);
    ASSERT_EQ(sy, -100);  /* 1200 - 1300 = -100 (off top of screen) */
}

/*============================================================================
 * VIEWPORT EXIT TESTS (Legacy screen-based)
 *============================================================================*/

TEST(off_screen_center_visible) {
    ASSERT(!is_off_screen(160, 100, 32));  /* Center of screen */
}

TEST(off_screen_bottom_edge) {
    ASSERT(!is_off_screen(160, 200, 32));  /* Just at bottom */
    ASSERT(!is_off_screen(160, 230, 32));  /* Within margin */
    ASSERT(is_off_screen(160, 233, 32));   /* Past margin */
}

TEST(off_screen_top_edge) {
    ASSERT(!is_off_screen(160, 0, 32));    /* Just at top */
    ASSERT(!is_off_screen(160, -30, 32));  /* Within margin */
    ASSERT(is_off_screen(160, -33, 32));   /* Past margin */
}

TEST(off_screen_sides) {
    ASSERT(is_off_screen(-40, 100, 32));   /* Too far left */
    ASSERT(is_off_screen(360, 100, 32));   /* Too far right */
}

/*============================================================================
 * VIEWPORT CULLING TESTS (World coordinate based - THE RIGHT WAY)
 * 
 * These tests verify that viewport culling in world coordinates correctly
 * determines visibility, and that visible entities have valid screen coords.
 *============================================================================*/

TEST(viewport_culling_center_visible) {
    test_viewport_t vp = { .x = 0, .y = 1000, .width = 320, .height = 200 };
    
    /* Entity at center of viewport (world coords) */
    ASSERT(viewport_is_visible(&vp, 160, 1100, 16, 16));
}

TEST(viewport_culling_top_left_corner) {
    test_viewport_t vp = { .x = 0, .y = 1000, .width = 320, .height = 200 };
    
    /* Entity exactly at top-left is visible */
    ASSERT(viewport_is_visible(&vp, 0, 1000, 16, 16));
    
    /* Entity one pixel above top is NOT visible */
    ASSERT(!viewport_is_visible(&vp, 0, 999, 16, 16));
    
    /* Entity one pixel left is NOT visible */
    ASSERT(!viewport_is_visible(&vp, -1, 1000, 16, 16));
}

TEST(viewport_culling_bottom_right_corner) {
    test_viewport_t vp = { .x = 0, .y = 1000, .width = 320, .height = 200 };
    
    /* Entity at bottom-right (accounting for sprite size) */
    /* Max valid position: (320-16, 1000+200-16) = (304, 1184) */
    ASSERT(viewport_is_visible(&vp, 304, 1184, 16, 16));
    
    /* One pixel too far right is NOT visible */
    ASSERT(!viewport_is_visible(&vp, 305, 1184, 16, 16));
    
    /* One pixel too far down is NOT visible */
    ASSERT(!viewport_is_visible(&vp, 304, 1185, 16, 16));
}

TEST(viewport_culling_guarantees_valid_screen_coords) {
    test_viewport_t vp = { .x = 100, .y = 1000, .width = 320, .height = 200 };
    int16_t screen_x, screen_y;
    
    /* Test multiple positions - if visible, screen coords must be valid */
    int16_t test_positions[][2] = {
        {100, 1000},      /* Top-left of viewport */
        {260, 1100},      /* Center */
        {404, 1184},      /* Bottom-right (100+320-16, 1000+200-16) */
        {200, 1050},      /* Arbitrary middle position */
    };
    
    for (int i = 0; i < 4; i++) {
        int16_t wx = test_positions[i][0];
        int16_t wy = test_positions[i][1];
        
        if (viewport_is_visible(&vp, wx, wy, 16, 16)) {
            world_to_screen(wx, wy, vp.x, vp.y, &screen_x, &screen_y);
            
            /* Screen coords MUST be non-negative and within bounds */
            ASSERT(screen_x >= 0);
            ASSERT(screen_y >= 0);
            ASSERT(screen_x <= vp.width - 16);
            ASSERT(screen_y <= vp.height - 16);
            
            printf("(%d,%d)->(%d,%d) ", wx, wy, screen_x, screen_y);
        }
    }
}

TEST(viewport_culling_invisible_has_negative_screen_coords) {
    test_viewport_t vp = { .x = 100, .y = 1000, .width = 320, .height = 200 };
    int16_t screen_x, screen_y;
    
    /* Entity above viewport - NOT visible */
    int16_t wx = 200, wy = 990;
    ASSERT(!viewport_is_visible(&vp, wx, wy, 16, 16));
    
    /* If we computed screen coords anyway, they would be negative */
    world_to_screen(wx, wy, vp.x, vp.y, &screen_x, &screen_y);
    ASSERT(screen_y < 0);  /* This is why we must NOT render! */
    
    printf("(invisible entity at world %d,%d -> screen %d,%d) ", wx, wy, screen_x, screen_y);
}

TEST(viewport_culling_with_margin_for_deactivation) {
    test_viewport_t vp = { .x = 0, .y = 1000, .width = 320, .height = 200 };
    
    /* Entity just outside visible bounds */
    int16_t wx = 160, wy = 1200;  /* Below visible area (1000+200=1200 is limit) */
    
    /* Not visible for rendering */
    ASSERT(!viewport_is_visible(&vp, wx, wy, 16, 16));
    
    /* But still within margin (32px) - don't deactivate yet */
    ASSERT(viewport_is_within_margin(&vp, wx, wy, 16, 16, 32));
    
    /* Move further out - now outside margin too */
    wy = 1233;  /* 1200 + 33 */
    ASSERT(!viewport_is_within_margin(&vp, wx, wy, 16, 16, 32));
    
    printf("(margin test passed) ");
}

/*============================================================================
 * THE BUG SCENARIO: Entity at negative screen_y getting wrapped VRAM address
 * 
 * This test reproduces the exact bug: enemy spawns above viewport (enters from
 * top), has negative screen_y, but old code allowed rendering with screen_y >= -16
 * causing VRAM address wraparound in circular buffer.
 *============================================================================*/

TEST(bug_negative_screen_coords_vram_wraparound) {
    test_viewport_t vp = { .x = 0, .y = 1300, .width = 320, .height = 200 };
    int16_t screen_x, screen_y;
    
    /* Enemy spawns at world_y=1280, camera at 1300 */
    /* This puts enemy ABOVE the viewport (entering from top) */
    int16_t enemy_world_x = 160;
    int16_t enemy_world_y = 1280;
    
    /* Viewport culling says: NOT visible */
    ASSERT(!viewport_is_visible(&vp, enemy_world_x, enemy_world_y, 16, 16));
    
    /* If we (incorrectly) calculated screen coords: */
    world_to_screen(enemy_world_x, enemy_world_y, vp.x, vp.y, &screen_x, &screen_y);
    ASSERT_EQ(screen_y, -20);  /* Negative! */
    
    /* OLD BUG: code allowed screen_y >= -16, so -20 was rejected but -15 was allowed.
     * If enemy was at world_y=1285 (screen_y=-15), old code would draw it.
     * VRAM calc: (-15) * 256 + 40 = -3800 -> wraps to 61736 -> appears at wrong row!
     */
    enemy_world_y = 1285;  /* screen_y = -15 */
    world_to_screen(enemy_world_x, enemy_world_y, vp.x, vp.y, &screen_x, &screen_y);
    ASSERT_EQ(screen_y, -15);
    
    /* Viewport culling CORRECTLY rejects this */
    ASSERT(!viewport_is_visible(&vp, enemy_world_x, enemy_world_y, 16, 16));
    
    /* Simulate the VRAM wraparound bug */
    uint16_t bad_vram = (uint16_t)(screen_y * 256 + (screen_x >> 2));
    /* -15 * 256 + 40 = -3800 + 40 = -3760 -> 65536 - 3760 = 61776 */
    printf("(screen_y=%d would give VRAM=%u, row=%u - WRONG!) ", 
           screen_y, bad_vram, bad_vram / 256);
    
    /* The fix: viewport_is_visible returns false, so we never compute VRAM */
}

/*============================================================================
 * FULL SPAWN/PATH/EXIT SIMULATION WITH PROPER VIEWPORT CULLING
 *============================================================================*/

TEST(spawn_path_exit_simulation) {
    /* Simulate the exact scenario from shmup_demo2 */
    test_spawn_def_t spawn_def = {
        .trigger_world_y = 1300,
        .spawn_world_x = 160,
        .spawn_world_y = 1280
    };
    
    test_enemy_t enemy = {0};
    test_viewport_t vp = { .x = 0, .y = 1400, .width = 320, .height = 200 };
    retro_path_t path;
    int frame;
    int spawn_frame = -1;
    int exit_frame = -1;
    int first_visible_frame = -1;
    int last_visible_frame = -1;
    int16_t scroll_accum = 0;
    
    retro_path_init(&path, g_test_path, TEST_PATH_COUNT, RETRO_PATH_ONCE);
    
    printf("\n    Simulating with proper viewport culling:\n");
    
    for (frame = 0; frame < 800; frame++) {
        int16_t path_x, path_y;
        int16_t screen_x, screen_y;
        
        /* Simulate 0.5 px/frame auto-scroll (128 in 8.8 fixed point) */
        scroll_accum += 128;  /* 0.5 in 8.8 */
        if (scroll_accum >= 256) {  /* 1 full pixel */
            vp.y -= (scroll_accum >> 8);
            scroll_accum &= 0xFF;
        }
        
        /* Check spawn trigger */
        if (enemy.state == ENEMY_INACTIVE && !enemy.triggered) {
            if (vp.y <= spawn_def.trigger_world_y) {
                enemy.state = ENEMY_ACTIVE;
                enemy.triggered = 1;
                enemy.spawn_world_x = spawn_def.spawn_world_x;
                enemy.spawn_world_y = spawn_def.spawn_world_y;
                retro_path_reset(&path);
                spawn_frame = frame;
                printf("    Frame %d: Enemy SPAWNED (vp.y=%d)\n", 
                       frame, vp.y);
            }
        }
        
        /* Update active enemy */
        if (enemy.state == ENEMY_ACTIVE) {
            int16_t screen_x, screen_y;
            
            /* Check path finished FIRST */
            if (path.state == RETRO_PATH_FINISHED || path.current_time >= 360) {
                enemy.state = ENEMY_INACTIVE;
                exit_frame = frame;
                printf("    Frame %d: Enemy DEACTIVATED (path finished, time=%u)\n",
                       frame, path.current_time);
                continue;
            }
            
            /* Get path position (delta from spawn) */
            retro_path_get_position(&path, &path_x, &path_y);
            
            /* Compute world position */
            enemy.world_x = enemy.spawn_world_x + path_x;
            enemy.world_y = enemy.spawn_world_y + path_y;
            
            /* VIEWPORT CULLING IN WORLD COORDINATES */
            enemy.visible = viewport_is_visible(&vp, enemy.world_x, enemy.world_y, 16, 16);
            
            /* Track visibility transitions */
            if (enemy.visible && first_visible_frame < 0) {
                first_visible_frame = frame;
                printf("    Frame %d: Enemy FIRST VISIBLE (world=%d,%d vp.y=%d)\n",
                       frame, enemy.world_x, enemy.world_y, vp.y);
            }
            if (!enemy.visible && first_visible_frame >= 0 && last_visible_frame < 0) {
                last_visible_frame = frame;
                printf("    Frame %d: Enemy LAST VISIBLE (world=%d,%d vp.y=%d)\n",
                       frame, enemy.world_x, enemy.world_y, vp.y);
            }
            
            /* Only compute screen coords if visible - they're GUARANTEED valid */
            if (enemy.visible) {
                world_to_screen(enemy.world_x, enemy.world_y, vp.x, vp.y, &screen_x, &screen_y);
                
                /* ASSERT: visible entities have valid screen coords */
                ASSERT(screen_x >= 0);
                ASSERT(screen_y >= 0);
                ASSERT(screen_x <= SCREEN_WIDTH - 16);
                ASSERT(screen_y <= SCREEN_HEIGHT - 16);
            }
            
            /* Check deactivation using margin (stay active slightly longer) */
            if (!viewport_is_within_margin(&vp, enemy.world_x, enemy.world_y, 16, 16, 32)) {
                enemy.state = ENEMY_INACTIVE;
                exit_frame = frame;
                printf("    Frame %d: Enemy DEACTIVATED (outside margin, world=%d,%d vp.y=%d)\n",
                       frame, enemy.world_x, enemy.world_y, vp.y);
                continue;
            }
            
            /* Print position every 90 frames */
            if (spawn_frame > 0 && (frame - spawn_frame) % 90 == 0) {
                world_to_screen(enemy.world_x, enemy.world_y, vp.x, vp.y, &screen_x, &screen_y);
                printf("    Frame %d (+%d): world=(%d,%d) screen=(%d,%d) visible=%d vp.y=%d\n",
                       frame, frame - spawn_frame, 
                       enemy.world_x, enemy.world_y,
                       screen_x, screen_y, enemy.visible, vp.y);
            }
            
            /* Advance path */
            retro_path_update(&path);
        }
    }
    
    ASSERT(spawn_frame > 0);
    ASSERT(first_visible_frame > spawn_frame);  /* Enemy should become visible after spawn */
    ASSERT(last_visible_frame > first_visible_frame);  /* And then leave */
    ASSERT(exit_frame > last_visible_frame);  /* And then deactivate */
    printf("    Timeline: spawn=%d, visible=%d-%d, exit=%d\n", 
           spawn_frame, first_visible_frame, last_visible_frame, exit_frame);
}

/*============================================================================
 * SPECIFIC BUG HUNT: Check screen_y calculation at edge cases
 *============================================================================*/

TEST(screen_y_at_path_end) {
    /* 
     * At path end: enemy.world_y = spawn_y + path_delta_y = 1280 + 240 = 1520
     * If camera has scrolled to, say, y=800 by then:
     * screen_y = 1520 - 800 = 720 >> 232 (off bottom)
     * 
     * But what if there's overflow?
     */
    int16_t spawn_y = 1280;
    int16_t path_delta_y = 240;
    int16_t camera_y = 800;
    
    int16_t world_y = spawn_y + path_delta_y;
    int16_t screen_y = world_y - camera_y;
    
    printf("(world_y=%d, screen_y=%d) ", world_y, screen_y);
    
    ASSERT_EQ(world_y, 1520);
    ASSERT_EQ(screen_y, 720);
    ASSERT(is_off_screen(160, screen_y, 32));  /* Should be off bottom */
}

TEST(screen_y_overflow_check) {
    /* Check for potential int16 overflow in calculations */
    /* Values that are safe */
    int16_t spawn_y = 1280;
    int16_t path_delta_y = 240;
    int16_t camera_y = 800;
    
    int16_t world_y = spawn_y + path_delta_y;  /* 1520 - fits in int16 */
    int16_t screen_y = world_y - camera_y;     /* 720 - fits fine */
    
    printf("(world_y=%d, screen_y=%d) ", world_y, screen_y);
    
    ASSERT_EQ(world_y, 1520);
    ASSERT_EQ(screen_y, 720);
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void) {
    printf("\n=== Spawn/Path/Viewport Tests ===\n\n");
    
    printf("Path tests:\n");
    RUN_TEST(path_init);
    RUN_TEST(path_at_time_0);
    RUN_TEST(path_at_end);
    RUN_TEST(path_stays_finished);
    RUN_TEST(path_loop_wraps);
    
    printf("\nCoordinate conversion tests:\n");
    RUN_TEST(world_to_screen_basic);
    RUN_TEST(world_to_screen_with_scroll);
    RUN_TEST(world_to_screen_negative);
    
    printf("\nViewport exit tests (legacy screen-based):\n");
    RUN_TEST(off_screen_center_visible);
    RUN_TEST(off_screen_bottom_edge);
    RUN_TEST(off_screen_top_edge);
    RUN_TEST(off_screen_sides);
    
    printf("\nViewport culling tests (world coordinate based):\n");
    RUN_TEST(viewport_culling_center_visible);
    RUN_TEST(viewport_culling_top_left_corner);
    RUN_TEST(viewport_culling_bottom_right_corner);
    RUN_TEST(viewport_culling_guarantees_valid_screen_coords);
    RUN_TEST(viewport_culling_invisible_has_negative_screen_coords);
    RUN_TEST(viewport_culling_with_margin_for_deactivation);
    
    printf("\nBug reproduction tests:\n");
    RUN_TEST(bug_negative_screen_coords_vram_wraparound);
    
    printf("\nEdge case tests:\n");
    RUN_TEST(screen_y_at_path_end);
    RUN_TEST(screen_y_overflow_check);
    
    printf("\nFull simulation with proper viewport culling:\n");
    RUN_TEST(spawn_path_exit_simulation);
    
    printf("\n=== Results: %d/%d tests passed ===\n\n", g_tests_passed, g_tests_run);
    
    return 0;
}
