#include <stdio.h>
#include <string.h>
#include "retro/depth_scene.h"

#define CAPACITY 12

static retro_depth_item_t items[CAPACITY];
static uint8_t order[CAPACITY];
static uint8_t positions[CAPACITY];
static retro_depth_scene_t scene;
static int passed;
static int failed;

#define CHECK(condition) do { \
    if (!(condition)) { \
        printf("FAIL line %d: %s\n", __LINE__, #condition); \
        failed++; \
        return; \
    } \
} while (0)

#define RUN(test) do { \
    retro_depth_scene_init(&scene, items, order, positions, CAPACITY); \
    test(); \
    if (!failed) { printf("  %-34s PASS\n", #test); passed++; } \
} while (0)

static int16_t add_item(int16_t x, int16_t y, int16_t anchor,
                        uint8_t plane, uint8_t suborder, uint8_t flags)
{
    retro_depth_item_def_t definition;

    memset(&definition, 0, sizeof(definition));
    definition.world_x = x;
    definition.world_y = y;
    definition.width = 16;
    definition.height = 16;
    definition.anchor_y = anchor;
    definition.plane = plane;
    definition.suborder = suborder;
    definition.flags = flags;
    return retro_depth_scene_add(&scene, &definition);
}

static void test_orders_plane_anchor_and_suborder(void)
{
    int16_t world_back = add_item(0, 80, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t upper = add_item(0, 10, 15, RETRO_DEPTH_PLANE_UPPER, 0, 0);
    int16_t world_front = add_item(0, 120, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t shadow = add_item(0, 80, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t body = add_item(0, 80, 15, RETRO_DEPTH_PLANE_WORLD, 4, 0);

    CHECK(retro_depth_scene_handle_at(&scene, 0) == world_back);
    CHECK(retro_depth_scene_handle_at(&scene, 1) == shadow);
    CHECK(retro_depth_scene_handle_at(&scene, 2) == body);
    CHECK(retro_depth_scene_handle_at(&scene, 3) == world_front);
    CHECK(retro_depth_scene_handle_at(&scene, 4) == upper);
}

static void test_horizontal_motion_does_not_sort(void)
{
    int16_t actor = add_item(20, 80, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    add_item(40, 120, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);

    CHECK(retro_depth_scene_set_position(&scene, (uint8_t)actor, 200, 80));
    CHECK(scene.last_comparisons == 0);
    CHECK(scene.last_shifts == 0);
    CHECK(retro_depth_scene_position_of(&scene, (uint8_t)actor) == 0);
}

static void test_crossing_repairs_only_local_order(void)
{
    int16_t first = add_item(0, 40, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t actor = add_item(0, 60, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t third = add_item(0, 80, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t fourth = add_item(0, 100, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);

    CHECK(retro_depth_scene_set_position(&scene, (uint8_t)actor, 0, 90));
    CHECK(scene.last_shifts == 1);
    CHECK(retro_depth_scene_handle_at(&scene, 0) == first);
    CHECK(retro_depth_scene_handle_at(&scene, 1) == third);
    CHECK(retro_depth_scene_handle_at(&scene, 2) == actor);
    CHECK(retro_depth_scene_handle_at(&scene, 3) == fourth);
}

static void test_bottom_edge_controls_occlusion(void)
{
    int16_t arch = add_item(0, 100, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t actor_top = add_item(8, 80, 31,
                                            RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t actor_bottom = add_item(8, 96, 15,
                                                RETRO_DEPTH_PLANE_WORLD, 0, 0);

    CHECK(retro_depth_scene_handle_at(&scene, 0) == actor_top);
    CHECK(retro_depth_scene_handle_at(&scene, 1) == actor_bottom);
    CHECK(retro_depth_scene_handle_at(&scene, 2) == arch);

    CHECK(retro_depth_scene_set_position(&scene, (uint8_t)actor_top, 8, 85));
    CHECK(retro_depth_scene_set_position(&scene, (uint8_t)actor_bottom,
                                         8, 101));
    CHECK(retro_depth_scene_handle_at(&scene, 0) == arch);
    CHECK(retro_depth_scene_handle_at(&scene, 1) == actor_top);
    CHECK(retro_depth_scene_handle_at(&scene, 2) == actor_bottom);
}

static void test_multipart_tree_crossing_stays_atomic(void)
{
    int16_t actor_shadow = add_item(8, 334, 15,
                                    RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t actor_top = add_item(8, 318, 31,
                                            RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t actor_bottom = add_item(8, 334, 15,
                                                RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t tree[6];
    int part;

    for (part = 0; part < 6; part++) {
        int16_t part_y = (int16_t)(304 + (part >> 1) * 16);
        int16_t anchor_y = (int16_t)(351 - part_y);
        tree[part] = add_item((int16_t)((part & 1) * 16),
                              part_y, anchor_y,
                              RETRO_DEPTH_PLANE_WORLD, 0, 0);
    }

    CHECK(retro_depth_scene_handle_at(&scene, 0) == actor_shadow);
    CHECK(retro_depth_scene_handle_at(&scene, 1) == actor_top);
    CHECK(retro_depth_scene_handle_at(&scene, 2) == actor_bottom);
    for (part = 0; part < 6; part++)
        CHECK(retro_depth_scene_handle_at(&scene,
                                          (uint8_t)(part + 3)) == tree[part]);

    CHECK(retro_depth_scene_set_position(&scene,
                                          (uint8_t)actor_shadow, 8, 336));
    CHECK(retro_depth_scene_set_position(&scene,
                                          (uint8_t)actor_top, 8, 320));
    CHECK(retro_depth_scene_set_position(&scene,
                                          (uint8_t)actor_bottom, 8, 336));
    CHECK(retro_depth_scene_handle_at(&scene, 0) == actor_shadow);
    CHECK(retro_depth_scene_handle_at(&scene, 1) == actor_top);
    CHECK(retro_depth_scene_handle_at(&scene, 2) == actor_bottom);
    for (part = 0; part < 6; part++)
        CHECK(retro_depth_scene_handle_at(&scene,
                                          (uint8_t)(part + 3)) == tree[part]);

    CHECK(retro_depth_scene_set_position(&scene,
                                          (uint8_t)actor_shadow, 8, 338));
    CHECK(retro_depth_scene_set_position(&scene,
                                          (uint8_t)actor_top, 8, 322));
    CHECK(retro_depth_scene_set_position(&scene,
                                          (uint8_t)actor_bottom, 8, 338));
    for (part = 0; part < 6; part++)
        CHECK(retro_depth_scene_handle_at(&scene,
                                          (uint8_t)part) == tree[part]);
    CHECK(retro_depth_scene_handle_at(&scene, 6) == actor_shadow);
    CHECK(retro_depth_scene_handle_at(&scene, 7) == actor_top);
    CHECK(retro_depth_scene_handle_at(&scene, 8) == actor_bottom);
}

static void test_equal_keys_remain_stable(void)
{
    int16_t first = add_item(0, 50, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t second = add_item(20, 50, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t third = add_item(40, 50, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);

    retro_depth_scene_rebuild(&scene);
    CHECK(retro_depth_scene_handle_at(&scene, 0) == first);
    CHECK(retro_depth_scene_handle_at(&scene, 1) == second);
    CHECK(retro_depth_scene_handle_at(&scene, 2) == third);
}

static void test_remove_updates_reverse_positions(void)
{
    int16_t first = add_item(0, 20, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t middle = add_item(0, 40, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t last = add_item(0, 60, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);

    CHECK(retro_depth_scene_remove(&scene, (uint8_t)middle));
    CHECK(scene.count == 2);
    CHECK(retro_depth_scene_handle_at(&scene, 0) == first);
    CHECK(retro_depth_scene_handle_at(&scene, 1) == last);
    CHECK(retro_depth_scene_position_of(&scene, (uint8_t)last) == 1);
    CHECK(retro_depth_scene_position_of(&scene, (uint8_t)middle) ==
          RETRO_DEPTH_INVALID_HANDLE);
}

static void test_collect_visible_keeps_depth_order(void)
{
    uint8_t visible[CAPACITY];
    int16_t offscreen;
    int16_t back;
    int16_t front;
    int16_t forced;
    uint8_t count;

    offscreen = add_item(400, 20, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    back = add_item(20, 30, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    front = add_item(20, 80, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    forced = add_item(500, 100, 15, RETRO_DEPTH_PLANE_FOREGROUND, 0,
                      RETRO_DEPTH_FLAG_NO_CULL);
    count = retro_depth_scene_collect_visible(&scene, 0, 0, 320, 200,
                                              visible, CAPACITY);

    CHECK(count == 3);
    CHECK(visible[0] == back);
    CHECK(visible[1] == front);
    CHECK(visible[2] == forced);
    CHECK(offscreen >= 0);
}

static void test_order_change_moves_between_planes(void)
{
    int16_t actor = add_item(0, 100, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0);
    int16_t bridge = add_item(0, 20, 15, RETRO_DEPTH_PLANE_UPPER, 0, 0);

    CHECK(retro_depth_scene_handle_at(&scene, 0) == actor);
    CHECK(retro_depth_scene_set_order(&scene, (uint8_t)actor,
                                      RETRO_DEPTH_PLANE_FOREGROUND, 15, 0));
    CHECK(retro_depth_scene_handle_at(&scene, 0) == bridge);
    CHECK(retro_depth_scene_handle_at(&scene, 1) == actor);
}

static void test_capacity_is_bounded(void)
{
    uint8_t i;

    for (i = 0; i < CAPACITY; i++)
        CHECK(add_item(0, i * 4, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0) >= 0);
    CHECK(add_item(0, 100, 15, RETRO_DEPTH_PLANE_WORLD, 0, 0) == -1);
}

int main(void)
{
    printf("Depth scene tests\n");
    RUN(test_orders_plane_anchor_and_suborder);
    RUN(test_horizontal_motion_does_not_sort);
    RUN(test_crossing_repairs_only_local_order);
    RUN(test_bottom_edge_controls_occlusion);
    RUN(test_multipart_tree_crossing_stays_atomic);
    RUN(test_equal_keys_remain_stable);
    RUN(test_remove_updates_reverse_positions);
    RUN(test_collect_visible_keeps_depth_order);
    RUN(test_order_change_moves_between_planes);
    RUN(test_capacity_is_bounded);
    printf("RESULT: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}