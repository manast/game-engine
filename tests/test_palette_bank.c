/*
 * test_palette_bank.c - Unit tests for palette bank allocator
 *
 * Compile and run (host):
 *   cc -o test_palette_bank tests/test_palette_bank.c engine/src/palette/palette.c \
 *      -Iengine/include -DHOST_BUILD && ./test_palette_bank
 *
 * Tests cover:
 *   - Basic allocation of all bank sizes (8, 16, 32, 64, 128)
 *   - Allocation at specific positions
 *   - Alignment constraints
 *   - Deallocation and reuse
 *   - Fragmentation handling
 *   - Edge cases (full palette, invalid sizes, etc.)
 */

#include <stdio.h>
#include <string.h>
#include "retro/palette.h"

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
        printf(" [FAIL]\n    Expected %d, got %d (line %d)\n", (int)(b), (int)(a), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

/* Helper: create a fresh palette state */
static void init_palette(retro_palette_t *pal)
{
    static uint8_t base[768];
    memset(base, 0, sizeof(base));
    retro_palette_init(pal, base);
}

/*============================================================================
 * BASIC ALLOCATION TESTS
 *============================================================================*/

TEST(init_all_free)
{
    retro_palette_t pal;
    init_palette(&pal);
    
    /* All 256 colors should be free initially */
    ASSERT_EQ(retro_palette_get_free_count(&pal), 256);
    ASSERT_EQ(pal.allocator.allocated, 0);
}

TEST(alloc_8_colors)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc(&pal, 8, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(bank.size, 8);
    ASSERT_EQ(bank.start_index % 8, 0);  /* Aligned to 8 */
    ASSERT_EQ(retro_palette_get_free_count(&pal), 248);
}

TEST(alloc_16_colors)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc(&pal, 16, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(bank.size, 16);
    ASSERT_EQ(bank.start_index % 16, 0);  /* Aligned to 16 */
    ASSERT_EQ(retro_palette_get_free_count(&pal), 240);
}

TEST(alloc_32_colors)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc(&pal, 32, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(bank.size, 32);
    ASSERT_EQ(bank.start_index % 32, 0);  /* Aligned to 32 */
    ASSERT_EQ(retro_palette_get_free_count(&pal), 224);
}

TEST(alloc_64_colors)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc(&pal, 64, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(bank.size, 64);
    ASSERT_EQ(bank.start_index % 64, 0);  /* Aligned to 64 */
    ASSERT_EQ(retro_palette_get_free_count(&pal), 192);
}

TEST(alloc_128_colors)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc(&pal, 128, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(bank.size, 128);
    ASSERT_EQ(bank.start_index % 128, 0);  /* Aligned to 128 */
    ASSERT_EQ(retro_palette_get_free_count(&pal), 128);
}

/*============================================================================
 * ALLOCATION AT SPECIFIC INDEX TESTS
 *============================================================================*/

TEST(alloc_at_index_0)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc_at(&pal, 0, 32, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(bank.start_index, 0);
    ASSERT_EQ(bank.size, 32);
}

TEST(alloc_at_index_128)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc_at(&pal, 128, 64, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(bank.start_index, 128);
    ASSERT_EQ(bank.size, 64);
}

TEST(alloc_at_last_valid_slot)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    /* Last 8-color slot is at index 248 */
    result = retro_palette_bank_alloc_at(&pal, 248, 8, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(bank.start_index, 248);
    ASSERT_EQ(bank.size, 8);
}

TEST(alloc_at_unaligned_fails)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    /* 16-color bank at index 8 is misaligned */
    result = retro_palette_bank_alloc_at(&pal, 8, 16, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_INVALID);
}

TEST(alloc_at_partial_overlap_fails)
{
    retro_palette_t pal;
    retro_palette_bank_t bank1, bank2;
    int8_t result;
    
    init_palette(&pal);
    
    /* Allocate 32 colors at 32 (covers indices 32-63) */
    result = retro_palette_bank_alloc_at(&pal, 32, 32, &bank1);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    /* Allocate 32 colors at 64 - no overlap, should succeed */
    result = retro_palette_bank_alloc_at(&pal, 64, 32, &bank2);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    /* Now try to allocate at 0 with size 64 - overlaps 32-63 */
    result = retro_palette_bank_alloc_at(&pal, 0, 64, &bank2);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_NO_SPACE);
}

TEST(alloc_at_overflow_fails)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    /* 32 colors starting at 240 would overflow (240+32=272 > 256) */
    result = retro_palette_bank_alloc_at(&pal, 240, 32, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_INVALID);
}

TEST(alloc_at_already_allocated_fails)
{
    retro_palette_t pal;
    retro_palette_bank_t bank1, bank2;
    int8_t result;
    
    init_palette(&pal);
    
    /* Allocate 32 colors at 0 */
    result = retro_palette_bank_alloc_at(&pal, 0, 32, &bank1);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    /* Try to allocate same region - exact overlap */
    result = retro_palette_bank_alloc_at(&pal, 0, 32, &bank2);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_NO_SPACE);
}

/*============================================================================
 * INVALID SIZE TESTS
 *============================================================================*/

TEST(alloc_invalid_size_7_fails)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc(&pal, 7, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_INVALID);
}

TEST(alloc_invalid_size_24_fails)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc(&pal, 24, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_INVALID);
}

TEST(alloc_invalid_size_0_fails)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc(&pal, 0, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_INVALID);
}

TEST(alloc_invalid_size_255_fails)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    
    init_palette(&pal);
    
    result = retro_palette_bank_alloc(&pal, 255, &bank);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_INVALID);
}

/*============================================================================
 * DEALLOCATION TESTS
 *============================================================================*/

TEST(free_single_bank)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    
    init_palette(&pal);
    
    retro_palette_bank_alloc(&pal, 32, &bank);
    ASSERT_EQ(retro_palette_get_free_count(&pal), 224);
    
    retro_palette_bank_free(&pal, &bank);
    ASSERT_EQ(retro_palette_get_free_count(&pal), 256);
}

TEST(free_and_realloc)
{
    retro_palette_t pal;
    retro_palette_bank_t bank1, bank2;
    int8_t result;
    
    init_palette(&pal);
    
    /* Allocate, free, reallocate */
    retro_palette_bank_alloc(&pal, 16, &bank1);
    retro_palette_bank_free(&pal, &bank1);
    
    result = retro_palette_bank_alloc(&pal, 16, &bank2);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    /* Should get the same slot back (first-fit) */
    ASSERT_EQ(bank2.start_index, bank1.start_index);
}

TEST(free_middle_bank)
{
    retro_palette_t pal;
    retro_palette_bank_t bank1, bank2, bank3;
    
    init_palette(&pal);
    
    /* Allocate three 32-color banks */
    retro_palette_bank_alloc(&pal, 32, &bank1);
    retro_palette_bank_alloc(&pal, 32, &bank2);
    retro_palette_bank_alloc(&pal, 32, &bank3);
    
    ASSERT_EQ(retro_palette_get_free_count(&pal), 160);
    
    /* Free the middle one */
    retro_palette_bank_free(&pal, &bank2);
    ASSERT_EQ(retro_palette_get_free_count(&pal), 192);
    
    /* First and third should still be allocated */
    ASSERT(retro_palette_is_allocated(&pal, bank1.start_index));
    ASSERT(retro_palette_is_allocated(&pal, bank3.start_index));
    ASSERT(!retro_palette_is_allocated(&pal, bank2.start_index));
}

TEST(free_adjacent_banks_coalesces)
{
    retro_palette_t pal;
    retro_palette_bank_t bank1, bank2, large_bank;
    int8_t result;
    
    init_palette(&pal);
    
    /* Allocate two adjacent 32-color banks at 0 and 32 */
    result = retro_palette_bank_alloc_at(&pal, 0, 32, &bank1);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    result = retro_palette_bank_alloc_at(&pal, 32, 32, &bank2);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    /* 64-color allocation should fail (need contiguous 64) */
    result = retro_palette_bank_alloc_at(&pal, 0, 64, &large_bank);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_NO_SPACE);
    
    /* Free both adjacent banks */
    retro_palette_bank_free(&pal, &bank1);
    retro_palette_bank_free(&pal, &bank2);
    
    /* Now 64-color allocation at 0 should succeed (auto-coalesced) */
    result = retro_palette_bank_alloc_at(&pal, 0, 64, &large_bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(large_bank.start_index, 0);
    ASSERT_EQ(large_bank.size, 64);
}

TEST(free_four_adjacent_banks_allows_128)
{
    retro_palette_t pal;
    retro_palette_bank_t banks[4];
    retro_palette_bank_t blocker;  /* Blocks the other 128 colors */
    retro_palette_bank_t large_bank;
    int8_t result;
    int i;
    
    init_palette(&pal);
    
    /* Block 128-255 so only 0-127 is available */
    result = retro_palette_bank_alloc_at(&pal, 128, 128, &blocker);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    /* Allocate four adjacent 32-color banks (0, 32, 64, 96) */
    for (i = 0; i < 4; i++) {
        result = retro_palette_bank_alloc_at(&pal, i * 32, 32, &banks[i]);
        ASSERT_EQ(result, RETRO_PALETTE_OK);
    }
    
    /* 128-color allocation should fail (0-127 fragmented, 128-255 blocked) */
    result = retro_palette_bank_alloc(&pal, 128, &large_bank);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_NO_SPACE);
    
    /* Free all four banks */
    for (i = 0; i < 4; i++) {
        retro_palette_bank_free(&pal, &banks[i]);
    }
    
    /* Now 128-color allocation should succeed at 0 (auto-coalesced) */
    result = retro_palette_bank_alloc(&pal, 128, &large_bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(large_bank.start_index, 0);  /* Should get first aligned slot */
}

TEST(free_non_adjacent_does_not_coalesce)
{
    retro_palette_t pal;
    retro_palette_bank_t bank0, bank64, bank32, large_bank;
    retro_palette_bank_t blocker96, blocker128;  /* Blocks 96-255 */
    int8_t result;
    
    init_palette(&pal);
    
    /* Block 96-255 so we only have 0-95 to work with */
    result = retro_palette_bank_alloc_at(&pal, 96, 32, &blocker96);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    result = retro_palette_bank_alloc_at(&pal, 128, 128, &blocker128);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    /* Allocate banks at 0, 32, and 64 */
    retro_palette_bank_alloc_at(&pal, 0, 32, &bank0);
    retro_palette_bank_alloc_at(&pal, 32, 32, &bank32);
    retro_palette_bank_alloc_at(&pal, 64, 32, &bank64);
    
    /* Free banks at 0 and 64, but NOT 32 */
    retro_palette_bank_free(&pal, &bank0);
    retro_palette_bank_free(&pal, &bank64);
    
    /* 64-color allocation should fail - gaps at 0-31 and 64-95 are not adjacent */
    result = retro_palette_bank_alloc(&pal, 64, &large_bank);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_NO_SPACE);
    
    /* Now free bank32 to create contiguous space 0-95 */
    retro_palette_bank_free(&pal, &bank32);
    
    /* Now 64-color should succeed at index 0 */
    result = retro_palette_bank_alloc(&pal, 64, &large_bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(large_bank.start_index, 0);
}

TEST(free_order_independent)
{
    retro_palette_t pal;
    retro_palette_bank_t bank0, bank32, large_bank;
    int8_t result;
    
    init_palette(&pal);
    
    /* Allocate two adjacent banks */
    retro_palette_bank_alloc_at(&pal, 0, 32, &bank0);
    retro_palette_bank_alloc_at(&pal, 32, 32, &bank32);
    
    /* Free in reverse order (32 first, then 0) */
    retro_palette_bank_free(&pal, &bank32);
    retro_palette_bank_free(&pal, &bank0);
    
    /* Should still coalesce */
    result = retro_palette_bank_alloc_at(&pal, 0, 64, &large_bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
}

/*============================================================================
 * FRAGMENTATION TESTS
 *============================================================================*/

TEST(fragmented_alloc_finds_space)
{
    retro_palette_t pal;
    retro_palette_bank_t banks[8];
    retro_palette_bank_t new_bank;
    int8_t result;
    int i;
    
    init_palette(&pal);
    
    /* Fill with 32-color banks (8 banks = 256 colors) */
    for (i = 0; i < 8; i++) {
        result = retro_palette_bank_alloc(&pal, 32, &banks[i]);
        ASSERT_EQ(result, RETRO_PALETTE_OK);
    }
    ASSERT_EQ(retro_palette_get_free_count(&pal), 0);
    
    /* Free alternate banks (creates fragmentation) */
    retro_palette_bank_free(&pal, &banks[1]);
    retro_palette_bank_free(&pal, &banks[3]);
    retro_palette_bank_free(&pal, &banks[5]);
    retro_palette_bank_free(&pal, &banks[7]);
    ASSERT_EQ(retro_palette_get_free_count(&pal), 128);
    
    /* Should be able to allocate a 32-color bank in the gaps */
    result = retro_palette_bank_alloc(&pal, 32, &new_bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(new_bank.start_index, banks[1].start_index);  /* First gap */
}

TEST(fragmented_larger_bank_fails)
{
    retro_palette_t pal;
    retro_palette_bank_t banks[4];
    retro_palette_bank_t new_bank;
    int8_t result;
    int i;
    
    init_palette(&pal);
    
    /* Fill with 64-color banks */
    for (i = 0; i < 4; i++) {
        result = retro_palette_bank_alloc(&pal, 64, &banks[i]);
        ASSERT_EQ(result, RETRO_PALETTE_OK);
    }
    
    /* Free alternate banks - creates two 64-color gaps */
    retro_palette_bank_free(&pal, &banks[1]);
    retro_palette_bank_free(&pal, &banks[3]);
    ASSERT_EQ(retro_palette_get_free_count(&pal), 128);
    
    /* Try to allocate 128 colors - should fail (gaps are non-contiguous) */
    result = retro_palette_bank_alloc(&pal, 128, &new_bank);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_NO_SPACE);
}

TEST(smaller_bank_fits_in_larger_gap)
{
    retro_palette_t pal;
    retro_palette_bank_t bank64, bank8;
    int8_t result;
    
    init_palette(&pal);
    
    /* Allocate 64-color bank at 0, then free it */
    retro_palette_bank_alloc_at(&pal, 0, 64, &bank64);
    retro_palette_bank_free(&pal, &bank64);
    
    /* 8-color bank should fit in the 64-color gap */
    result = retro_palette_bank_alloc(&pal, 8, &bank8);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(bank8.start_index, 0);
}

/*============================================================================
 * EXHAUSTION TESTS
 *============================================================================*/

TEST(exhaust_with_8_color_banks)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    int count = 0;
    
    init_palette(&pal);
    
    /* Allocate until exhausted */
    while ((result = retro_palette_bank_alloc(&pal, 8, &bank)) == RETRO_PALETTE_OK) {
        count++;
    }
    
    ASSERT_EQ(count, 32);  /* 256 / 8 = 32 banks */
    ASSERT_EQ(result, RETRO_PALETTE_ERR_NO_SPACE);
    ASSERT_EQ(retro_palette_get_free_count(&pal), 0);
}

TEST(exhaust_with_128_color_banks)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    int8_t result;
    int count = 0;
    
    init_palette(&pal);
    
    while ((result = retro_palette_bank_alloc(&pal, 128, &bank)) == RETRO_PALETTE_OK) {
        count++;
    }
    
    ASSERT_EQ(count, 2);  /* 256 / 128 = 2 banks */
    ASSERT_EQ(result, RETRO_PALETTE_ERR_NO_SPACE);
    ASSERT_EQ(retro_palette_get_free_count(&pal), 0);
}

TEST(alloc_when_full_fails)
{
    retro_palette_t pal;
    retro_palette_bank_t bank1, bank2, bank3;
    int8_t result;
    
    init_palette(&pal);
    
    /* Fill the palette */
    retro_palette_bank_alloc(&pal, 128, &bank1);
    retro_palette_bank_alloc(&pal, 128, &bank2);
    ASSERT_EQ(retro_palette_get_free_count(&pal), 0);
    
    /* Any allocation should fail */
    result = retro_palette_bank_alloc(&pal, 8, &bank3);
    ASSERT_EQ(result, RETRO_PALETTE_ERR_NO_SPACE);
}

/*============================================================================
 * IS_ALLOCATED TESTS
 *============================================================================*/

TEST(is_allocated_returns_true_for_allocated)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    
    init_palette(&pal);
    
    retro_palette_bank_alloc_at(&pal, 32, 16, &bank);
    
    /* All colors in the bank should be allocated */
    ASSERT(retro_palette_is_allocated(&pal, 32));
    ASSERT(retro_palette_is_allocated(&pal, 40));
    ASSERT(retro_palette_is_allocated(&pal, 47));
}

TEST(is_allocated_returns_false_for_free)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    
    init_palette(&pal);
    
    retro_palette_bank_alloc_at(&pal, 32, 16, &bank);
    
    /* Colors outside the bank should be free */
    ASSERT(!retro_palette_is_allocated(&pal, 0));
    ASSERT(!retro_palette_is_allocated(&pal, 31));
    ASSERT(!retro_palette_is_allocated(&pal, 48));
    ASSERT(!retro_palette_is_allocated(&pal, 255));
}

/*============================================================================
 * RESET TESTS
 *============================================================================*/

TEST(reset_frees_all_colors)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    
    init_palette(&pal);
    
    /* Allocate some banks */
    retro_palette_bank_alloc(&pal, 64, &bank);
    retro_palette_bank_alloc(&pal, 32, &bank);
    retro_palette_bank_alloc(&pal, 16, &bank);
    
    ASSERT(retro_palette_get_free_count(&pal) < 256);
    
    /* Reset should free everything */
    retro_palette_bank_reset(&pal);
    
    ASSERT_EQ(retro_palette_get_free_count(&pal), 256);
    ASSERT_EQ(pal.allocator.allocated, 0);
}

/*============================================================================
 * ALIGNMENT TESTS
 *============================================================================*/

TEST(sequential_allocs_respect_alignment)
{
    retro_palette_t pal;
    retro_palette_bank_t b8, b16, b32, b64;
    
    init_palette(&pal);
    
    /* Allocate in order from smallest to largest alignment requirement */
    retro_palette_bank_alloc(&pal, 8, &b8);
    retro_palette_bank_alloc(&pal, 16, &b16);
    retro_palette_bank_alloc(&pal, 32, &b32);
    retro_palette_bank_alloc(&pal, 64, &b64);
    
    /* All should be properly aligned */
    ASSERT_EQ(b8.start_index % 8, 0);
    ASSERT_EQ(b16.start_index % 16, 0);
    ASSERT_EQ(b32.start_index % 32, 0);
    ASSERT_EQ(b64.start_index % 64, 0);
}

TEST(large_then_small_fills_gaps)
{
    retro_palette_t pal;
    retro_palette_bank_t b64_1, b64_2, b8;
    int8_t result;
    
    init_palette(&pal);
    
    /* Allocate at 0 and 128, leaving 64-127 and 192-255 free */
    retro_palette_bank_alloc_at(&pal, 0, 64, &b64_1);
    retro_palette_bank_alloc_at(&pal, 128, 64, &b64_2);
    
    /* 8-color bank should fit in the gap at 64 */
    result = retro_palette_bank_alloc(&pal, 8, &b8);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    ASSERT_EQ(b8.start_index, 64);
}

/*============================================================================
 * COMPLEX SCENARIO TESTS
 *============================================================================*/

TEST(realistic_game_palette_layout)
{
    retro_palette_t pal;
    retro_palette_bank_t bg_bank, player_bank, enemies_bank, fx_bank, ui_bank;
    int8_t result;
    
    init_palette(&pal);
    
    /* Typical game palette layout:
     * 0-127:   Background tiles (128 colors)
     * 128-191: Player + items (64 colors)
     * 192-223: Enemies (32 colors)
     * 224-239: Effects (16 colors)
     * 240-255: UI (16 colors)
     */
    
    result = retro_palette_bank_alloc_at(&pal, 0, 128, &bg_bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    result = retro_palette_bank_alloc_at(&pal, 128, 64, &player_bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    result = retro_palette_bank_alloc_at(&pal, 192, 32, &enemies_bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    result = retro_palette_bank_alloc_at(&pal, 224, 16, &fx_bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    result = retro_palette_bank_alloc_at(&pal, 240, 16, &ui_bank);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    /* All colors should be allocated now */
    ASSERT_EQ(retro_palette_get_free_count(&pal), 0);
    
    /* Verify bank positions */
    ASSERT_EQ(bg_bank.start_index, 0);
    ASSERT_EQ(player_bank.start_index, 128);
    ASSERT_EQ(enemies_bank.start_index, 192);
    ASSERT_EQ(fx_bank.start_index, 224);
    ASSERT_EQ(ui_bank.start_index, 240);
}

TEST(level_transition_swap)
{
    retro_palette_t pal;
    retro_palette_bank_t bg_bank, level1_fx, level2_fx;
    int8_t result;
    
    init_palette(&pal);
    
    /* Level 1: allocate background + level-specific effects */
    retro_palette_bank_alloc_at(&pal, 0, 128, &bg_bank);
    result = retro_palette_bank_alloc(&pal, 32, &level1_fx);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    /* Level transition: free level-specific palette, keep background */
    retro_palette_bank_free(&pal, &level1_fx);
    
    /* Level 2: allocate new effects in freed space */
    result = retro_palette_bank_alloc(&pal, 32, &level2_fx);
    ASSERT_EQ(result, RETRO_PALETTE_OK);
    
    /* Background should remain at 0 */
    ASSERT(retro_palette_is_allocated(&pal, 0));
    ASSERT(retro_palette_is_allocated(&pal, 127));
}

TEST(sprite_pool_allocation)
{
    retro_palette_t pal;
    retro_palette_bank_t sprite_banks[8];
    int8_t result;
    int i;
    
    init_palette(&pal);
    
    /* Reserve first 128 for background */
    {
        retro_palette_bank_t bg;
        retro_palette_bank_alloc_at(&pal, 0, 128, &bg);
    }
    
    /* Allocate 8 sprite palettes of 16 colors each */
    for (i = 0; i < 8; i++) {
        result = retro_palette_bank_alloc(&pal, 16, &sprite_banks[i]);
        ASSERT_EQ(result, RETRO_PALETTE_OK);
        ASSERT_EQ(sprite_banks[i].size, 16);
    }
    
    /* Free every other sprite palette */
    for (i = 0; i < 8; i += 2) {
        retro_palette_bank_free(&pal, &sprite_banks[i]);
    }
    
    /* Should have 64 free (4 × 16) */
    ASSERT_EQ(retro_palette_get_free_count(&pal), 64);
    
    /* Can allocate new 16-color banks in the gaps */
    for (i = 0; i < 4; i++) {
        result = retro_palette_bank_alloc(&pal, 16, &sprite_banks[i * 2]);
        ASSERT_EQ(result, RETRO_PALETTE_OK);
    }
}

/*============================================================================
 * BITMAP EDGE CASE TESTS
 *============================================================================*/

TEST(bitmap_bit_boundaries)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    
    init_palette(&pal);
    
    /* Allocate at bit boundaries in the 32-bit bitmap */
    retro_palette_bank_alloc_at(&pal, 0, 8, &bank);    /* Bit 0 */
    retro_palette_bank_alloc_at(&pal, 248, 8, &bank);  /* Bit 31 */
    
    /* Check bitmap state */
    ASSERT(pal.allocator.allocated & 0x00000001);  /* Bit 0 set */
    ASSERT(pal.allocator.allocated & 0x80000000);  /* Bit 31 set */
}

TEST(full_bitmap)
{
    retro_palette_t pal;
    retro_palette_bank_t bank;
    
    init_palette(&pal);
    
    /* Fill entire palette with one 128-color bank twice */
    retro_palette_bank_alloc_at(&pal, 0, 128, &bank);
    retro_palette_bank_alloc_at(&pal, 128, 128, &bank);
    
    /* All 32 bits should be set */
    ASSERT_EQ(pal.allocator.allocated, 0xFFFFFFFF);
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("Palette Bank Allocator Tests\n");
    printf("============================\n\n");
    
    printf("Basic Allocation:\n");
    RUN_TEST(init_all_free);
    RUN_TEST(alloc_8_colors);
    RUN_TEST(alloc_16_colors);
    RUN_TEST(alloc_32_colors);
    RUN_TEST(alloc_64_colors);
    RUN_TEST(alloc_128_colors);
    
    printf("\nAllocation at Specific Index:\n");
    RUN_TEST(alloc_at_index_0);
    RUN_TEST(alloc_at_index_128);
    RUN_TEST(alloc_at_last_valid_slot);
    RUN_TEST(alloc_at_unaligned_fails);
    RUN_TEST(alloc_at_partial_overlap_fails);
    RUN_TEST(alloc_at_overflow_fails);
    RUN_TEST(alloc_at_already_allocated_fails);
    
    printf("\nInvalid Size Handling:\n");
    RUN_TEST(alloc_invalid_size_7_fails);
    RUN_TEST(alloc_invalid_size_24_fails);
    RUN_TEST(alloc_invalid_size_0_fails);
    RUN_TEST(alloc_invalid_size_255_fails);
    
    printf("\nDeallocation:\n");
    RUN_TEST(free_single_bank);
    RUN_TEST(free_and_realloc);
    RUN_TEST(free_middle_bank);
    
    printf("\nCoalescing (Auto-Defragmentation):\n");
    RUN_TEST(free_adjacent_banks_coalesces);
    RUN_TEST(free_four_adjacent_banks_allows_128);
    RUN_TEST(free_non_adjacent_does_not_coalesce);
    RUN_TEST(free_order_independent);
    
    printf("\nFragmentation Handling:\n");
    RUN_TEST(fragmented_alloc_finds_space);
    RUN_TEST(fragmented_larger_bank_fails);
    RUN_TEST(smaller_bank_fits_in_larger_gap);
    
    printf("\nExhaustion:\n");
    RUN_TEST(exhaust_with_8_color_banks);
    RUN_TEST(exhaust_with_128_color_banks);
    RUN_TEST(alloc_when_full_fails);
    
    printf("\nIs-Allocated Queries:\n");
    RUN_TEST(is_allocated_returns_true_for_allocated);
    RUN_TEST(is_allocated_returns_false_for_free);
    
    printf("\nReset:\n");
    RUN_TEST(reset_frees_all_colors);
    
    printf("\nAlignment:\n");
    RUN_TEST(sequential_allocs_respect_alignment);
    RUN_TEST(large_then_small_fills_gaps);
    
    printf("\nComplex Scenarios:\n");
    RUN_TEST(realistic_game_palette_layout);
    RUN_TEST(level_transition_swap);
    RUN_TEST(sprite_pool_allocation);
    
    printf("\nBitmap Edge Cases:\n");
    RUN_TEST(bitmap_bit_boundaries);
    RUN_TEST(full_bitmap);
    
    printf("\n============================\n");
    printf("Tests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);
    
    return tests_failed > 0 ? 1 : 0;
}
