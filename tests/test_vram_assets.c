/*
 * test_vram_assets.c - Unit tests for VRAM asset management system
 *
 * Compile and run (host):
 *   cc -o test_vram_assets tests/test_vram_assets.c engine/src/vram/vram_assets.c \
 *      -Iengine/include -DTEST_HOST && ./test_vram_assets
 *
 * Tests cover:
 *   - Size calculations for tiles, sprites, mirrored sprites
 *   - Mask size calculations
 *   - Sheet loading/unloading
 *   - Asset offset calculations
 *   - Mirrored sprite offset calculations
 *   - Scratch allocation
 *   - Reference counting
 *   - Level integration
 */

#include <stdio.h>
#include <string.h>
#include "retro/vram_assets.h"

/* Test infrastructure - provide stubs for DOS functions when testing on host */
#ifdef TEST_HOST
void outp(unsigned port, unsigned value) { (void)port; (void)value; }
unsigned inp(unsigned port) { (void)port; return 0; }
#endif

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

#define ASSERT_NE(a, b) do { \
    if ((a) == (b)) { \
        printf(" [FAIL]\n    Expected not %d (line %d)\n", (int)(b), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

/*============================================================================
 * SIZE CALCULATION TESTS - PACKED MODE
 *============================================================================*/

TEST(tile_bytes_packed_4x4)
{
    /* 4×4 tile = 16 pixels = 16 bytes */
    ASSERT_EQ(retro_vram_tile_bytes(VRAM_SIZE_4x4, VRAM_MODE_PACKED), 16);
}

TEST(tile_bytes_packed_8x8)
{
    /* 8×8 tile = 64 pixels = 64 bytes */
    ASSERT_EQ(retro_vram_tile_bytes(VRAM_SIZE_8x8, VRAM_MODE_PACKED), 64);
}

TEST(tile_bytes_packed_16x16)
{
    /* 16×16 tile = 256 pixels = 256 bytes */
    ASSERT_EQ(retro_vram_tile_bytes(VRAM_SIZE_16x16, VRAM_MODE_PACKED), 256);
}

TEST(sprite_bytes_packed_4x4)
{
    /* 4×4 sprite = 16 pixels + 2 mask bytes = 18 bytes */
    ASSERT_EQ(retro_vram_sprite_bytes(VRAM_SIZE_4x4, VRAM_MODE_PACKED), 18);
}

TEST(sprite_bytes_packed_8x8)
{
    /* 8×8 sprite = 64 pixels + 8 mask bytes = 72 bytes */
    ASSERT_EQ(retro_vram_sprite_bytes(VRAM_SIZE_8x8, VRAM_MODE_PACKED), 72);
}

TEST(sprite_bytes_packed_16x16)
{
    /* 16×16 sprite = 256 pixels + 32 mask bytes = 288 bytes */
    ASSERT_EQ(retro_vram_sprite_bytes(VRAM_SIZE_16x16, VRAM_MODE_PACKED), 288);
}

TEST(sprite_mirror_bytes_packed_4x4)
{
    /* 4×4 mirrored = 16 pixels + 2 masks × 2 = 20 bytes */
    ASSERT_EQ(retro_vram_sprite_mirror_bytes(VRAM_SIZE_4x4, VRAM_MODE_PACKED), 20);
}

TEST(sprite_mirror_bytes_packed_8x8)
{
    /* 8×8 mirrored = 64 pixels + 8 masks × 2 = 80 bytes */
    ASSERT_EQ(retro_vram_sprite_mirror_bytes(VRAM_SIZE_8x8, VRAM_MODE_PACKED), 80);
}

TEST(sprite_mirror_bytes_packed_16x16)
{
    /* 16×16 mirrored = 256 pixels + 32 masks × 2 = 320 bytes */
    ASSERT_EQ(retro_vram_sprite_mirror_bytes(VRAM_SIZE_16x16, VRAM_MODE_PACKED), 320);
}

TEST(scratch_bytes_packed_16x16)
{
    /* 16×16 scratch = 256 pixels / 4 planes = 64 bytes */
    ASSERT_EQ(retro_vram_scratch_bytes(VRAM_SIZE_16x16, VRAM_MODE_PACKED), 64);
}

/*============================================================================
 * SIZE CALCULATION TESTS - STRIDED MODE
 *============================================================================*/

TEST(tile_bytes_strided_16x16)
{
    /* 16×16 tile in strided mode = 4 VRAM columns */
    ASSERT_EQ(retro_vram_tile_bytes(VRAM_SIZE_16x16, VRAM_MODE_STRIDED), 4);
}

TEST(sprite_bytes_strided_16x16)
{
    /* 16×16 sprite in strided mode = 4 columns × 5 bytes (mask + 4 pixel planes) = 20 */
    ASSERT_EQ(retro_vram_sprite_bytes(VRAM_SIZE_16x16, VRAM_MODE_STRIDED), 20);
}

TEST(sprite_mirror_bytes_strided_16x16)
{
    /* 16×16 mirrored in strided mode = 24 bytes (20 normal + 4 reversed mask)
     * The reversed mask is needed because mask bits within each byte must
     * be flipped for correct transparency when rendering horizontally mirrored */
    ASSERT_EQ(retro_vram_sprite_mirror_bytes(VRAM_SIZE_16x16, VRAM_MODE_STRIDED), 24);
}

/*============================================================================
 * MASK SIZE TESTS
 *============================================================================*/

TEST(mask_bytes_4x4)
{
    /* 4×4 = 16 pixels = 16 bits = 2 bytes */
    ASSERT_EQ(retro_vram_mask_bytes(VRAM_SIZE_4x4), 2);
}

TEST(mask_bytes_8x8)
{
    /* 8×8 = 64 pixels = 64 bits = 8 bytes */
    ASSERT_EQ(retro_vram_mask_bytes(VRAM_SIZE_8x8), 8);
}

TEST(mask_bytes_16x16)
{
    /* 16×16 = 256 pixels = 256 bits = 32 bytes */
    ASSERT_EQ(retro_vram_mask_bytes(VRAM_SIZE_16x16), 32);
}

/*============================================================================
 * OVERHEAD VERIFICATION TESTS
 *============================================================================*/

TEST(sprite_overhead_is_12_percent)
{
    /* Sprite overhead should be ~12.5% (mask adds 32 bytes to 256) */
    uint16_t tile = retro_vram_tile_bytes(VRAM_SIZE_16x16, VRAM_MODE_PACKED);
    uint16_t sprite = retro_vram_sprite_bytes(VRAM_SIZE_16x16, VRAM_MODE_PACKED);
    uint16_t overhead = sprite - tile;

    ASSERT_EQ(tile, 256);
    ASSERT_EQ(sprite, 288);
    ASSERT_EQ(overhead, 32);  /* 32/256 = 12.5% */
}

TEST(mirrored_overhead_is_25_percent)
{
    /* Mirrored overhead should be ~25% (2 masks add 64 bytes to 256) */
    uint16_t tile = retro_vram_tile_bytes(VRAM_SIZE_16x16, VRAM_MODE_PACKED);
    uint16_t mirrored = retro_vram_sprite_mirror_bytes(VRAM_SIZE_16x16, VRAM_MODE_PACKED);
    uint16_t overhead = mirrored - tile;

    ASSERT_EQ(tile, 256);
    ASSERT_EQ(mirrored, 320);
    ASSERT_EQ(overhead, 64);  /* 64/256 = 25% */
}

TEST(mirrored_adds_one_mask_to_sprite)
{
    /* Mirrored sprite = sprite + one additional mask */
    uint16_t sprite = retro_vram_sprite_bytes(VRAM_SIZE_16x16, VRAM_MODE_PACKED);
    uint16_t mirrored = retro_vram_sprite_mirror_bytes(VRAM_SIZE_16x16, VRAM_MODE_PACKED);
    uint16_t mask = retro_vram_mask_bytes(VRAM_SIZE_16x16);

    ASSERT_EQ(mirrored - sprite, mask);  /* 320 - 288 = 32 */
}

/*============================================================================
 * INITIALIZATION TESTS
 *============================================================================*/

TEST(init_sets_defaults)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 96, 256);

    ASSERT_EQ(assets.mode, VRAM_MODE_STRIDED);
    ASSERT_EQ(assets.stride, 256);
    ASSERT_EQ(assets.cache_start, 96);
    ASSERT_EQ(assets.cache_end, 256);
    ASSERT_EQ(assets.sheet_count, 0);
    ASSERT_EQ(assets.frame_counter, 0);
}

TEST(init_creates_default_regions)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 96, 256);

    /* Default split: 40% tiles, 40% sprites, 20% scratch */
    /* Total: 160 columns (96 to 256) */
    /* Tiles: 64 cols, Sprites: 64 cols, Scratch: 32 cols */
    ASSERT(assets.tile_base >= 96);
    ASSERT(assets.sprite_base > assets.tile_base);
    ASSERT(assets.scratch.base > assets.sprite_base);
}

TEST(configure_regions_custom)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 96, 256);
    retro_vram_assets_configure_regions(&assets, 48, 80, 32);

    ASSERT_EQ(assets.tile_base, 96);
    ASSERT_EQ(assets.tile_end, 96 + 48);
    ASSERT_EQ(assets.sprite_base, 96 + 48);
    ASSERT_EQ(assets.sprite_end, 96 + 48 + 80);
    ASSERT_EQ(assets.scratch.base, 96 + 48 + 80);
}

/*============================================================================
 * SHEET LOADING TESTS
 *============================================================================*/

/* Dummy tile data for testing */
static const uint8_t test_tile_data[256 * 4] = {0};  /* 4 tiles */
static const uint8_t test_sprite_data[288 * 2] = {0};  /* 2 sprites */
static const uint8_t test_mirror_data[320 * 2] = {0};  /* 2 mirrored sprites */

static const vram_sheet_def_t test_tilesheet =
    VRAM_TILESHEET("test_tiles", VRAM_SIZE_16x16, 4, test_tile_data);

static const vram_sheet_def_t test_spritesheet =
    VRAM_SPRITESHEET("test_sprites", VRAM_SIZE_16x16, 2, test_sprite_data, 0);

static const vram_sheet_def_t test_mirrorsheet =
    VRAM_SPRITESHEET_MIRROR("test_mirror", VRAM_SIZE_16x16, 2, test_mirror_data, 0);

TEST(load_tilesheet_returns_base)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    int16_t base = retro_vram_assets_load_sheet(&assets, &test_tilesheet);

    ASSERT(base >= 0);
    ASSERT_EQ(assets.sheet_count, 1);
}

TEST(load_spritesheet_returns_base)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    int16_t base = retro_vram_assets_load_sheet(&assets, &test_spritesheet);

    ASSERT(base >= 0);
}

TEST(load_mirrorsheet_returns_base)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    int16_t base = retro_vram_assets_load_sheet(&assets, &test_mirrorsheet);

    ASSERT(base >= 0);
}

TEST(is_loaded_after_load)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    ASSERT_EQ(retro_vram_assets_is_loaded(&assets, &test_tilesheet), 0);

    retro_vram_assets_load_sheet(&assets, &test_tilesheet);

    ASSERT_EQ(retro_vram_assets_is_loaded(&assets, &test_tilesheet), 1);
}

TEST(double_load_increments_refcount)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    int16_t base1 = retro_vram_assets_load_sheet(&assets, &test_tilesheet);
    int16_t base2 = retro_vram_assets_load_sheet(&assets, &test_tilesheet);

    /* Same base address returned */
    ASSERT_EQ(base1, base2);
    /* Only one sheet slot used */
    ASSERT_EQ(assets.sheet_count, 1);
}

/*============================================================================
 * ASSET OFFSET TESTS
 *============================================================================*/

TEST(get_offset_for_tile)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    int16_t base = retro_vram_assets_load_sheet(&assets, &test_tilesheet);

    /* Tile 0 should be at base */
    uint16_t offset0 = retro_vram_assets_get_offset(&assets, &test_tilesheet, 0);
    ASSERT_EQ(offset0, (uint16_t)base);

    /* Tile 1 should be at base + 256 */
    uint16_t offset1 = retro_vram_assets_get_offset(&assets, &test_tilesheet, 1);
    ASSERT_EQ(offset1, (uint16_t)base + 256);

    /* Tile 2 should be at base + 512 */
    uint16_t offset2 = retro_vram_assets_get_offset(&assets, &test_tilesheet, 2);
    ASSERT_EQ(offset2, (uint16_t)base + 512);
}

TEST(get_offset_for_sprite)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    int16_t base = retro_vram_assets_load_sheet(&assets, &test_spritesheet);

    /* Sprite 0 at base */
    uint16_t offset0 = retro_vram_assets_get_offset(&assets, &test_spritesheet, 0);
    ASSERT_EQ(offset0, (uint16_t)base);

    /* Sprite 1 at base + 288 (pixels + mask) */
    uint16_t offset1 = retro_vram_assets_get_offset(&assets, &test_spritesheet, 1);
    ASSERT_EQ(offset1, (uint16_t)base + 288);
}

TEST(get_offset_for_mirrored_sprite)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    int16_t base = retro_vram_assets_load_sheet(&assets, &test_mirrorsheet);

    /* Sprite 0 at base */
    uint16_t offset0 = retro_vram_assets_get_offset(&assets, &test_mirrorsheet, 0);
    ASSERT_EQ(offset0, (uint16_t)base);

    /* Sprite 1 at base + 320 (pixels + 2 masks) */
    uint16_t offset1 = retro_vram_assets_get_offset(&assets, &test_mirrorsheet, 1);
    ASSERT_EQ(offset1, (uint16_t)base + 320);
}

TEST(get_offset_not_loaded_returns_invalid)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    /* Not loaded */
    uint16_t offset = retro_vram_assets_get_offset(&assets, &test_tilesheet, 0);
    ASSERT_EQ(offset, 0xFFFF);
}

/*============================================================================
 * MIRRORED OFFSET TESTS
 *============================================================================*/

TEST(get_mirror_offset_normal_sprite_returns_invalid)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);
    retro_vram_assets_load_sheet(&assets, &test_spritesheet);

    /* Normal sprite sheet has no mirror offset */
    uint16_t offset = retro_vram_assets_get_mirror_offset(&assets, &test_spritesheet, 0);
    ASSERT_EQ(offset, 0xFFFF);
}

TEST(get_mirror_offset_returns_flipped_mask_location)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    int16_t base = retro_vram_assets_load_sheet(&assets, &test_mirrorsheet);

    uint16_t normal = retro_vram_assets_get_offset(&assets, &test_mirrorsheet, 0);
    uint16_t mirror = retro_vram_assets_get_mirror_offset(&assets, &test_mirrorsheet, 0);

    /* Mirror offset should point to after normal mask (pixel data + mask = 288 bytes in) */
    ASSERT_EQ(normal, (uint16_t)base);
    ASSERT_EQ(mirror, (uint16_t)base + 288);  /* pixels(256) + normal_mask(32) */
}

TEST(get_mirror_offset_sprite_1)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    int16_t base = retro_vram_assets_load_sheet(&assets, &test_mirrorsheet);

    uint16_t normal1 = retro_vram_assets_get_offset(&assets, &test_mirrorsheet, 1);
    uint16_t mirror1 = retro_vram_assets_get_mirror_offset(&assets, &test_mirrorsheet, 1);

    /* Sprite 1 starts at base + 320 */
    ASSERT_EQ(normal1, (uint16_t)base + 320);
    /* Mirror mask at offset + 288 within that sprite */
    ASSERT_EQ(mirror1, (uint16_t)base + 320 + 288);
}

/*============================================================================
 * SCRATCH ALLOCATION TESTS
 *============================================================================*/

TEST(alloc_scratch_returns_offset)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    uint16_t scratch = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);

    ASSERT_NE(scratch, 0xFFFF);
}

TEST(alloc_scratch_increments)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    uint16_t scratch1 = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);
    uint16_t scratch2 = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);

    ASSERT_NE(scratch1, scratch2);
    /* In packed mode, 16x16 scratch = 64 bytes */
    ASSERT_EQ(scratch2, scratch1 + 64);
}

TEST(reset_scratch_allows_realloc)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    uint16_t scratch1 = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);

    retro_vram_assets_reset_scratch(&assets);

    uint16_t scratch2 = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);

    /* After reset, should get same offset again */
    ASSERT_EQ(scratch1, scratch2);
}

/*============================================================================
 * STRIDED MODE SCRATCH ALLOCATION TESTS
 *============================================================================*/

TEST(strided_scratch_returns_vram_address)
{
    vram_assets_t assets;

    /* Stride 256, cache cols 176-255 (80 cols), scratch at col 228 (28 cols) */
    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 176, 256);
    retro_vram_assets_configure_regions(&assets, 12, 40, 28);  /* tile=12, sprite=40, scratch=28 */

    uint16_t scratch = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);

    /* First scratch should be at row 0, col 228 (176+12+40) = VRAM addr 228 */
    ASSERT_EQ(scratch, 228);
}

TEST(strided_scratch_increments_by_cols)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 176, 256);
    retro_vram_assets_configure_regions(&assets, 12, 40, 28);

    uint16_t scratch1 = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);
    uint16_t scratch2 = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);

    /* 16×16 scratch = 4 cols wide, both on row 0 */
    ASSERT_EQ(scratch1, 228);
    ASSERT_EQ(scratch2, 232);  /* +4 cols */
}

TEST(strided_scratch_wraps_to_next_row)
{
    vram_assets_t assets;
    int i;
    uint16_t scratch[10];

    /* 28 cols scratch region, 4 cols per slot = 7 slots per row */
    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 176, 256);
    retro_vram_assets_configure_regions(&assets, 12, 40, 28);

    /* Allocate 8 slots - 7 should fit on row 0, 8th should wrap to row 16 */
    for (i = 0; i < 8; i++) {
        scratch[i] = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);
    }

    /* First 7: row 0, cols 228, 232, 236, 240, 244, 248, 252 */
    ASSERT_EQ(scratch[0], 228);
    ASSERT_EQ(scratch[6], 252);  /* Last slot on row 0 */

    /* 8th slot: row 16, col 228 = 16 * 256 + 228 = 4324 */
    ASSERT_EQ(scratch[7], 16 * 256 + 228);
}

TEST(strided_scratch_reset_restores_position)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 176, 256);
    retro_vram_assets_configure_regions(&assets, 12, 40, 28);

    uint16_t scratch1 = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);
    retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);  /* Advance */

    retro_vram_assets_reset_scratch(&assets);

    uint16_t scratch2 = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);

    ASSERT_EQ(scratch1, scratch2);
}

/*============================================================================
 * UNLOAD TESTS
 *============================================================================*/

TEST(unload_decrements_refcount)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    /* Load twice */
    retro_vram_assets_load_sheet(&assets, &test_tilesheet);
    retro_vram_assets_load_sheet(&assets, &test_tilesheet);

    /* Unload once - still loaded */
    retro_vram_assets_unload_sheet(&assets, &test_tilesheet);
    ASSERT_EQ(retro_vram_assets_is_loaded(&assets, &test_tilesheet), 1);

    /* Unload again - still tracked but refcount 0 */
    retro_vram_assets_unload_sheet(&assets, &test_tilesheet);
    ASSERT_EQ(retro_vram_assets_is_loaded(&assets, &test_tilesheet), 1);
}

TEST(evict_forces_unload)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    retro_vram_assets_load_sheet(&assets, &test_tilesheet);
    ASSERT_EQ(retro_vram_assets_is_loaded(&assets, &test_tilesheet), 1);

    retro_vram_assets_evict_sheet(&assets, &test_tilesheet);
    ASSERT_EQ(retro_vram_assets_is_loaded(&assets, &test_tilesheet), 0);
}

TEST(reset_invalidates_referenced_sheets)
{
    vram_assets_t assets;
    int16_t first_base;
    int16_t reloaded_base;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    first_base = retro_vram_assets_load_sheet(&assets, &test_tilesheet);
    retro_vram_assets_load_sheet(&assets, &test_tilesheet);
    ASSERT_EQ(assets.sheets[0].ref_count, 2);

    retro_vram_assets_reset(&assets);

    ASSERT_EQ(assets.sheet_count, 0);
    ASSERT_EQ(retro_vram_assets_loaded_count(&assets), 0);
    ASSERT_EQ(retro_vram_assets_is_loaded(&assets, &test_tilesheet), 0);
    ASSERT_EQ(retro_vram_assets_get_offset(&assets, &test_tilesheet, 0), 0xFFFF);
    ASSERT_EQ(assets.tile_next, assets.tile_base);
    ASSERT_EQ(assets.sprite_next, assets.sprite_base);
    ASSERT_EQ(assets.scratch.count, 0);

    reloaded_base = retro_vram_assets_load_sheet(&assets, &test_tilesheet);
    ASSERT_EQ(reloaded_base, first_base);
    ASSERT_EQ(assets.sheets[0].ref_count, 1);
}

/*============================================================================
 * FRAME UPDATE TESTS
 *============================================================================*/

TEST(frame_update_increments_counter)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    ASSERT_EQ(assets.frame_counter, 0);

    retro_vram_assets_frame_update(&assets);
    ASSERT_EQ(assets.frame_counter, 1);

    retro_vram_assets_frame_update(&assets);
    ASSERT_EQ(assets.frame_counter, 2);
}

/*============================================================================
 * QUERY TESTS
 *============================================================================*/

TEST(loaded_count_tracks_sheets)
{
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    ASSERT_EQ(retro_vram_assets_loaded_count(&assets), 0);

    retro_vram_assets_load_sheet(&assets, &test_tilesheet);
    ASSERT_EQ(retro_vram_assets_loaded_count(&assets), 1);

    retro_vram_assets_load_sheet(&assets, &test_spritesheet);
    ASSERT_EQ(retro_vram_assets_loaded_count(&assets), 2);

    /* Loading same sheet doesn't increase count */
    retro_vram_assets_load_sheet(&assets, &test_tilesheet);
    ASSERT_EQ(retro_vram_assets_loaded_count(&assets), 2);
}

TEST(free_space_decreases_after_load)
{
    vram_assets_t assets;

    /* Use default regions which give 40% of 24KB = ~9.8KB for tiles */
    retro_vram_assets_init(&assets, VRAM_MODE_PACKED, 80, 0x2000, 0x8000);

    uint16_t free_before = retro_vram_assets_free_tile_space(&assets);

    retro_vram_assets_load_sheet(&assets, &test_tilesheet);  /* 4 tiles × 256 = 1024 bytes */

    uint16_t free_after = retro_vram_assets_free_tile_space(&assets);

    ASSERT(free_after < free_before);
}

/*============================================================================
 * STRIDED MODE ALLOCATION TESTS
 * These tests verify correct VRAM allocation in strided mode, particularly
 * that sprites don't overlap with external tile caches.
 *============================================================================*/

TEST(strided_sprite_allocation_respects_cache_start)
{
    /* Simulates shmup_demo2 scenario where tilemap uses columns 96-135 for tiles,
     * and vram_assets manages sprites starting at column 136 */
    vram_assets_t assets;

    /* Cache starts at column 136 (after tilemap tiles at 96-135) */
    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 136, 256);
    retro_vram_assets_configure_regions(&assets, 0, 100, 20);

    int16_t offset = retro_vram_assets_load_sheet(&assets, &test_spritesheet);

    /* Sprite should be allocated at column 136, not overlapping tiles at 96-135 */
    ASSERT(offset >= 136);

    uint16_t sprite0 = retro_vram_assets_get_offset(&assets, &test_spritesheet, 0);
    ASSERT_EQ(sprite0, 136);
}

TEST(strided_multiple_sprites_sequential)
{
    /* Verify multiple sprite sheets are allocated sequentially without overlap */
    vram_assets_t assets;

    /* Need enough space: 2 sprites × 20 + 2 mirrored × 40 = 120 bytes */
    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 50, 256);
    retro_vram_assets_configure_regions(&assets, 0, 200, 6);

    int16_t offset1 = retro_vram_assets_load_sheet(&assets, &test_spritesheet);
    int16_t offset2 = retro_vram_assets_load_sheet(&assets, &test_mirrorsheet);

    /* First sheet at base (50) */
    ASSERT_EQ(offset1, 50);

    /* Second sheet after first (2 sprites × 20 bytes = 40 bytes offset in strided mode) */
    /* test_spritesheet has 2 sprites, not 4 */
    uint16_t sprite_size = retro_vram_sprite_bytes(VRAM_SIZE_16x16, VRAM_MODE_STRIDED);
    uint16_t expected_offset2 = 50 + (2 * sprite_size);  /* 2 sprites in first sheet */
    ASSERT_EQ(offset2, expected_offset2);

    /* Sheets shouldn't overlap */
    ASSERT(offset2 > offset1);
    ASSERT(offset2 >= offset1 + (2 * sprite_size));
}

TEST(strided_mirrored_sprite_allocation_size)
{
    /* Verify mirrored sprites allocate 24 bytes in strided mode (20 + 4 reversed mask) */
    vram_assets_t assets;

    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 50, 256);
    retro_vram_assets_configure_regions(&assets, 0, 200, 6);

    int16_t offset1 = retro_vram_assets_load_sheet(&assets, &test_mirrorsheet);
    int16_t offset2 = retro_vram_assets_load_sheet(&assets, &test_spritesheet);

    /* Mirror sheet has 2 sprites × 24 bytes each = 48 bytes total */
    uint16_t mirror_size = retro_vram_sprite_mirror_bytes(VRAM_SIZE_16x16, VRAM_MODE_STRIDED);
    ASSERT_EQ(mirror_size, 24);

    /* Second sheet should start after mirrored sprites */
    uint16_t expected_offset2 = 50 + (2 * mirror_size);  /* 2 mirrored sprites × 24 */
    ASSERT_EQ(offset2, expected_offset2);
}

TEST(strided_allocation_fails_when_full)
{
    /* Verify allocation fails gracefully when region is full */
    vram_assets_t assets;

    /* Small region: only 40 columns for sprites (2 normal sprites worth) */
    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 100, 150);
    retro_vram_assets_configure_regions(&assets, 0, 40, 10);

    /* First sheet should succeed (4 sprites × 20 = 80 bytes... wait that's > 40) */
    /* Let's use single sprite sheet instead */
    static const vram_sheet_def_t single_sprite = {
        .name = "single",
        .type = VRAM_ASSET_SPRITE,
        .size = VRAM_SIZE_16x16,
        .count = 1,
        .data = (void*)0,
        .transparent = 0,
        .level_mask = 0xFF
    };

    /* Two single sprites = 40 bytes, should fit */
    int16_t offset1 = retro_vram_assets_load_sheet(&assets, &single_sprite);
    ASSERT(offset1 >= 0);

    /* Reset to load another "different" sheet */
    static const vram_sheet_def_t single_sprite2 = {
        .name = "single2",
        .type = VRAM_ASSET_SPRITE,
        .size = VRAM_SIZE_16x16,
        .count = 1,
        .data = (void*)1,  /* Different address so it's a different sheet */
        .transparent = 0,
        .level_mask = 0xFF
    };
    int16_t offset2 = retro_vram_assets_load_sheet(&assets, &single_sprite2);
    ASSERT(offset2 >= 0);

    /* Third should fail - no space */
    static const vram_sheet_def_t single_sprite3 = {
        .name = "single3",
        .type = VRAM_ASSET_SPRITE,
        .size = VRAM_SIZE_16x16,
        .count = 1,
        .data = (void*)2,
        .transparent = 0,
        .level_mask = 0xFF
    };
    int16_t offset3 = retro_vram_assets_load_sheet(&assets, &single_sprite3);
    ASSERT(offset3 < 0);  /* Should fail with VRAM_ERR_NO_SPACE */
}

/*============================================================================
 * SPACE CALCULATION HELPER TESTS
 *============================================================================*/

TEST(sheet_required_space_tile_strided)
{
    /* A tile sheet with 2 tiles in strided mode needs 2 * 4 = 8 columns */
    static const vram_sheet_def_t tile_sheet = {
        .name = "tiles",
        .type = VRAM_ASSET_TILE,
        .size = VRAM_SIZE_16x16,
        .count = 2
    };

    uint16_t space = retro_vram_sheet_required_space(&tile_sheet, VRAM_MODE_STRIDED);
    ASSERT_EQ(space, 8);  /* 2 tiles × 4 columns each */
}

TEST(sheet_required_space_sprite_strided)
{
    /* A sprite sheet with 3 sprites in strided mode needs 3 * 20 = 60 columns */
    static const vram_sheet_def_t sprite_sheet = {
        .name = "sprites",
        .type = VRAM_ASSET_SPRITE,
        .size = VRAM_SIZE_16x16,
        .count = 3
    };

    uint16_t space = retro_vram_sheet_required_space(&sprite_sheet, VRAM_MODE_STRIDED);
    ASSERT_EQ(space, 60);  /* 3 sprites × 20 columns each */
}

TEST(sheet_required_space_mirror_strided)
{
    /* A mirrored sprite sheet with 1 sprite in strided mode needs 1 * 24 = 24 columns */
    static const vram_sheet_def_t mirror_sheet = {
        .name = "mirrored",
        .type = VRAM_ASSET_SPRITE_MIRROR,
        .size = VRAM_SIZE_16x16,
        .count = 1
    };

    uint16_t space = retro_vram_sheet_required_space(&mirror_sheet, VRAM_MODE_STRIDED);
    ASSERT_EQ(space, 24);  /* 1 sprite × 24 columns (20 + 4 for flipped mask) */
}

TEST(sheets_total_space_multiple)
{
    /* Test summing multiple sheets */
    static const vram_sheet_def_t sheet1 = {
        .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 1
    };  /* 20 columns */

    static const vram_sheet_def_t sheet2 = {
        .type = VRAM_ASSET_SPRITE_MIRROR, .size = VRAM_SIZE_16x16, .count = 1
    };  /* 24 columns */

    static const vram_sheet_def_t sheet3 = {
        .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 2
    };  /* 40 columns */

    const vram_sheet_def_t *sheets[] = { &sheet1, &sheet2, &sheet3, NULL };

    uint16_t total = retro_vram_sheets_total_space(sheets, VRAM_MODE_STRIDED);
    ASSERT_EQ(total, 84);  /* 20 + 24 + 40 = 84 */
}

TEST(sheets_total_space_empty_list)
{
    const vram_sheet_def_t *sheets[] = { NULL };
    uint16_t total = retro_vram_sheets_total_space(sheets, VRAM_MODE_STRIDED);
    ASSERT_EQ(total, 0);
}

TEST(sheets_total_space_null)
{
    uint16_t total = retro_vram_sheets_total_space(NULL, VRAM_MODE_STRIDED);
    ASSERT_EQ(total, 0);
}

TEST(validate_sheets_succeeds_when_fits)
{
    vram_assets_t assets;
    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 96, 256);
    retro_vram_assets_configure_regions(&assets, 0, 100, 60);  /* 100 columns for sprites */

    /* Two sheets that fit: 20 + 40 = 60 columns */
    static const vram_sheet_def_t sheet1 = {
        .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 1  /* 20 */
    };
    static const vram_sheet_def_t sheet2 = {
        .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 2  /* 40 */
    };

    const vram_sheet_def_t *sheets[] = { &sheet1, &sheet2, NULL };
    const vram_sheet_def_t *error = NULL;
    uint16_t required = 0, available = 0;

    vram_error_t result = retro_vram_assets_validate_sheets(
        &assets, sheets, &error, &required, &available);

    ASSERT_EQ(result, VRAM_OK);
    ASSERT(error == NULL);
}

TEST(validate_sheets_fails_when_overflow)
{
    vram_assets_t assets;
    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 96, 256);
    retro_vram_assets_configure_regions(&assets, 0, 50, 60);  /* Only 50 columns for sprites */

    /* Two sheets that DON'T fit: 20 + 40 = 60 > 50 */
    static const vram_sheet_def_t sheet1 = {
        .name = "sheet1",
        .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 1  /* 20 */
    };
    static const vram_sheet_def_t sheet2 = {
        .name = "sheet2",
        .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 2  /* 40 */
    };

    const vram_sheet_def_t *sheets[] = { &sheet1, &sheet2, NULL };
    const vram_sheet_def_t *error = NULL;
    uint16_t required = 0, available = 0;

    vram_error_t result = retro_vram_assets_validate_sheets(
        &assets, sheets, &error, &required, &available);

    ASSERT_EQ(result, VRAM_ERR_NO_SPACE);
    ASSERT(error == &sheet2);  /* sheet2 is the one that causes overflow */
    ASSERT_EQ(required, 60);   /* Total required */
    ASSERT_EQ(available, 50);  /* Total available */
}

TEST(validate_sheets_identifies_overflow_sheet)
{
    vram_assets_t assets;
    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 96, 256);
    retro_vram_assets_configure_regions(&assets, 0, 100, 60);  /* 100 columns */

    /* Three sheets: 20 + 40 + 60 = 120 > 100, third overflows */
    static const vram_sheet_def_t sheet1 = {
        .name = "first", .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 1  /* 20 */
    };
    static const vram_sheet_def_t sheet2 = {
        .name = "second", .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 2  /* 40 */
    };
    static const vram_sheet_def_t sheet3 = {
        .name = "third", .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 3  /* 60 */
    };

    const vram_sheet_def_t *sheets[] = { &sheet1, &sheet2, &sheet3, NULL };
    const vram_sheet_def_t *error = NULL;

    vram_error_t result = retro_vram_assets_validate_sheets(
        &assets, sheets, &error, NULL, NULL);

    ASSERT_EQ(result, VRAM_ERR_NO_SPACE);
    ASSERT(error == &sheet3);  /* sheet3 is the first that doesn't fit (20+40+60 > 100) */
}

TEST(validate_shmup_demo_case)
{
    /* Reproduce the exact shmup_demo2 scenario that caused the bug */
    vram_assets_t assets;
    retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 96, 256);

    /* Original buggy config: SPRITE_COLS = 120, but 124 needed */
    retro_vram_assets_configure_regions(&assets, 0, 120, 40);

    /* Sheets from shmup_demo2:
     * player_center: 1 sprite = 20
     * player_tilt: 1 mirrored = 24
     * exhaust: 2 sprites = 40
     * front_exhaust: 1 sprite = 20
     * bullet: 1 sprite = 20
     * Total: 124 columns */
    static const vram_sheet_def_t player_center = {
        .name = "player_center", .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 1
    };
    static const vram_sheet_def_t player_tilt = {
        .name = "player_tilt", .type = VRAM_ASSET_SPRITE_MIRROR, .size = VRAM_SIZE_16x16, .count = 1
    };
    static const vram_sheet_def_t exhaust = {
        .name = "exhaust", .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 2
    };
    static const vram_sheet_def_t front_exhaust = {
        .name = "front_exhaust", .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 1
    };
    static const vram_sheet_def_t bullet = {
        .name = "bullet", .type = VRAM_ASSET_SPRITE, .size = VRAM_SIZE_16x16, .count = 1
    };

    const vram_sheet_def_t *sheets[] = {
        &player_center, &player_tilt, &exhaust, &front_exhaust, &bullet, NULL
    };

    const vram_sheet_def_t *error = NULL;
    uint16_t required = 0, available = 0;

    /* With 120 columns, this should FAIL */
    vram_error_t result = retro_vram_assets_validate_sheets(
        &assets, sheets, &error, &required, &available);

    ASSERT_EQ(result, VRAM_ERR_NO_SPACE);
    ASSERT_EQ(required, 124);
    ASSERT_EQ(available, 120);

    /* With 140 columns (the fix), this should PASS */
    retro_vram_assets_configure_regions(&assets, 0, 140, 40);

    result = retro_vram_assets_validate_sheets(
        &assets, sheets, &error, &required, &available);

    ASSERT_EQ(result, VRAM_OK);
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("\n=== VRAM Asset Manager Tests ===\n\n");

    printf("Size Calculation Tests (Packed Mode):\n");
    RUN_TEST(tile_bytes_packed_4x4);
    RUN_TEST(tile_bytes_packed_8x8);
    RUN_TEST(tile_bytes_packed_16x16);
    RUN_TEST(sprite_bytes_packed_4x4);
    RUN_TEST(sprite_bytes_packed_8x8);
    RUN_TEST(sprite_bytes_packed_16x16);
    RUN_TEST(sprite_mirror_bytes_packed_4x4);
    RUN_TEST(sprite_mirror_bytes_packed_8x8);
    RUN_TEST(sprite_mirror_bytes_packed_16x16);
    RUN_TEST(scratch_bytes_packed_16x16);

    printf("\nSize Calculation Tests (Strided Mode):\n");
    RUN_TEST(tile_bytes_strided_16x16);
    RUN_TEST(sprite_bytes_strided_16x16);
    RUN_TEST(sprite_mirror_bytes_strided_16x16);

    printf("\nMask Size Tests:\n");
    RUN_TEST(mask_bytes_4x4);
    RUN_TEST(mask_bytes_8x8);
    RUN_TEST(mask_bytes_16x16);

    printf("\nOverhead Verification Tests:\n");
    RUN_TEST(sprite_overhead_is_12_percent);
    RUN_TEST(mirrored_overhead_is_25_percent);
    RUN_TEST(mirrored_adds_one_mask_to_sprite);

    printf("\nInitialization Tests:\n");
    RUN_TEST(init_sets_defaults);
    RUN_TEST(init_creates_default_regions);
    RUN_TEST(configure_regions_custom);

    printf("\nSheet Loading Tests:\n");
    RUN_TEST(load_tilesheet_returns_base);
    RUN_TEST(load_spritesheet_returns_base);
    RUN_TEST(load_mirrorsheet_returns_base);
    RUN_TEST(is_loaded_after_load);
    RUN_TEST(double_load_increments_refcount);

    printf("\nAsset Offset Tests:\n");
    RUN_TEST(get_offset_for_tile);
    RUN_TEST(get_offset_for_sprite);
    RUN_TEST(get_offset_for_mirrored_sprite);
    RUN_TEST(get_offset_not_loaded_returns_invalid);

    printf("\nMirrored Offset Tests:\n");
    RUN_TEST(get_mirror_offset_normal_sprite_returns_invalid);
    RUN_TEST(get_mirror_offset_returns_flipped_mask_location);
    RUN_TEST(get_mirror_offset_sprite_1);

    printf("\nScratch Allocation Tests:\n");
    RUN_TEST(alloc_scratch_returns_offset);
    RUN_TEST(alloc_scratch_increments);
    RUN_TEST(reset_scratch_allows_realloc);

    printf("\nStrided Scratch Allocation Tests:\n");
    RUN_TEST(strided_scratch_returns_vram_address);
    RUN_TEST(strided_scratch_increments_by_cols);
    RUN_TEST(strided_scratch_wraps_to_next_row);
    RUN_TEST(strided_scratch_reset_restores_position);

    printf("\nUnload Tests:\n");
    RUN_TEST(unload_decrements_refcount);
    RUN_TEST(evict_forces_unload);
    RUN_TEST(reset_invalidates_referenced_sheets);

    printf("\nFrame Update Tests:\n");
    RUN_TEST(frame_update_increments_counter);

    printf("\nQuery Tests:\n");
    RUN_TEST(loaded_count_tracks_sheets);
    RUN_TEST(free_space_decreases_after_load);

    printf("\nStrided Mode Allocation Tests:\n");
    RUN_TEST(strided_sprite_allocation_respects_cache_start);
    RUN_TEST(strided_multiple_sprites_sequential);
    RUN_TEST(strided_mirrored_sprite_allocation_size);
    RUN_TEST(strided_allocation_fails_when_full);

    printf("\nSpace Calculation Helper Tests:\n");
    RUN_TEST(sheet_required_space_tile_strided);
    RUN_TEST(sheet_required_space_sprite_strided);
    RUN_TEST(sheet_required_space_mirror_strided);
    RUN_TEST(sheets_total_space_multiple);
    RUN_TEST(sheets_total_space_empty_list);
    RUN_TEST(sheets_total_space_null);

    printf("\nValidation Tests:\n");
    RUN_TEST(validate_sheets_succeeds_when_fits);
    RUN_TEST(validate_sheets_fails_when_overflow);
    RUN_TEST(validate_sheets_identifies_overflow_sheet);
    RUN_TEST(validate_shmup_demo_case);

    printf("\n=== Results: %d passed, %d failed ===\n\n", tests_passed, tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
