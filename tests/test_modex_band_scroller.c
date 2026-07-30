/*
 * test_modex_band_scroller.c - Configurable Mode X band scheduler tests
 */

#include <stdio.h>
#include <string.h>

#include "retro/modex_band_scroller.h"

static int tests_passed;
static int tests_failed;
static int shift_calls;
static int stream_calls;
static uint16_t captured_shift_count;
static uint16_t captured_edge_count;
static retro_modex_band_shift_desc_t
    captured_shifts[RETRO_MODEX_BAND_MAX_BANDS];
static retro_modex_band_edge_desc_t
    captured_edges[RETRO_MODEX_BAND_MAX_EDGE_DESCS * 2];

#define ASSERT_EQ(actual, expected) do { \
    long actual_value = (long)(actual); \
    long expected_value = (long)(expected); \
    if (actual_value != expected_value) { \
        printf(" [FAIL]\n    Expected %ld, got %ld (line %d)\n", \
               expected_value, actual_value, __LINE__); \
        tests_failed++; \
        return; \
    } \
} while (0)

#define ASSERT_TRUE(condition) do { \
    if (!(condition)) { \
        printf(" [FAIL]\n    Assertion failed: %s (line %d)\n", \
               #condition, __LINE__); \
        tests_failed++; \
        return; \
    } \
} while (0)

#define RUN_TEST(name) do { \
    int failures_before = tests_failed; \
    printf("  %-55s", #name); \
    test_##name(); \
    if (tests_failed == failures_before) { \
        printf(" [PASS]\n"); \
        tests_passed++; \
    } \
} while (0)

void modex_band_shift_batch(
    const retro_modex_band_shift_desc_t *descriptors,
    uint16_t count, uint16_t screen_stride)
{
    uint16_t index;

    (void)screen_stride;
    shift_calls++;
    captured_shift_count = count;
    for (index = 0; index < count; index++) {
        captured_shifts[index] = descriptors[index];
    }
}

void modex_band_stream_edges_batch(
    const retro_modex_band_edge_desc_t *descriptors,
    uint16_t count, uint16_t screen_stride)
{
    uint16_t index;

    (void)screen_stride;
    stream_calls++;
    for (index = 0; index < count; index++) {
        captured_edges[captured_edge_count++] = descriptors[index];
    }
}

static void reset_capture(void)
{
    shift_calls = 0;
    stream_calls = 0;
    captured_shift_count = 0;
    captured_edge_count = 0;
    memset(captured_shifts, 0, sizeof(captured_shifts));
    memset(captured_edges, 0, sizeof(captured_edges));
}

static retro_modex_band_scroller_config_t make_config(
    const retro_modex_band_def_t *bands, uint16_t count)
{
    retro_modex_band_scroller_config_t config;

    memset(&config, 0, sizeof(config));
    config.base_offset = 0;
    config.screen_stride = 168;
    config.tile_cache_addr = 0xE000;
    config.tile_stride = 64;
    config.band_count = count;
    config.bands = bands;
    return config;
}

static void test_init_accepts_one_to_four_bands(void)
{
    static const uint8_t strip[] = { 1, 2 };
    retro_modex_band_def_t bands[4];
    retro_modex_band_scroller_config_t config;
    retro_modex_band_scroller_t scroller;
    uint16_t index;

    memset(bands, 0, sizeof(bands));
    for (index = 0; index < 4; index++) {
        bands[index].height = 8;
        bands[index].speed_pixels = (uint16_t)(index + 1) * 2;
        bands[index].strip_columns = 2;
        bands[index].tile_strip = strip;
    }
    config = make_config(bands, 4);

    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(scroller.band_count, 4);
    ASSERT_EQ(scroller.total_height, 32);
    ASSERT_EQ(scroller.bands[0].base_offset, 0);
    ASSERT_EQ(scroller.bands[1].base_offset, 8 * 168);
    ASSERT_EQ(scroller.bands[3].base_offset, 24 * 168);
}

static void test_init_rejects_invalid_definitions(void)
{
    static const uint8_t strip[] = { 1 };
    retro_modex_band_def_t bands[5];
    retro_modex_band_scroller_config_t config;
    retro_modex_band_scroller_t scroller;

    memset(bands, 0, sizeof(bands));
    bands[0].height = 16;
    bands[0].speed_pixels = 4;
    bands[0].strip_columns = 1;
    bands[0].tile_strip = strip;
    config = make_config(bands, 1);

    config.band_count = 0;
    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_ERROR_COUNT);
    config.band_count = 5;
    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_ERROR_COUNT);

    config.band_count = 1;
    bands[0].height = 12;
    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_ERROR_HEIGHT);
    bands[0].height = 16;
    bands[0].speed_pixels = 17;
    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_ERROR_SPEED);
    bands[0].speed_pixels = 4;
    bands[0].tile_strip = 0;
    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_ERROR_STRIP);
    bands[0].tile_strip = strip;
    config.screen_stride = 79;
    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_ERROR_LAYOUT);
    config.screen_stride = 168;
    config.base_offset = 0xFF00;
    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_ERROR_LAYOUT);
}

static void test_initial_draw_clips_eight_pixel_band(void)
{
    static const uint8_t strip[] = { 2, 3 };
    retro_modex_band_def_t band = { 8, 4, 2, strip };
    retro_modex_band_scroller_config_t config = make_config(&band, 1);
    retro_modex_band_scroller_t scroller;

    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_OK);
    reset_capture();
    ASSERT_EQ(retro_modex_band_scroller_draw_initial(&scroller),
              RETRO_MODEX_BAND_OK);

    ASSERT_EQ(stream_calls, 2);
    ASSERT_EQ(captured_edge_count, 80);
    ASSERT_EQ(captured_edges[0].dest_offset, 0);
    ASSERT_EQ(captured_edges[0].source_offset, 0xE000 + 2 * 64);
    ASSERT_EQ(captured_edges[0].rows, 8);
    ASSERT_EQ(captured_edges[4].source_offset, 0xE000 + 3 * 64);
    ASSERT_EQ(captured_edges[79].dest_offset, 79);
}

static void test_cadence_matches_four_six_eight_ten(void)
{
    static const uint8_t strips[4][2] = {
        { 1, 2 }, { 3, 4 }, { 5, 6 }, { 7, 8 }
    };
    retro_modex_band_def_t bands[4];
    retro_modex_band_scroller_config_t config;
    retro_modex_band_scroller_t scroller;
    static const int first_amounts[4] = { 1, 1, 2, 2 };
    static const int second_amounts[4] = { 1, 2, 2, 3 };
    uint16_t index;

    for (index = 0; index < 4; index++) {
        bands[index].height = 16;
        bands[index].speed_pixels = (uint16_t)(4 + index * 2);
        bands[index].strip_columns = 2;
        bands[index].tile_strip = strips[index];
    }
    config = make_config(bands, 4);
    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_OK);

    reset_capture();
    ASSERT_EQ(retro_modex_band_scroller_prepare(&scroller, 1),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(scroller.shift_count, 4);
    ASSERT_EQ(scroller.edge_count, 6);
    for (index = 0; index < 4; index++) {
        ASSERT_EQ(scroller.shift_descs[index].amount, first_amounts[index]);
    }
    ASSERT_EQ(retro_modex_band_scroller_apply(&scroller),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(shift_calls, 1);
    ASSERT_EQ(stream_calls, 1);
    ASSERT_EQ(captured_edge_count, 6);

    reset_capture();
    ASSERT_EQ(retro_modex_band_scroller_prepare(&scroller, 1),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(scroller.edge_count, 8);
    for (index = 0; index < 4; index++) {
        ASSERT_EQ(scroller.shift_descs[index].amount, second_amounts[index]);
    }
    ASSERT_EQ(retro_modex_band_scroller_apply(&scroller),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(captured_edge_count, 8);
}

static void test_reversal_cancels_fractional_progress(void)
{
    static const uint8_t strip[] = { 1, 2 };
    retro_modex_band_def_t band = { 16, 6, 2, strip };
    retro_modex_band_scroller_config_t config = make_config(&band, 1);
    retro_modex_band_scroller_t scroller;

    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(retro_modex_band_scroller_prepare(&scroller, 1),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(scroller.shift_descs[0].amount, 1);
    ASSERT_EQ(scroller.bands[0].pixel_remainder, 2);
    ASSERT_EQ(retro_modex_band_scroller_apply(&scroller),
              RETRO_MODEX_BAND_OK);

    ASSERT_EQ(retro_modex_band_scroller_prepare(&scroller, -1),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(scroller.shift_descs[0].amount, -1);
    ASSERT_EQ(scroller.bands[0].pixel_remainder, 0);
    ASSERT_EQ(scroller.bands[0].scroll_byte, 0);
}

static void test_multirow_strip_prepares_partial_last_row(void)
{
    static const uint8_t strip[] = { 10, 11, 20, 21 };
    retro_modex_band_def_t band = { 24, 4, 2, strip };
    retro_modex_band_scroller_config_t config = make_config(&band, 1);
    retro_modex_band_scroller_t scroller;

    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(scroller.bands[0].tile_rows, 2);
    ASSERT_EQ(retro_modex_band_scroller_prepare(&scroller, 1),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(scroller.edge_count, 2);
    ASSERT_EQ(scroller.edge_descs[0].rows, 16);
    ASSERT_EQ(scroller.edge_descs[1].rows, 8);
    ASSERT_EQ(scroller.edge_descs[1].dest_offset, 16 * 168 + 79);
    ASSERT_EQ(scroller.edge_descs[1].source_offset,
              0xE000 + 20 * 64);
}

static void test_prepare_requires_apply_before_next_update(void)
{
    static const uint8_t strip[] = { 1 };
    retro_modex_band_def_t band = { 16, 4, 1, strip };
    retro_modex_band_scroller_config_t config = make_config(&band, 1);
    retro_modex_band_scroller_t scroller;

    ASSERT_EQ(retro_modex_band_scroller_init(&scroller, &config),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(retro_modex_band_scroller_prepare(&scroller, 1),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(retro_modex_band_scroller_prepare(&scroller, 1),
              RETRO_MODEX_BAND_ERROR_PENDING);
    ASSERT_EQ(retro_modex_band_scroller_apply(&scroller),
              RETRO_MODEX_BAND_OK);
    ASSERT_EQ(retro_modex_band_scroller_apply(&scroller),
              RETRO_MODEX_BAND_ERROR_STATE);
}

int main(void)
{
    printf("Mode X Band Scroller Tests\n");
    printf("==========================\n");

    RUN_TEST(init_accepts_one_to_four_bands);
    RUN_TEST(init_rejects_invalid_definitions);
    RUN_TEST(initial_draw_clips_eight_pixel_band);
    RUN_TEST(cadence_matches_four_six_eight_ten);
    RUN_TEST(reversal_cancels_fractional_progress);
    RUN_TEST(multirow_strip_prepares_partial_last_row);
    RUN_TEST(prepare_requires_apply_before_next_update);

    printf("\nTests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);
    return tests_failed ? 1 : 0;
}
