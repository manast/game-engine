/*
 * test_collision.c - Comprehensive unit tests for collision detection system
 * 
 * Tests cover:
 * - AABB intersection tests (narrow phase)
 * - Spatial grid operations (broad phase)
 * - Layer/mask filtering
 * - Tile collision queries
 * - Movement with collision response
 * - Edge cases and boundary conditions
 * 
 * Build (host):
 *   cc -o test_collision tests/test_collision.c engine/src/collision/collision.c -Iengine/include
 * 
 * Run:
 *   ./test_collision
 */

#include <stdio.h>
#include <string.h>
#include "retro/collision.h"

/*============================================================================
 * TEST FRAMEWORK
 *============================================================================*/

static int g_tests_run = 0;
static int g_tests_passed = 0;

#define TEST(name) do { \
    printf("  [TEST] %s... ", name); \
    g_tests_run++; \
} while(0)

#define PASS() do { \
    printf("PASS\n"); \
    g_tests_passed++; \
} while(0)

#define FAIL(msg) do { \
    printf("FAIL: %s\n", msg); \
} while(0)

#define ASSERT_EQ(expected, actual, msg) do { \
    if ((expected) != (actual)) { \
        FAIL(msg); \
        printf("      Expected: %d, Got: %d\n", (int)(expected), (int)(actual)); \
        return; \
    } \
} while(0)

#define ASSERT_TRUE(cond, msg) do { \
    if (!(cond)) { \
        FAIL(msg); \
        return; \
    } \
} while(0)

#define ASSERT_NULL(ptr, msg) ASSERT_TRUE((ptr) == NULL, msg)
#define ASSERT_NOT_NULL(ptr, msg) ASSERT_TRUE((ptr) != NULL, msg)

/*============================================================================
 * AABB INTERSECTION TESTS
 *============================================================================*/

void test_aabb_no_overlap(void)
{
    retro_aabb_t a = {0, 0, 16, 16};
    retro_aabb_t b = {20, 0, 16, 16};
    
    TEST("AABB no overlap (horizontal gap)");
    ASSERT_EQ(0, retro_aabb_intersects(&a, &b), "should not intersect");
    PASS();
}

void test_aabb_no_overlap_vertical(void)
{
    retro_aabb_t a = {0, 0, 16, 16};
    retro_aabb_t b = {0, 20, 16, 16};
    
    TEST("AABB no overlap (vertical gap)");
    ASSERT_EQ(0, retro_aabb_intersects(&a, &b), "should not intersect");
    PASS();
}

void test_aabb_touching_edge(void)
{
    retro_aabb_t a = {0, 0, 16, 16};
    retro_aabb_t b = {16, 0, 16, 16};  /* Exactly touching */
    
    TEST("AABB touching edge (no overlap)");
    ASSERT_EQ(0, retro_aabb_intersects(&a, &b), "touching edges should not intersect");
    PASS();
}

void test_aabb_one_pixel_overlap(void)
{
    retro_aabb_t a = {0, 0, 16, 16};
    retro_aabb_t b = {15, 0, 16, 16};  /* 1 pixel overlap */
    
    TEST("AABB 1-pixel overlap");
    ASSERT_EQ(1, retro_aabb_intersects(&a, &b), "should intersect");
    PASS();
}

void test_aabb_full_overlap(void)
{
    retro_aabb_t a = {0, 0, 16, 16};
    retro_aabb_t b = {5, 5, 8, 8};  /* b inside a */
    
    TEST("AABB full containment");
    ASSERT_EQ(1, retro_aabb_intersects(&a, &b), "should intersect");
    PASS();
}

void test_aabb_same_position(void)
{
    retro_aabb_t a = {100, 100, 16, 16};
    retro_aabb_t b = {100, 100, 16, 16};
    
    TEST("AABB same position");
    ASSERT_EQ(1, retro_aabb_intersects(&a, &b), "should intersect");
    PASS();
}

void test_aabb_overlap_calculation(void)
{
    retro_aabb_t a = {10, 10, 20, 20};  /* 10,10 to 30,30 */
    retro_aabb_t b = {25, 15, 20, 20};  /* 25,15 to 45,35 */
    int16_t overlap_x, overlap_y;
    int result;
    
    TEST("AABB overlap calculation");
    
    result = retro_aabb_intersects_ex(&a, &b, &overlap_x, &overlap_y);
    
    ASSERT_EQ(1, result, "should intersect");
    /* a's right edge (30) overlaps b's left edge (25) by 5 pixels */
    ASSERT_EQ(5, overlap_x, "X overlap should be 5");
    
    PASS();
}

void test_aabb_resolve_horizontal(void)
{
    retro_aabb_t a = {10, 10, 16, 16};  /* 10,10 to 26,26 */
    retro_aabb_t b = {20, 10, 16, 16};  /* 20,10 to 36,26 - 6px X overlap, 16px Y overlap */
    int16_t resolve_x, resolve_y;
    int result;
    
    TEST("AABB resolve (smaller X overlap)");
    
    result = retro_aabb_resolve(&a, &b, &resolve_x, &resolve_y);
    
    ASSERT_EQ(1, result, "should intersect");
    /* X overlap (6) < Y overlap (16), so resolve on X */
    ASSERT_TRUE(resolve_x != 0, "should resolve on X axis");
    ASSERT_EQ(0, resolve_y, "should not resolve on Y axis");
    
    PASS();
}

void test_aabb_negative_coords(void)
{
    retro_aabb_t a = {-10, -10, 20, 20};  /* -10,-10 to 10,10 */
    retro_aabb_t b = {5, 5, 20, 20};      /* 5,5 to 25,25 */
    
    TEST("AABB negative coordinates");
    ASSERT_EQ(1, retro_aabb_intersects(&a, &b), "should intersect across origin");
    PASS();
}

/*============================================================================
 * COLLISION SYSTEM INITIALIZATION TESTS
 *============================================================================*/

void test_collision_init_basic(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {
        .world_width = 320,
        .world_height = 200,
        .cell_size = 16,
        .tile_collision_map = NULL,
        .tile_map_width = 0,
        .tile_map_height = 0,
        .tile_size = 16
    };
    int result;
    
    TEST("Collision system init (basic)");
    
    result = retro_collision_init(&col, &cfg);
    
    ASSERT_EQ(0, result, "init should succeed");
    ASSERT_EQ(20, col.grid_width, "grid width should be 320/16=20");
    ASSERT_EQ(13, col.grid_height, "grid height should be ceil(200/16)=13");
    
    PASS();
}

void test_collision_init_with_tiles(void)
{
    retro_collision_t col;
    uint8_t tile_map[32 * 20];  /* 32 tiles wide, 20 tiles tall (fits in 40x26 grid) */
    retro_collision_config_t cfg = {
        .world_width = 512,
        .world_height = 320,
        .cell_size = 16,
        .tile_collision_map = tile_map,
        .tile_map_width = 32,
        .tile_map_height = 20,
        .tile_size = 16
    };
    int result;
    
    TEST("Collision system init (with tiles)");
    
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    result = retro_collision_init(&col, &cfg);
    
    ASSERT_EQ(0, result, "init should succeed");
    ASSERT_EQ(32, col.grid_width, "grid width");
    ASSERT_EQ(20, col.grid_height, "grid height");
    ASSERT_TRUE(col.tile_map == tile_map, "tile map pointer");
    
    PASS();
}

void test_collision_init_invalid(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {
        .world_width = 2000,  /* Too large */
        .world_height = 2000,
        .cell_size = 16,
        .tile_collision_map = NULL,
        .tile_map_width = 0,
        .tile_map_height = 0,
        .tile_size = 16
    };
    int result;
    
    TEST("Collision system init (invalid - too large)");
    
    result = retro_collision_init(&col, &cfg);
    
    ASSERT_EQ(-1, result, "should fail for oversized world");
    
    PASS();
}

/*============================================================================
 * SPATIAL GRID TESTS
 *============================================================================*/

void test_grid_add_remove(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t box;
    
    TEST("Grid add/remove box");
    
    retro_collision_init(&col, &cfg);
    retro_collision_box_init(&box, 50, 50, 16, 16, 
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ALL);
    
    ASSERT_EQ(0, retro_collision_add(&col, &box), "add should succeed");
    ASSERT_TRUE(box.grid_x >= 0, "should have valid grid_x");
    ASSERT_TRUE(box.grid_y >= 0, "should have valid grid_y");
    
    retro_collision_remove(&col, &box);
    ASSERT_EQ(-1, box.grid_x, "grid_x should be -1 after remove");
    
    PASS();
}

void test_grid_update_same_cell(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t box;
    int8_t orig_x, orig_y;
    
    TEST("Grid update (same cell)");
    
    retro_collision_init(&col, &cfg);
    retro_collision_box_init(&box, 50, 50, 16, 16,
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ALL);
    retro_collision_add(&col, &box);
    
    orig_x = box.grid_x;
    orig_y = box.grid_y;
    
    /* Move within same cell */
    retro_collision_box_move(&box, 2, 2);
    retro_collision_update(&col, &box);
    
    ASSERT_EQ(orig_x, box.grid_x, "grid_x should not change");
    ASSERT_EQ(orig_y, box.grid_y, "grid_y should not change");
    
    PASS();
}

void test_grid_update_different_cell(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t box;
    int8_t orig_x, orig_y;
    
    TEST("Grid update (move to different cell)");
    
    retro_collision_init(&col, &cfg);
    retro_collision_box_init(&box, 8, 8, 16, 16,  /* Center at 16,16 -> cell 1,1 */
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ALL);
    retro_collision_add(&col, &box);
    
    orig_x = box.grid_x;
    orig_y = box.grid_y;
    
    /* Move to different cell */
    retro_collision_box_set_pos(&box, 50, 50);  /* Center at 58,58 -> cell 3,3 */
    retro_collision_update(&col, &box);
    
    ASSERT_TRUE(box.grid_x != orig_x || box.grid_y != orig_y, 
                "grid position should change");
    
    PASS();
}

/*============================================================================
 * LAYER FILTERING TESTS
 *============================================================================*/

void test_layer_filtering_match(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t player, enemy;
    retro_collision_result_t results[4];
    int count;
    
    TEST("Layer filtering (matching layers)");
    
    retro_collision_init(&col, &cfg);
    
    /* Player collides with enemies */
    retro_collision_box_init(&player, 50, 50, 16, 16,
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ENEMY);
    /* Enemy collides with players */
    retro_collision_box_init(&enemy, 55, 55, 16, 16,
                              COLLISION_LAYER_ENEMY, COLLISION_LAYER_PLAYER);
    
    retro_collision_add(&col, &player);
    retro_collision_add(&col, &enemy);
    
    count = retro_collision_test_box(&col, &player, results, 4);
    
    ASSERT_EQ(1, count, "should find 1 collision");
    ASSERT_TRUE(results[0].other == &enemy, "should collide with enemy");
    
    PASS();
}

void test_layer_filtering_no_match(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t player, pickup;
    retro_collision_result_t results[4];
    int count;
    
    TEST("Layer filtering (non-matching layers)");
    
    retro_collision_init(&col, &cfg);
    
    /* Player only collides with enemies (not pickups) */
    retro_collision_box_init(&player, 50, 50, 16, 16,
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ENEMY);
    /* Pickup doesn't collide with players */
    retro_collision_box_init(&pickup, 55, 55, 16, 16,
                              COLLISION_LAYER_PICKUP, COLLISION_LAYER_NONE);
    
    retro_collision_add(&col, &player);
    retro_collision_add(&col, &pickup);
    
    count = retro_collision_test_box(&col, &player, results, 4);
    
    ASSERT_EQ(0, count, "should find 0 collisions (layer mismatch)");
    
    PASS();
}

void test_layer_filtering_bidirectional(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t a, b;
    retro_collision_result_t results[4];
    int count;
    
    TEST("Layer filtering (bidirectional check)");
    
    retro_collision_init(&col, &cfg);
    
    /* a's mask includes b's layer, but b's mask does NOT include a's layer */
    retro_collision_box_init(&a, 50, 50, 16, 16,
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ENEMY);
    retro_collision_box_init(&b, 55, 55, 16, 16,
                              COLLISION_LAYER_ENEMY, COLLISION_LAYER_NONE);
    
    retro_collision_add(&col, &a);
    retro_collision_add(&col, &b);
    
    /* Should still collide because a.mask & b.layer is true */
    count = retro_collision_test_box(&col, &a, results, 4);
    
    ASSERT_EQ(1, count, "should collide (one-way layer match is sufficient)");
    
    PASS();
}

/*============================================================================
 * TILE COLLISION TESTS
 *============================================================================*/

void test_tile_collision_none(void)
{
    retro_collision_t col;
    uint8_t tile_map[20 * 12];  /* 20x12 tiles */
    retro_collision_config_t cfg = {
        .world_width = 320,
        .world_height = 192,
        .cell_size = 16,
        .tile_collision_map = tile_map,
        .tile_map_width = 20,
        .tile_map_height = 12,
        .tile_size = 16
    };
    retro_collision_box_t box;
    retro_collision_result_t result;
    
    TEST("Tile collision (all empty)");
    
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    retro_collision_init(&col, &cfg);
    retro_collision_box_init(&box, 50, 50, 16, 16, COLLISION_LAYER_PLAYER, 0);
    
    ASSERT_EQ(0, retro_collision_test_tiles(&col, &box, &result), 
              "should not collide with empty tiles");
    
    PASS();
}

void test_tile_collision_solid(void)
{
    retro_collision_t col;
    uint8_t tile_map[20 * 12];
    retro_collision_config_t cfg = {
        .world_width = 320,
        .world_height = 192,
        .cell_size = 16,
        .tile_collision_map = tile_map,
        .tile_map_width = 20,
        .tile_map_height = 12,
        .tile_size = 16
    };
    retro_collision_box_t box;
    retro_collision_result_t result;
    
    TEST("Tile collision (solid block)");
    
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    /* Place solid tile at (3, 3) = pixel (48, 48) to (64, 64) */
    tile_map[3 * 20 + 3] = TILE_COLLISION_SOLID;
    
    retro_collision_init(&col, &cfg);
    
    /* Box overlapping the solid tile */
    retro_collision_box_init(&box, 50, 50, 16, 16, COLLISION_LAYER_PLAYER, 0);
    
    ASSERT_EQ(1, retro_collision_test_tiles(&col, &box, &result),
              "should collide with solid tile");
    ASSERT_EQ(3, result.tile_x, "tile_x should be 3");
    ASSERT_EQ(3, result.tile_y, "tile_y should be 3");
    ASSERT_EQ(TILE_COLLISION_SOLID, result.tile_type, "type should be SOLID");
    
    PASS();
}

void test_tile_collision_platform(void)
{
    retro_collision_t col;
    uint8_t tile_map[20 * 12];
    retro_collision_config_t cfg = {
        .world_width = 320,
        .world_height = 192,
        .cell_size = 16,
        .tile_collision_map = tile_map,
        .tile_map_width = 20,
        .tile_map_height = 12,
        .tile_size = 16
    };
    retro_collision_box_t box;
    retro_collision_result_t result;
    
    TEST("Tile collision (one-way platform)");
    
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    /* Platform at (5, 5) = pixel (80, 80) */
    tile_map[5 * 20 + 5] = TILE_COLLISION_PLATFORM;
    
    retro_collision_init(&col, &cfg);
    
    /* Box landing on top of platform (bottom of box at platform top) */
    retro_collision_box_init(&box, 80, 65, 16, 16, COLLISION_LAYER_PLAYER, 0);
    /* Box bottom = 65 + 16 = 81, platform top = 80 */
    /* Box is just below top of platform */
    
    ASSERT_EQ(1, retro_collision_test_tiles(&col, &box, &result),
              "should collide when landing on platform");
    
    PASS();
}

void test_tile_get_set(void)
{
    retro_collision_t col;
    uint8_t tile_map[20 * 12];
    retro_collision_config_t cfg = {
        .world_width = 320,
        .world_height = 192,
        .cell_size = 16,
        .tile_collision_map = tile_map,
        .tile_map_width = 20,
        .tile_map_height = 12,
        .tile_size = 16
    };
    
    TEST("Tile get/set");
    
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    retro_collision_init(&col, &cfg);
    
    /* Get tile at world position */
    ASSERT_EQ(TILE_COLLISION_NONE, retro_collision_get_tile(&col, 50, 50), 
              "initial tile should be NONE");
    
    /* Set tile */
    retro_collision_set_tile(&col, 3, 3, TILE_COLLISION_SOLID);
    
    /* Get by tile coords */
    ASSERT_EQ(TILE_COLLISION_SOLID, retro_collision_get_tile_at(&col, 3, 3),
              "tile should now be SOLID");
    
    /* Get by world coords (48-63, 48-63 is tile 3,3) */
    ASSERT_EQ(TILE_COLLISION_SOLID, retro_collision_get_tile(&col, 50, 50),
              "world coords should return SOLID");
    
    PASS();
}

/*============================================================================
 * MOVEMENT AND RESOLUTION TESTS
 *============================================================================*/

void test_move_no_collision(void)
{
    retro_collision_t col;
    uint8_t tile_map[20 * 12];
    retro_collision_config_t cfg = {320, 192, 16, tile_map, 20, 12, 16};
    retro_collision_box_t box;
    retro_move_result_t result;
    
    TEST("Move with no collision");
    
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    retro_collision_init(&col, &cfg);
    retro_collision_box_init(&box, 50, 50, 16, 16, COLLISION_LAYER_PLAYER, 0);
    
    retro_collision_move(&col, &box, 10, 5, &result);
    
    ASSERT_EQ(60, result.final_x, "final_x should be 50+10=60");
    ASSERT_EQ(55, result.final_y, "final_y should be 50+5=55");
    ASSERT_EQ(0, result.blocked_x, "should not be blocked X");
    ASSERT_EQ(0, result.blocked_y, "should not be blocked Y");
    
    PASS();
}

void test_move_blocked_by_tile(void)
{
    retro_collision_t col;
    uint8_t tile_map[20 * 12];
    retro_collision_config_t cfg = {320, 192, 16, tile_map, 20, 12, 16};
    retro_collision_box_t box;
    retro_move_result_t result;
    
    TEST("Move blocked by tile");
    
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    /* Create a vertical wall at column 5 (x:80-95) spanning rows 2-4 */
    tile_map[2 * 20 + 5] = TILE_COLLISION_SOLID;
    tile_map[3 * 20 + 5] = TILE_COLLISION_SOLID;
    tile_map[4 * 20 + 5] = TILE_COLLISION_SOLID;
    
    retro_collision_init(&col, &cfg);
    /* Start at (50, 50) which is row 3, move right toward the wall at x=80 */
    /* After dx=50, box would be at x:100-115 which is PAST the wall at x:80-95 */
    /* We need to start closer or move less so we actually collide */
    /* Box at x=50 + dx=40 = x:90-105, which overlaps tile x:80-95 */
    retro_collision_box_init(&box, 50, 50, 16, 16, COLLISION_LAYER_PLAYER, 0);
    
    /* Move_and_slide handles tile collision properly */
    retro_collision_move_and_slide(&col, &box, 40, 0, &result);
    
    /* Box moved from x=50 by dx=40 would land at x=90, overlapping tile at x=80-95 */
    /* Collision should push box left so its right edge is at tile left edge (80) */
    /* Final x should be 80-16=64 */
    ASSERT_EQ(1, result.blocked_x, "should be blocked X");
    ASSERT_EQ(64, result.final_x, "should be pushed left of tile");
    
    PASS();
}

void test_move_and_slide(void)
{
    retro_collision_t col;
    uint8_t tile_map[20 * 12];
    retro_collision_config_t cfg = {320, 192, 16, tile_map, 20, 12, 16};
    retro_collision_box_t box;
    retro_move_result_t result;
    
    TEST("Move and slide along wall");
    
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    /* Create a vertical wall at x=80 (tiles 5,0 through 5,5) */
    tile_map[0 * 20 + 5] = TILE_COLLISION_SOLID;
    tile_map[1 * 20 + 5] = TILE_COLLISION_SOLID;
    tile_map[2 * 20 + 5] = TILE_COLLISION_SOLID;
    tile_map[3 * 20 + 5] = TILE_COLLISION_SOLID;
    
    retro_collision_init(&col, &cfg);
    /* Start at (50, 16), try to move diagonally right-down */
    retro_collision_box_init(&box, 50, 16, 16, 16, COLLISION_LAYER_PLAYER, 0);
    
    retro_collision_move_and_slide(&col, &box, 40, 20, &result);
    
    /* X should be blocked at wall, Y should slide down */
    ASSERT_EQ(1, result.blocked_x, "X should be blocked");
    ASSERT_TRUE(result.final_y > 16, "should have slid down on Y");
    
    PASS();
}

void test_gravity_landing(void)
{
    retro_collision_t col;
    uint8_t tile_map[20 * 12];
    retro_collision_config_t cfg = {320, 192, 16, tile_map, 20, 12, 16};
    retro_collision_box_t box;
    retro_move_result_t result;
    
    TEST("Gravity landing on ground");
    
    memset(tile_map, TILE_COLLISION_NONE, sizeof(tile_map));
    /* Ground at row 8 (y = 128-143) */
    for (int x = 0; x < 20; x++) {
        tile_map[8 * 20 + x] = TILE_COLLISION_SOLID;
    }
    
    retro_collision_init(&col, &cfg);
    /* Start above ground at y=110, apply gravity (move down 30) */
    /* Box bottom after move = 110+16+30 = 156, but we check after y move */
    /* Actually: box.y becomes 110+30=140, box occupies y:140-155 */
    /* Ground at y:128-143 - overlap is y:140-143 (4 pixels) */
    retro_collision_box_init(&box, 50, 110, 16, 16, COLLISION_LAYER_PLAYER, 0);
    
    retro_collision_move_and_slide(&col, &box, 0, 30, &result);
    
    ASSERT_EQ(1, result.on_ground, "should be on ground");
    ASSERT_EQ(1, result.blocked_y, "Y should be blocked");
    /* Ground top is at y=128, box should land with bottom at 128, so top at 128-16=112 */
    ASSERT_EQ(128 - 16, result.final_y, "should land on top of ground tile");
    
    PASS();
}

/*============================================================================
 * QUERY TESTS
 *============================================================================*/

void test_query_rect(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t boxes[5];
    retro_collision_box_t *results[4];
    int count;
    int i;
    
    TEST("Query rect");
    
    retro_collision_init(&col, &cfg);
    
    /* Create 5 boxes at different positions */
    for (i = 0; i < 5; i++) {
        retro_collision_box_init(&boxes[i], i * 30, 50, 16, 16,
                                  COLLISION_LAYER_ENEMY, COLLISION_LAYER_ALL);
        retro_collision_add(&col, &boxes[i]);
    }
    /* boxes at x: 0, 30, 60, 90, 120 */
    
    /* Query rect (50, 40, 50, 30) should find boxes at 60 and 90 */
    count = retro_collision_query_rect(&col, 50, 40, 50, 30,
                                        results, 4, COLLISION_LAYER_ENEMY);
    
    ASSERT_TRUE(count >= 2, "should find at least 2 boxes");
    
    PASS();
}

void test_query_point(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t box;
    retro_collision_box_t *found;
    
    TEST("Query point");
    
    retro_collision_init(&col, &cfg);
    retro_collision_box_init(&box, 50, 50, 16, 16,
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ALL);
    retro_collision_add(&col, &box);
    
    /* Point inside box */
    found = retro_collision_query_point(&col, 55, 55, COLLISION_LAYER_ALL);
    ASSERT_TRUE(found == &box, "should find box at point inside");
    
    /* Point outside box */
    found = retro_collision_query_point(&col, 100, 100, COLLISION_LAYER_ALL);
    ASSERT_NULL(found, "should not find box at point outside");
    
    PASS();
}

/*============================================================================
 * EDGE CASE TESTS
 *============================================================================*/

void test_box_at_world_edge(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t box;
    
    TEST("Box at world edge");
    
    retro_collision_init(&col, &cfg);
    
    /* Box at far right edge */
    retro_collision_box_init(&box, 310, 100, 16, 16,
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ALL);
    
    ASSERT_EQ(0, retro_collision_add(&col, &box), "add should succeed at edge");
    
    PASS();
}

void test_box_outside_world(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t box;
    
    TEST("Box outside world bounds");
    
    retro_collision_init(&col, &cfg);
    
    /* Box completely outside world */
    retro_collision_box_init(&box, -50, -50, 16, 16,
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ALL);
    
    /* Should not crash, just not be in grid */
    ASSERT_EQ(0, retro_collision_add(&col, &box), "add should succeed (but not in grid)");
    ASSERT_EQ(-1, box.grid_x, "should not be in grid");
    
    PASS();
}

void test_many_boxes_same_cell(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t boxes[COLLISION_CELL_MAX_BOXES + 2];
    int i;
    int failures = 0;
    
    TEST("Many boxes in same cell");
    
    retro_collision_init(&col, &cfg);
    
    /* Try to add more boxes than cell capacity to same location */
    for (i = 0; i < COLLISION_CELL_MAX_BOXES + 2; i++) {
        retro_collision_box_init(&boxes[i], 50, 50, 8, 8,
                                  COLLISION_LAYER_ENEMY, COLLISION_LAYER_ALL);
        if (retro_collision_add(&col, &boxes[i]) != 0) {
            failures++;
        }
    }
    
    /* Last few should fail (cell full) */
    ASSERT_TRUE(failures > 0, "some adds should fail when cell is full");
    
    PASS();
}

void test_inactive_box_ignored(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t player, enemy;
    retro_collision_result_t results[4];
    int count;
    
    TEST("Inactive box ignored in collision");
    
    retro_collision_init(&col, &cfg);
    
    retro_collision_box_init(&player, 50, 50, 16, 16,
                              COLLISION_LAYER_PLAYER, COLLISION_LAYER_ENEMY);
    retro_collision_box_init(&enemy, 55, 55, 16, 16,
                              COLLISION_LAYER_ENEMY, COLLISION_LAYER_PLAYER);
    
    retro_collision_add(&col, &player);
    retro_collision_add(&col, &enemy);
    
    /* Deactivate enemy */
    enemy.active = 0;
    
    count = retro_collision_test_box(&col, &player, results, 4);
    
    ASSERT_EQ(0, count, "inactive box should be ignored");
    
    PASS();
}

/*============================================================================
 * STATISTICS TESTS
 *============================================================================*/

void test_collision_stats(void)
{
    retro_collision_t col;
    retro_collision_config_t cfg = {320, 200, 16, NULL, 0, 0, 16};
    retro_collision_box_t boxes[5];
    retro_collision_result_t results[4];
    uint32_t broad, narrow, tiles;
    int i;
    
    TEST("Collision statistics");
    
    retro_collision_init(&col, &cfg);
    retro_collision_reset_stats(&col);
    
    for (i = 0; i < 5; i++) {
        retro_collision_box_init(&boxes[i], 50 + i * 2, 50, 16, 16,
                                  COLLISION_LAYER_ENEMY, COLLISION_LAYER_ALL);
        retro_collision_add(&col, &boxes[i]);
    }
    
    /* Perform collision test */
    retro_collision_test_box(&col, &boxes[0], results, 4);
    
    retro_collision_get_stats(&col, &broad, &narrow, &tiles);
    
    ASSERT_TRUE(broad > 0, "broad phase tests should be > 0");
    ASSERT_TRUE(narrow > 0, "narrow phase tests should be > 0");
    
    PASS();
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("\n=== Collision Detection Unit Tests ===\n\n");
    
    printf("AABB Intersection Tests:\n");
    test_aabb_no_overlap();
    test_aabb_no_overlap_vertical();
    test_aabb_touching_edge();
    test_aabb_one_pixel_overlap();
    test_aabb_full_overlap();
    test_aabb_same_position();
    test_aabb_overlap_calculation();
    test_aabb_resolve_horizontal();
    test_aabb_negative_coords();
    
    printf("\nCollision System Initialization:\n");
    test_collision_init_basic();
    test_collision_init_with_tiles();
    test_collision_init_invalid();
    
    printf("\nSpatial Grid Tests:\n");
    test_grid_add_remove();
    test_grid_update_same_cell();
    test_grid_update_different_cell();
    
    printf("\nLayer Filtering Tests:\n");
    test_layer_filtering_match();
    test_layer_filtering_no_match();
    test_layer_filtering_bidirectional();
    
    printf("\nTile Collision Tests:\n");
    test_tile_collision_none();
    test_tile_collision_solid();
    test_tile_collision_platform();
    test_tile_get_set();
    
    printf("\nMovement and Resolution Tests:\n");
    test_move_no_collision();
    test_move_blocked_by_tile();
    test_move_and_slide();
    test_gravity_landing();
    
    printf("\nQuery Tests:\n");
    test_query_rect();
    test_query_point();
    
    printf("\nEdge Case Tests:\n");
    test_box_at_world_edge();
    test_box_outside_world();
    test_many_boxes_same_cell();
    test_inactive_box_ignored();
    
    printf("\nStatistics Tests:\n");
    test_collision_stats();
    
    printf("\n=== Results: %d/%d tests passed ===\n\n", g_tests_passed, g_tests_run);
    
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
