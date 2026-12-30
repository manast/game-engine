/*
 * test_viewport.c - Unit tests for viewport fitting
 */

#include <stdio.h>
#include "retro/viewport.h"

static int tests_passed;
static int tests_failed;

#define ASSERT_EQ(actual, expected) do { \
    if ((actual) != (expected)) { \
        printf(" [FAIL]\n    Expected %d, got %d (line %d)\n", \
               (int)(expected), (int)(actual), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while (0)

#define RUN_TEST(name) do { \
    printf("  %-50s", #name); \
    test_##name(); \
    if (tests_failed == failed_before) { \
        printf(" [PASS]\n"); \
        tests_passed++; \
    } \
} while (0)

static void test_small_room_centers_both_axes(void)
{
    retro_viewport_t viewport;

    retro_viewport_init(&viewport, 0, 0, 320, 168);
    retro_viewport_fit_world(&viewport, 200, 200, 288, 144);

    ASSERT_EQ(viewport.x, -16);
    ASSERT_EQ(viewport.y, -12);
}

static void test_tall_narrow_room_centers_x_and_scrolls_y(void)
{
    retro_viewport_t viewport;

    retro_viewport_init(&viewport, 0, 0, 320, 168);
    retro_viewport_fit_world(&viewport, 200, 250, 288, 640);

    ASSERT_EQ(viewport.x, -16);
    ASSERT_EQ(viewport.y, 250);

    retro_viewport_fit_world(&viewport, 0, 900, 288, 640);
    ASSERT_EQ(viewport.x, -16);
    ASSERT_EQ(viewport.y, 472);
}

static void test_wide_short_room_scrolls_x_and_centers_y(void)
{
    retro_viewport_t viewport;

    retro_viewport_init(&viewport, 0, 0, 320, 168);
    retro_viewport_fit_world(&viewport, 310, 200, 800, 144);

    ASSERT_EQ(viewport.x, 310);
    ASSERT_EQ(viewport.y, -12);

    retro_viewport_fit_world(&viewport, 900, 0, 800, 144);
    ASSERT_EQ(viewport.x, 480);
    ASSERT_EQ(viewport.y, -12);
}

static void test_centered_room_culling_uses_signed_edges(void)
{
    retro_viewport_t viewport;
    retro_rect_t rect;
    int16_t screen_x;
    int16_t screen_y;

    retro_viewport_init(&viewport, -16, -12, 320, 168);

    rect.x = 0;
    rect.y = 0;
    rect.width = 16;
    rect.height = 16;
    ASSERT_EQ(retro_viewport_intersects(&viewport, &rect), 1);
    ASSERT_EQ(retro_viewport_world_to_screen(
        &viewport, 0, 0, &screen_x, &screen_y), 1);
    ASSERT_EQ(screen_x, 16);
    ASSERT_EQ(screen_y, 12);

    rect.x = -32;
    rect.y = 0;
    ASSERT_EQ(retro_viewport_intersects(&viewport, &rect), 0);
    rect.x = -31;
    ASSERT_EQ(retro_viewport_intersects(&viewport, &rect), 1);

    rect.x = 304;
    ASSERT_EQ(retro_viewport_intersects(&viewport, &rect), 0);
    rect.x = 303;
    rect.width = 1;
    ASSERT_EQ(retro_viewport_intersects(&viewport, &rect), 1);

    rect.x = 0;
    rect.width = 16;
    rect.y = -28;
    ASSERT_EQ(retro_viewport_intersects(&viewport, &rect), 0);
    rect.y = -27;
    ASSERT_EQ(retro_viewport_intersects(&viewport, &rect), 1);

    rect.y = 156;
    ASSERT_EQ(retro_viewport_intersects(&viewport, &rect), 0);
    rect.y = 155;
    rect.height = 1;
    ASSERT_EQ(retro_viewport_intersects(&viewport, &rect), 1);
}

int main(void)
{
    int failed_before;

    printf("Viewport fit tests\n");

    failed_before = tests_failed;
    RUN_TEST(small_room_centers_both_axes);
    failed_before = tests_failed;
    RUN_TEST(tall_narrow_room_centers_x_and_scrolls_y);
    failed_before = tests_failed;
    RUN_TEST(wide_short_room_scrolls_x_and_centers_y);
    failed_before = tests_failed;
    RUN_TEST(centered_room_culling_uses_signed_edges);

    printf("\n%d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed ? 1 : 0;
}