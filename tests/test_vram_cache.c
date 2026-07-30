/*
 * test_vram_cache.c - Unit tests for strided VRAM cache allocator
 *
 * Compile and run (host):
 *   cc -o test_vram_cache tests/test_vram_cache.c engine/src/vram/vram_cache.c \
 *      -Iengine/include && ./test_vram_cache
 */

#include <stdio.h>
#include "retro/vram_cache.h"

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  %-55s", #name); \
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
        printf(" [FAIL]\n    Expected %u, got %u (line %d)\n", (unsigned)(b), (unsigned)(a), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

static void init_cache(retro_vram_cache_t *cache,
                       uint16_t stride,
                       uint16_t start_col,
                       uint16_t end_col,
                       uint16_t max_rows)
{
    retro_vram_cache_init(cache, stride, start_col, end_col, max_rows);
}

static void init_packed(retro_vram_cache_packed_t *cache,
                        uint16_t base,
                        uint16_t end)
{
    retro_vram_cache_packed_init(cache, base, end);
}

/*============================================================================
 * BASIC ALLOCATION TESTS
 *============================================================================*/

TEST(init_and_basic_alloc)
{
    retro_vram_cache_t cache;
    uint16_t offset;

    init_cache(&cache, 256, 96, 256, 256);
    offset = retro_vram_cache_alloc(&cache, 16, 16);

    ASSERT_EQ(offset, (uint16_t)(0 * 256 + 96));
}

TEST(alloc_sequential_same_row)
{
    retro_vram_cache_t cache;
    uint16_t a, b;

    init_cache(&cache, 256, 96, 256, 256);
    a = retro_vram_cache_alloc(&cache, 40, 8);
    b = retro_vram_cache_alloc(&cache, 20, 8);

    ASSERT_EQ(a, (uint16_t)(0 * 256 + 96));
    ASSERT_EQ(b, (uint16_t)(0 * 256 + 136));
}

TEST(alloc_wraps_to_next_row)
{
    retro_vram_cache_t cache;
    uint16_t a, b;

    init_cache(&cache, 256, 96, 256, 256);

    a = retro_vram_cache_alloc(&cache, 100, 10);
    b = retro_vram_cache_alloc(&cache, 80, 5); /* 100 + 80 > 160 => wrap */

    ASSERT_EQ(a, (uint16_t)(0 * 256 + 96));
    ASSERT_EQ(b, (uint16_t)(10 * 256 + 96));
}

TEST(alloc_updates_row_height)
{
    retro_vram_cache_t cache;
    uint16_t a, b;

    init_cache(&cache, 256, 96, 256, 256);

    a = retro_vram_cache_alloc(&cache, 60, 12);
    b = retro_vram_cache_alloc(&cache, 60, 4);  /* Should stay on same row */

    ASSERT_EQ(a, (uint16_t)(0 * 256 + 96));
    ASSERT_EQ(b, (uint16_t)(0 * 256 + 156));
}

TEST(alloc_too_wide_fails)
{
    retro_vram_cache_t cache;
    uint16_t offset;

    init_cache(&cache, 256, 96, 256, 256);
    offset = retro_vram_cache_alloc(&cache, 200, 1); /* >160 cols */

    ASSERT_EQ(offset, (uint16_t)VRAM_CACHE_INVALID);
}

TEST(alloc_out_of_rows_fails)
{
    retro_vram_cache_t cache;
    uint16_t a, b;

    init_cache(&cache, 256, 96, 256, 16);

    a = retro_vram_cache_alloc(&cache, 100, 12);
    b = retro_vram_cache_alloc(&cache, 80, 8); /* wrap => row 12 + 8 > 16 */

    ASSERT(a != VRAM_CACHE_INVALID);
    ASSERT_EQ(b, (uint16_t)VRAM_CACHE_INVALID);
}

TEST(reset_clears_state)
{
    retro_vram_cache_t cache;
    uint16_t a, b;

    init_cache(&cache, 256, 96, 256, 256);
    a = retro_vram_cache_alloc(&cache, 80, 10);

    retro_vram_cache_reset(&cache);
    b = retro_vram_cache_alloc(&cache, 80, 10);

    ASSERT(a != VRAM_CACHE_INVALID);
    ASSERT_EQ(b, (uint16_t)(0 * 256 + 96));
}

TEST(region_reserves_prefix_rows)
{
    retro_vram_cache_t cache;
    uint16_t a, b;

    retro_vram_cache_init_region(&cache, 256, 0, 80, 32, 256);
    a = retro_vram_cache_alloc(&cache, 76, 16);
    b = retro_vram_cache_alloc(&cache, 24, 32);

    ASSERT_EQ(a, (uint16_t)(32 * 256));
    ASSERT_EQ(b, (uint16_t)(48 * 256));
}

TEST(region_reset_restores_start_row)
{
    retro_vram_cache_t cache;
    uint16_t a, b;

    retro_vram_cache_init_region(&cache, 256, 0, 80, 32, 64);
    a = retro_vram_cache_alloc(&cache, 80, 16);
    retro_vram_cache_reset(&cache);
    b = retro_vram_cache_alloc(&cache, 80, 16);

    ASSERT_EQ(a, (uint16_t)(32 * 256));
    ASSERT_EQ(b, a);
}

TEST(alloc_zero_cols_fails)
{
    retro_vram_cache_t cache;
    uint16_t offset;

    init_cache(&cache, 256, 96, 256, 256);
    offset = retro_vram_cache_alloc(&cache, 0, 1);

    ASSERT_EQ(offset, (uint16_t)VRAM_CACHE_INVALID);
}

TEST(alloc_zero_rows_fails)
{
    retro_vram_cache_t cache;
    uint16_t offset;

    init_cache(&cache, 256, 96, 256, 256);
    offset = retro_vram_cache_alloc(&cache, 1, 0);

    ASSERT_EQ(offset, (uint16_t)VRAM_CACHE_INVALID);
}

TEST(alloc_exact_end_column)
{
    retro_vram_cache_t cache;
    uint16_t offset;

    init_cache(&cache, 256, 96, 256, 256);
    /* Width is exactly cache width (160 cols) */
    offset = retro_vram_cache_alloc(&cache, 160, 1);

    ASSERT_EQ(offset, (uint16_t)(0 * 256 + 96));
}

TEST(alloc_wrap_respects_row_height)
{
    retro_vram_cache_t cache;
    uint16_t a, b, c;

    init_cache(&cache, 256, 96, 256, 64);

    a = retro_vram_cache_alloc(&cache, 80, 12);
    b = retro_vram_cache_alloc(&cache, 80, 4);   /* Same shelf, row_height stays 12 */
    c = retro_vram_cache_alloc(&cache, 80, 8);   /* Wrap -> next shelf at row 12 */

    ASSERT_EQ(a, (uint16_t)(0 * 256 + 96));
    ASSERT_EQ(b, (uint16_t)(0 * 256 + 176));
    ASSERT_EQ(c, (uint16_t)(12 * 256 + 96));
}

TEST(alloc_fragmentation_like_fill)
{
    retro_vram_cache_t cache;
    uint16_t i, offset;

    /* max_rows=8, each 40x4 block, 4 fit per row -> 8 blocks = 2 full rows (rows 0-8) */
    init_cache(&cache, 256, 96, 256, 8);

    /* Fill rows with 40x4 blocks; each row fits 4 blocks (160 cols) */
    for (i = 0; i < 8; i++) {
        offset = retro_vram_cache_alloc(&cache, 40, 4);
        ASSERT(offset != VRAM_CACHE_INVALID);
    }

    /* Next allocation would need row 8+4 = 12 > max_rows=8 -> should fail */
    offset = retro_vram_cache_alloc(&cache, 40, 4);
    ASSERT_EQ(offset, (uint16_t)VRAM_CACHE_INVALID);
}

TEST(init_with_no_columns_fails_on_alloc)
{
    retro_vram_cache_t cache;
    uint16_t offset;

    init_cache(&cache, 256, 200, 200, 256);
    offset = retro_vram_cache_alloc(&cache, 1, 1);

    ASSERT_EQ(offset, (uint16_t)VRAM_CACHE_INVALID);
}

TEST(init_with_zero_rows_fails_on_alloc)
{
    retro_vram_cache_t cache;
    uint16_t offset;

    init_cache(&cache, 256, 96, 256, 0);
    offset = retro_vram_cache_alloc(&cache, 1, 1);

    ASSERT_EQ(offset, (uint16_t)VRAM_CACHE_INVALID);
}

TEST(custom_cache_width_512_bytes)
{
    retro_vram_cache_t cache;
    uint16_t offset;

    /* 512-byte cache width: start_col=512, end_col=1024 */
    init_cache(&cache, 1024, 512, 1024, 256);
    offset = retro_vram_cache_alloc(&cache, 64, 16);

    ASSERT_EQ(offset, (uint16_t)(0 * 1024 + 512));
}

TEST(custom_cache_width_wrap)
{
    retro_vram_cache_t cache;
    uint16_t a, b;

    /* 512-byte cache width, wrap on second alloc */
    /* Note: cols param is uint8_t, so use values < 256 */
    init_cache(&cache, 1024, 512, 1024, 256);
    a = retro_vram_cache_alloc(&cache, 200, 8);   /* First block */
    b = retro_vram_cache_alloc(&cache, 200, 8);   /* Still fits: 200+200=400 < 512 */

    ASSERT_EQ(a, (uint16_t)(0 * 1024 + 512));
    ASSERT_EQ(b, (uint16_t)(0 * 1024 + 712));     /* Same row, offset 512+200 */
}

TEST(pageflip_cache_region_allocs)
{
    retro_vram_cache_t cache;
    uint16_t offsets[18];
    uint16_t i;

    /* Pageflip layout: stride 256, cache cols 188-255 (68 cols) */
    init_cache(&cache, 256, 188, 256, 256);

    /* Allocate 17 blocks of 4x16; should fill row 0 */
    for (i = 0; i < 17; i++) {
        offsets[i] = retro_vram_cache_alloc(&cache, 4, 16);
        ASSERT(offsets[i] != VRAM_CACHE_INVALID);
        ASSERT_EQ(offsets[i], (uint16_t)(0 * 256 + 188 + i * 4));
    }

    /* Next allocation should wrap to next shelf at row 16 */
    offsets[17] = retro_vram_cache_alloc(&cache, 4, 16);
    ASSERT_EQ(offsets[17], (uint16_t)(16 * 256 + 188));
}

/*============================================================================
 * PACKED (LINEAR) ALLOCATOR TESTS
 *============================================================================*/

TEST(packed_basic_alloc)
{
    retro_vram_cache_packed_t cache;
    uint16_t a, b;

    init_packed(&cache, 0x8000, 0x9000);
    a = retro_vram_cache_packed_alloc(&cache, 64);
    b = retro_vram_cache_packed_alloc(&cache, 16);

    ASSERT_EQ(a, 0x8000);
    ASSERT_EQ(b, 0x8040);
}

TEST(packed_alloc_exact_end)
{
    retro_vram_cache_packed_t cache;
    uint16_t a, b;

    init_packed(&cache, 0x1000, 0x1100);
    a = retro_vram_cache_packed_alloc(&cache, 0x100);
    b = retro_vram_cache_packed_alloc(&cache, 1);

    ASSERT_EQ(a, 0x1000);
    ASSERT_EQ(b, (uint16_t)VRAM_CACHE_INVALID);
}

TEST(packed_zero_bytes_fails)
{
    retro_vram_cache_packed_t cache;
    uint16_t a;

    init_packed(&cache, 0x2000, 0x2100);
    a = retro_vram_cache_packed_alloc(&cache, 0);

    ASSERT_EQ(a, (uint16_t)VRAM_CACHE_INVALID);
}

TEST(packed_reset_works)
{
    retro_vram_cache_packed_t cache;
    uint16_t a, b;

    init_packed(&cache, 0x3000, 0x3200);
    a = retro_vram_cache_packed_alloc(&cache, 32);
    retro_vram_cache_packed_reset(&cache);
    b = retro_vram_cache_packed_alloc(&cache, 32);

    ASSERT(a != VRAM_CACHE_INVALID);
    ASSERT_EQ(b, 0x3000);
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("VRAM Cache Allocator Tests\n");
    printf("===========================\n");

    RUN_TEST(init_and_basic_alloc);
    RUN_TEST(alloc_sequential_same_row);
    RUN_TEST(alloc_wraps_to_next_row);
    RUN_TEST(alloc_updates_row_height);
    RUN_TEST(alloc_too_wide_fails);
    RUN_TEST(alloc_out_of_rows_fails);
    RUN_TEST(reset_clears_state);
    RUN_TEST(region_reserves_prefix_rows);
    RUN_TEST(region_reset_restores_start_row);
    RUN_TEST(alloc_zero_cols_fails);
    RUN_TEST(alloc_zero_rows_fails);
    RUN_TEST(alloc_exact_end_column);
    RUN_TEST(alloc_wrap_respects_row_height);
    RUN_TEST(alloc_fragmentation_like_fill);
    RUN_TEST(init_with_no_columns_fails_on_alloc);
    RUN_TEST(init_with_zero_rows_fails_on_alloc);
    RUN_TEST(custom_cache_width_512_bytes);
    RUN_TEST(custom_cache_width_wrap);
    RUN_TEST(pageflip_cache_region_allocs);
    RUN_TEST(packed_basic_alloc);
    RUN_TEST(packed_alloc_exact_end);
    RUN_TEST(packed_zero_bytes_fails);
    RUN_TEST(packed_reset_works);

    printf("\nTests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);

    return tests_failed ? 1 : 0;
}
