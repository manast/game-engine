/*============================================================================
 * RETRO GAME ENGINE - VRAM Asset Manager Implementation
 *============================================================================*/

#include "retro/vram_assets.h"
#include <string.h>

#ifndef TEST_HOST
#include <conio.h>
#include <dos.h>
#endif

/* VGA registers */
#define VGA_SEQ_INDEX    0x3C4
#define VGA_SEQ_DATA     0x3C5
#define VGA_MAP_MASK     0x02
#define VGA_SEGMENT      0xA000

/*============================================================================
 * SIZE LOOKUP TABLES
 *
 * Correct size model:
 *   - Tiles: pixel data only (1 byte per pixel)
 *   - Sprites: pixel data + mask (1 bit per pixel = pixels/8 bytes)
 *   - Mirrored: pixel data + 2 masks (blitter reverses pixels, mask needs dup)
 *============================================================================*/

/* Total pixel bytes for each size (1 byte per pixel) */
static const uint16_t PIXEL_BYTES[VRAM_SIZE_COUNT] = {
    16,   /* 4×4:   16 pixels */
    64,   /* 8×8:   64 pixels */
    256   /* 16×16: 256 pixels */
};

/* Mask bytes for each size (1 bit per pixel = pixels/8) */
static const uint8_t MASK_BYTES[VRAM_SIZE_COUNT] = {
    2,    /* 4×4:   16 bits = 2 bytes */
    8,    /* 8×8:   64 bits = 8 bytes */
    32    /* 16×16: 256 bits = 32 bytes */
};

/* Bytes for scratch (background save): pixels / 4 planes */
static const uint8_t SCRATCH_BYTES[VRAM_SIZE_COUNT] = {
    4,    /* 4×4:   16 pixels / 4 = 4 bytes */
    16,   /* 8×8:   64 pixels / 4 = 16 bytes */
    64    /* 16×16: 256 pixels / 4 = 64 bytes */
};

/* Height in pixels for each size (for strided calculations) */
static const uint8_t ASSET_HEIGHT[VRAM_SIZE_COUNT] = {
    4,   /* 4×4 */
    8,   /* 8×8 */
    16   /* 16×16 */
};

/* Width in VRAM columns for each size (pixels / 4 planes) */
static const uint8_t ASSET_VRAM_WIDTH[VRAM_SIZE_COUNT] = {
    1,   /* 4×4:   4 / 4 = 1 column */
    2,   /* 8×8:   8 / 4 = 2 columns */
    4    /* 16×16: 16 / 4 = 4 columns */
};

/* Row bytes for scratch (same as VRAM width for bg save) */
static const uint8_t SCRATCH_ROW_BYTES[VRAM_SIZE_COUNT] = {
    1,   /* 4×4 */
    2,   /* 8×8 */
    4    /* 16×16 */
};

/*============================================================================
 * SIZE CALCULATION FUNCTIONS
 *============================================================================*/

uint16_t retro_vram_tile_bytes(vram_asset_size_t size, uint8_t mode)
{
    /* Tiles = pixel data only */
    if (mode == VRAM_MODE_STRIDED) {
        /* Strided: return VRAM column width (rows at stride intervals) */
        return ASSET_VRAM_WIDTH[size];
    } else {
        /* Packed: total pixel bytes */
        return PIXEL_BYTES[size];
    }
}

uint16_t retro_vram_sprite_bytes(vram_asset_size_t size, uint8_t mode)
{
    /* Sprite = pixel data + mask */
    if (mode == VRAM_MODE_STRIDED) {
        /* Strided mode: sprites stored with mask interleaved
         * Format: [mask][p0][p1][p2][p3] × 4 columns = 5 bytes per column × 4 cols = 20 bytes/row
         * But only first row column offset matters for allocation spacing
         * 16×16 sprite = 4 columns × 5 bytes each = 20 bytes wide */
        return ASSET_VRAM_WIDTH[size] * 5;  /* 4 cols × 5 bytes = 20 for 16×16 */
    } else {
        /* Packed: pixel bytes + mask bytes */
        return PIXEL_BYTES[size] + MASK_BYTES[size];
    }
}

uint16_t retro_vram_sprite_mirror_bytes(vram_asset_size_t size, uint8_t mode)
{
    /* Mirrored sprite storage:
     *
     * Both modes need extra mask storage because mask bits within each byte
     * must be reversed for correct transparency when flipping horizontally.
     *
     * STRIDED MODE: sprite + reversed mask = 24 bytes for 16×16
     *   Normal: 20 bytes (4 cols × 5 bytes: [mask][p0][p1][p2][p3])
     *   + Reversed mask: 4 bytes (one reversed mask byte per column)
     *
     * PACKED MODE: pixels + 2 masks = 320 bytes for 16×16
     *   Pixels: 256 bytes + normal mask: 32 bytes + flipped mask: 32 bytes
     */
    if (mode == VRAM_MODE_STRIDED) {
        /* Strided: normal sprite (20 bytes) + reversed mask (4 bytes) = 24 */
        return ASSET_VRAM_WIDTH[size] * 5 + ASSET_VRAM_WIDTH[size];
    } else {
        /* Packed: pixels + 2 masks */
        return PIXEL_BYTES[size] + (2 * MASK_BYTES[size]);
    }
}

uint16_t retro_vram_scratch_bytes(vram_asset_size_t size, uint8_t mode)
{
    /* Scratch = background pixel data only */
    if (mode == VRAM_MODE_STRIDED) {
        return ASSET_VRAM_WIDTH[size];
    } else {
        return SCRATCH_BYTES[size];
    }
}

/* Helper: get mask bytes for a sprite size */
uint16_t retro_vram_mask_bytes(vram_asset_size_t size)
{
    return MASK_BYTES[size];
}

/*============================================================================
 * INTERNAL: Find loaded sheet
 *============================================================================*/

static vram_sheet_loaded_t* find_loaded_sheet(vram_assets_t *assets,
                                               const vram_sheet_def_t *sheet)
{
    uint8_t i;
    for (i = 0; i < assets->sheet_count; i++) {
        if (assets->sheets[i].def == sheet && assets->sheets[i].loaded) {
            return &assets->sheets[i];
        }
    }
    return (vram_sheet_loaded_t*)0;
}

static vram_sheet_loaded_t* find_free_sheet_slot(vram_assets_t *assets)
{
    uint8_t i;

    /* Look for empty slot */
    for (i = 0; i < assets->sheet_count; i++) {
        if (!assets->sheets[i].loaded) {
            return &assets->sheets[i];
        }
    }

    /* Allocate new slot if available */
    if (assets->sheet_count < VRAM_MAX_SHEETS) {
        return &assets->sheets[assets->sheet_count++];
    }

    return (vram_sheet_loaded_t*)0;
}

/*============================================================================
 * INTERNAL: VRAM Upload Functions
 *
 * These functions interact directly with VGA hardware and are
 * stubbed out for host testing.
 *============================================================================*/

#ifndef TEST_HOST

/* Row bytes for tiles (VRAM columns) */
static const uint8_t TILE_ROW_BYTES[VRAM_SIZE_COUNT] = {
    1,   /* 4×4:   1 byte per row */
    2,   /* 8×8:   2 bytes per row */
    4    /* 16×16: 4 bytes per row */
};

/* Row bytes for sprites with mask (VRAM columns + mask) */
static const uint8_t SPRITE_ROW_BYTES[VRAM_SIZE_COUNT] = {
    2,   /* 4×4:   1 pixel + 1 mask bit (packed) */
    3,   /* 8×8:   2 pixels + 1 mask byte */
    6    /* 16×16: 4 pixels + 2 mask bytes */
};

static void upload_tile_packed(uint16_t dest, const uint8_t *data,
                               vram_asset_size_t size)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(VGA_SEGMENT, 0);
    uint8_t plane, row, col;
    uint8_t row_bytes = TILE_ROW_BYTES[size];
    uint8_t height = ASSET_HEIGHT[size];
    uint16_t plane_size = row_bytes * height;

    /* Tile data format: [plane0][plane1][plane2][plane3] */
    for (plane = 0; plane < 4; plane++) {
        outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
        outp(VGA_SEQ_DATA, 1 << plane);

        for (row = 0; row < height; row++) {
            for (col = 0; col < row_bytes; col++) {
                vram[dest + row * row_bytes + col] =
                    data[plane * plane_size + row * row_bytes + col];
            }
        }
    }

    /* Restore all planes */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
}

static void upload_tile_strided(uint16_t dest, const uint8_t *data,
                                 vram_asset_size_t size, uint16_t stride)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(VGA_SEGMENT, 0);
    uint8_t plane, row, col;
    uint8_t row_bytes = TILE_ROW_BYTES[size];
    uint8_t height = ASSET_HEIGHT[size];
    uint16_t plane_size = row_bytes * height;
    uint16_t offset;

    for (plane = 0; plane < 4; plane++) {
        outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
        outp(VGA_SEQ_DATA, 1 << plane);

        offset = dest;
        for (row = 0; row < height; row++) {
            for (col = 0; col < row_bytes; col++) {
                vram[offset + col] =
                    data[plane * plane_size + row * row_bytes + col];
            }
            offset += stride;
        }
    }

    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
}

static void upload_sprite_packed(uint16_t dest, const uint8_t *data,
                                  vram_asset_size_t size, uint8_t transparent)
{
    /* Sprite format conversion with mask generation */
    /* For now, assume pre-formatted sprite data */
    uint8_t __far *vram = (uint8_t __far *)MK_FP(VGA_SEGMENT, 0);
    uint16_t total_bytes = retro_vram_sprite_bytes(size, VRAM_MODE_PACKED);
    uint16_t i;

    /* Copy pre-formatted sprite data directly */
    for (i = 0; i < total_bytes; i++) {
        vram[dest + i] = data[i];
    }
}

static void upload_sprite_strided(uint16_t dest, const uint8_t *data,
                                   vram_asset_size_t size, uint16_t stride,
                                   uint8_t transparent)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(VGA_SEGMENT, 0);
    uint8_t row_bytes = SPRITE_ROW_BYTES[size];
    uint8_t height = ASSET_HEIGHT[size];
    uint8_t row, col;
    uint16_t src_offset = 0;
    uint16_t dest_offset = dest;

    /* Copy row-by-row with stride spacing */
    for (row = 0; row < height; row++) {
        for (col = 0; col < row_bytes; col++) {
            vram[dest_offset + col] = data[src_offset + col];
        }
        src_offset += row_bytes;
        dest_offset += stride;
    }
}

#else /* TEST_HOST - stubs */

static void upload_tile_packed(uint16_t dest, const uint8_t *data,
                               vram_asset_size_t size) {
    (void)dest; (void)data; (void)size;
}

static void upload_tile_strided(uint16_t dest, const uint8_t *data,
                                 vram_asset_size_t size, uint16_t stride) {
    (void)dest; (void)data; (void)size; (void)stride;
}

static void upload_sprite_packed(uint16_t dest, const uint8_t *data,
                                  vram_asset_size_t size, uint8_t transparent) {
    (void)dest; (void)data; (void)size; (void)transparent;
}

static void upload_sprite_strided(uint16_t dest, const uint8_t *data,
                                   vram_asset_size_t size, uint16_t stride,
                                   uint8_t transparent) {
    (void)dest; (void)data; (void)size; (void)stride; (void)transparent;
}

#endif /* TEST_HOST */

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_vram_assets_init(vram_assets_t *assets,
                            uint8_t mode,
                            uint16_t stride,
                            uint16_t cache_start_col,
                            uint16_t cache_end_col)
{
    uint16_t total_size;
    uint16_t tile_size, sprite_size, scratch_size;

    memset(assets, 0, sizeof(vram_assets_t));

    assets->mode = mode;
    assets->stride = stride;

    /* Store cache bounds */
    assets->cache_start = cache_start_col;
    assets->cache_end = cache_end_col;

    /* Default region split: 40% tiles, 40% sprites, 20% scratch */
    total_size = cache_end_col - cache_start_col;
    tile_size = (total_size * 40) / 100;
    sprite_size = (total_size * 40) / 100;
    scratch_size = total_size - tile_size - sprite_size;

    /* Configure regions */
    assets->tile_base = cache_start_col;
    assets->tile_next = assets->tile_base;
    assets->tile_end = assets->tile_base + tile_size;

    assets->sprite_base = assets->tile_end;
    assets->sprite_next = assets->sprite_base;
    assets->sprite_end = assets->sprite_base + sprite_size;

    assets->scratch.base = assets->sprite_end;
    assets->scratch.next_offset = 0;
    assets->scratch.size = VRAM_SIZE_16x16;
    assets->scratch.mode = mode;
    assets->scratch.stride = stride;
    assets->scratch.count = 0;

    /* Calculate max_slots based on mode */
    if (mode == VRAM_MODE_STRIDED) {
        /* Strided: slots_per_row × available_rows */
        uint8_t slots_per_row = scratch_size / SCRATCH_ROW_BYTES[VRAM_SIZE_16x16];
        uint16_t available_rows = stride / ASSET_HEIGHT[VRAM_SIZE_16x16];
        assets->scratch.max_slots = slots_per_row * available_rows;
    } else {
        /* Packed: linear allocation */
        assets->scratch.max_slots = scratch_size / SCRATCH_BYTES[VRAM_SIZE_16x16];
    }

    assets->frame_counter = 0;
    assets->current_level = 0xFF;
}

void retro_vram_assets_configure_regions(vram_assets_t *assets,
                                          uint8_t tile_cols,
                                          uint8_t sprite_cols,
                                          uint8_t scratch_cols)
{
    assets->tile_base = assets->cache_start;
    assets->tile_next = assets->tile_base;
    assets->tile_end = assets->tile_base + tile_cols;

    assets->sprite_base = assets->tile_end;
    assets->sprite_next = assets->sprite_base;
    assets->sprite_end = assets->sprite_base + sprite_cols;

    assets->scratch.base = assets->sprite_end;
    assets->scratch.next_offset = 0;

    /* Calculate max_slots based on mode */
    if (assets->mode == VRAM_MODE_STRIDED) {
        /* Strided: slots_per_row × available_rows */
        uint8_t slots_per_row = scratch_cols / SCRATCH_ROW_BYTES[assets->scratch.size];
        uint16_t available_rows = assets->stride / ASSET_HEIGHT[assets->scratch.size];
        assets->scratch.max_slots = slots_per_row * available_rows;
    } else {
        /* Packed: linear allocation */
        assets->scratch.max_slots = scratch_cols / SCRATCH_BYTES[assets->scratch.size];
    }
}

void retro_vram_assets_reset(vram_assets_t *assets)
{
    /* Reset allocation pointers */
    assets->tile_next = assets->tile_base;
    assets->sprite_next = assets->sprite_base;

    /* Rewound regions invalidate every previously returned VRAM offset. */
    memset(assets->sheets, 0, sizeof(assets->sheets));
    assets->sheet_count = 0;

    /* Reset scratch */
    retro_vram_assets_reset_scratch(assets);
}

/*============================================================================
 * SHEET LOADING / UNLOADING
 *============================================================================*/

int16_t retro_vram_assets_load_sheet(vram_assets_t *assets,
                                      const vram_sheet_def_t *sheet)
{
    vram_sheet_loaded_t *loaded;
    uint16_t asset_bytes;
    uint16_t total_bytes;
    uint16_t *region_next;
    uint16_t region_end;
    uint16_t vram_base;
    uint16_t i;
    const uint8_t *data;

    /* Check if already loaded */
    loaded = find_loaded_sheet(assets, sheet);
    if (loaded != (vram_sheet_loaded_t*)0) {
        loaded->ref_count++;
        loaded->last_used = assets->frame_counter;
        return (int16_t)loaded->vram_base;
    }

    /* Find free slot */
    loaded = find_free_sheet_slot(assets);
    if (loaded == (vram_sheet_loaded_t*)0) {
        return VRAM_ERR_SHEET_FULL;
    }

    /* Calculate space needed */
    if (sheet->type == VRAM_ASSET_TILE) {
        asset_bytes = retro_vram_tile_bytes(sheet->size, assets->mode);
        region_next = &assets->tile_next;
        region_end = assets->tile_end;
    } else if (sheet->type == VRAM_ASSET_SPRITE_MIRROR) {
        /* Mirrored sprites need 2× the column width */
        asset_bytes = retro_vram_sprite_mirror_bytes(sheet->size, assets->mode);
        region_next = &assets->sprite_next;
        region_end = assets->sprite_end;
    } else {
        /* Normal sprite */
        asset_bytes = retro_vram_sprite_bytes(sheet->size, assets->mode);
        region_next = &assets->sprite_next;
        region_end = assets->sprite_end;
    }

    total_bytes = asset_bytes * sheet->count;

    /* Check space available */
    if (*region_next + total_bytes > region_end) {
        /* TODO: Implement LRU eviction */
        return VRAM_ERR_NO_SPACE;
    }

    /* Allocate space */
    vram_base = *region_next;
    *region_next += total_bytes;

    /* Upload assets (skip if no data provided - allocation only mode) */
    data = sheet->data;
    if (data != (const uint8_t*)0 || sheet->assets != (vram_asset_def_t*)0) {
        for (i = 0; i < sheet->count; i++) {
            uint16_t dest = vram_base + (i * asset_bytes);

            if (sheet->assets != (vram_asset_def_t*)0) {
                data = sheet->assets[i].data;
                if (data == (uint8_t*)0) continue;  /* Skip empty slots */
            }

            /* Skip if no data (allocation-only mode) */
            if (data == (const uint8_t*)0) continue;

            if (sheet->type == VRAM_ASSET_TILE) {
                if (assets->mode == VRAM_MODE_STRIDED) {
                    upload_tile_strided(dest, data, sheet->size, assets->stride);
                } else {
                    upload_tile_packed(dest, data, sheet->size);
                }
            } else {
                /* Both normal and mirrored sprites use same upload function */
                /* Mirrored data already contains both versions interleaved */
                if (assets->mode == VRAM_MODE_STRIDED) {
                    upload_sprite_strided(dest, data, sheet->size,
                                          assets->stride, sheet->transparent);
                } else {
                    upload_sprite_packed(dest, data, sheet->size, sheet->transparent);
                }
            }

            /* Move to next asset in contiguous data */
            if (sheet->assets == (vram_asset_def_t*)0) {
                uint16_t src_size;
                if (sheet->type == VRAM_ASSET_TILE) {
                    src_size = retro_vram_tile_bytes(sheet->size, VRAM_MODE_PACKED);
                } else if (sheet->type == VRAM_ASSET_SPRITE_MIRROR) {
                    src_size = retro_vram_sprite_mirror_bytes(sheet->size, VRAM_MODE_PACKED);
                } else {
                    src_size = retro_vram_sprite_bytes(sheet->size, VRAM_MODE_PACKED);
                }
                data += src_size;
            }
        }
    }

    /* Record loaded state */
    loaded->def = sheet;
    loaded->vram_base = vram_base;
    loaded->vram_size = total_bytes;
    loaded->ref_count = 1;
    loaded->loaded = 1;
    loaded->last_used = assets->frame_counter;

    return (int16_t)vram_base;
}

vram_error_t retro_vram_assets_unload_sheet(vram_assets_t *assets,
                                             const vram_sheet_def_t *sheet)
{
    vram_sheet_loaded_t *loaded;

    loaded = find_loaded_sheet(assets, sheet);
    if (loaded == (vram_sheet_loaded_t*)0) {
        return VRAM_ERR_NOT_FOUND;
    }

    if (loaded->ref_count > 0) {
        loaded->ref_count--;
    }

    /* Don't actually evict until ref_count is 0 and space is needed */
    return VRAM_OK;
}

vram_error_t retro_vram_assets_evict_sheet(vram_assets_t *assets,
                                            const vram_sheet_def_t *sheet)
{
    vram_sheet_loaded_t *loaded;

    loaded = find_loaded_sheet(assets, sheet);
    if (loaded == (vram_sheet_loaded_t*)0) {
        return VRAM_ERR_NOT_FOUND;
    }

    loaded->loaded = 0;
    loaded->ref_count = 0;

    /* Note: VRAM space is not reclaimed until reset/defrag */
    return VRAM_OK;
}

int retro_vram_assets_is_loaded(const vram_assets_t *assets,
                                 const vram_sheet_def_t *sheet)
{
    uint8_t i;
    for (i = 0; i < assets->sheet_count; i++) {
        if (assets->sheets[i].def == sheet && assets->sheets[i].loaded) {
            return 1;
        }
    }
    return 0;
}

/*============================================================================
 * ASSET LOOKUP
 *============================================================================*/

uint16_t retro_vram_assets_get_offset(const vram_assets_t *assets,
                                       const vram_sheet_def_t *sheet,
                                       uint8_t asset_index)
{
    uint8_t i;
    uint16_t asset_bytes;

    for (i = 0; i < assets->sheet_count; i++) {
        if (assets->sheets[i].def == sheet && assets->sheets[i].loaded) {
            if (sheet->type == VRAM_ASSET_TILE) {
                asset_bytes = retro_vram_tile_bytes(sheet->size, assets->mode);
            } else if (sheet->type == VRAM_ASSET_SPRITE_MIRROR) {
                asset_bytes = retro_vram_sprite_mirror_bytes(sheet->size, assets->mode);
            } else {
                asset_bytes = retro_vram_sprite_bytes(sheet->size, assets->mode);
            }
            return assets->sheets[i].vram_base + (asset_index * asset_bytes);
        }
    }

    return 0xFFFF;
}

uint16_t retro_vram_assets_get_mirror_offset(const vram_assets_t *assets,
                                              const vram_sheet_def_t *sheet,
                                              uint8_t asset_index)
{
    uint8_t i;
    uint16_t asset_bytes;
    uint16_t normal_sprite_bytes;

    /* Only valid for mirrored sprite sheets */
    if (sheet->type != VRAM_ASSET_SPRITE_MIRROR) {
        return 0xFFFF;
    }

    for (i = 0; i < assets->sheet_count; i++) {
        if (assets->sheets[i].def == sheet && assets->sheets[i].loaded) {
            /* Full mirrored sprite size (contains both normal + flipped) */
            asset_bytes = retro_vram_sprite_mirror_bytes(sheet->size, assets->mode);
            /* Normal sprite size (offset to flipped version within asset) */
            normal_sprite_bytes = retro_vram_sprite_bytes(sheet->size, assets->mode);

            /* Return offset to the mirrored portion:
             * base + (asset_index * full_size) + normal_size
             *
             * Layout for 16×16 mirrored sprite in strided mode:
             *   Columns 0-19:  Normal sprite (mask + 4 pixels per col)
             *   Columns 20-39: Mirrored sprite (mask + 4 pixels per col)
             */
            return assets->sheets[i].vram_base +
                   (asset_index * asset_bytes) +
                   normal_sprite_bytes;
        }
    }

    return 0xFFFF;
}

void retro_vram_assets_touch(vram_assets_t *assets,
                              const vram_sheet_def_t *sheet)
{
    vram_sheet_loaded_t *loaded = find_loaded_sheet(assets, sheet);
    if (loaded != (vram_sheet_loaded_t*)0) {
        loaded->last_used = assets->frame_counter;
    }
}

/*============================================================================
 * SCRATCH ALLOCATION
 *
 * In strided mode, scratch slots are allocated in a 2D grid:
 *   - Horizontally: pack multiple slots per row
 *   - Vertically: advance to next row when current row is full
 *
 * Each 16×16 scratch slot occupies:
 *   - 4 columns wide (16 pixels / 4 planes)
 *   - 16 rows tall
 *
 * Returns a VRAM address: (row × stride + col)
 *============================================================================*/

uint16_t retro_vram_assets_alloc_scratch(vram_assets_t *assets,
                                          vram_asset_size_t size)
{
    uint16_t offset;
    uint8_t cols_needed;
    uint8_t rows_needed;
    uint8_t scratch_cols;
    uint16_t cur_col;
    uint16_t cur_row;

    if (assets->scratch.count >= assets->scratch.max_slots) {
        return 0xFFFF;
    }

    if (assets->mode == VRAM_MODE_STRIDED) {
        /* Strided mode: 2D shelf allocation */
        cols_needed = ASSET_VRAM_WIDTH[size];  /* 4 for 16×16 */
        rows_needed = ASSET_HEIGHT[size];       /* 16 for 16×16 */
        scratch_cols = (uint8_t)(assets->cache_end - assets->scratch.base);

        /* Calculate current position in scratch region */
        /* next_offset encodes: low byte = col offset, high byte = row offset / 16 */
        cur_col = assets->scratch.next_offset & 0xFF;
        cur_row = (assets->scratch.next_offset >> 8) * rows_needed;

        /* Check if we need to move to next shelf (row) */
        if (cur_col + cols_needed > scratch_cols) {
            cur_col = 0;
            cur_row += rows_needed;
        }

        /* Check vertical overflow */
        if (cur_row + rows_needed > assets->stride) {
            return 0xFFFF;  /* Out of space */
        }

        /* Calculate VRAM address */
        offset = cur_row * assets->stride + (assets->scratch.base + cur_col);

        /* Advance allocation pointer */
        cur_col += cols_needed;
        if (cur_col >= scratch_cols) {
            cur_col = 0;
            cur_row += rows_needed;
        }
        assets->scratch.next_offset = (uint16_t)(cur_col | ((cur_row / rows_needed) << 8));
    } else {
        /* Packed mode: simple linear allocation */
        uint16_t spacing = retro_vram_scratch_bytes(size, assets->mode);
        offset = assets->scratch.base + assets->scratch.next_offset;
        assets->scratch.next_offset += spacing;
    }

    assets->scratch.count++;
    return offset;
}

/*============================================================================
 * PRECISE SCRATCH ALLOCATION (5 bytes/row for 16x16)
 *
 * Precise sprites use x_offset for sub-pixel positioning. This requires
 * saving an extra byte per row to handle the pel pan overflow.
 *
 * Normal 16x16: 4 bytes/row (16 pixels / 4 planes)
 * Precise 16x16: 5 bytes/row (handles any x_offset 0-3)
 *============================================================================*/

/* Width in columns for precise scratch (adds 1 byte for overflow) */
static const uint8_t PRECISE_SCRATCH_WIDTH[VRAM_SIZE_COUNT] = {
    2,   /* 4×4:   1 + 1 = 2 bytes */
    3,   /* 8×8:   2 + 1 = 3 bytes */
    5    /* 16×16: 4 + 1 = 5 bytes */
};

uint16_t retro_vram_assets_alloc_scratch_precise(vram_assets_t *assets,
                                                  vram_asset_size_t size)
{
    uint16_t offset;
    uint8_t cols_needed;
    uint8_t rows_needed;
    uint8_t scratch_cols;
    uint16_t cur_col;
    uint16_t cur_row;

    if (assets->scratch.count >= assets->scratch.max_slots) {
        return 0xFFFF;
    }

    if (assets->mode == VRAM_MODE_STRIDED) {
        /* Strided mode: 2D shelf allocation with PRECISE width (5 bytes for 16x16) */
        cols_needed = PRECISE_SCRATCH_WIDTH[size];  /* 5 for 16×16 */
        rows_needed = ASSET_HEIGHT[size];            /* 16 for 16×16 */
        scratch_cols = (uint8_t)(assets->cache_end - assets->scratch.base);

        /* Calculate current position in scratch region */
        cur_col = assets->scratch.next_offset & 0xFF;
        cur_row = (assets->scratch.next_offset >> 8) * rows_needed;

        /* Check if we need to move to next shelf (row) */
        if (cur_col + cols_needed > scratch_cols) {
            cur_col = 0;
            cur_row += rows_needed;
        }

        /* Check vertical overflow */
        if (cur_row + rows_needed > assets->stride) {
            return 0xFFFF;
        }

        /* Calculate VRAM address */
        offset = cur_row * assets->stride + (assets->scratch.base + cur_col);

        /* Advance allocation pointer */
        cur_col += cols_needed;
        if (cur_col + cols_needed > scratch_cols) {
            cur_col = 0;
            cur_row += rows_needed;
        }
        assets->scratch.next_offset = (uint16_t)(cur_col | ((cur_row / rows_needed) << 8));
    } else {
        /* Packed mode: 5 bytes per row × 16 rows = 80 bytes for 16x16 */
        uint16_t spacing = (uint16_t)(PRECISE_SCRATCH_WIDTH[size] * ASSET_HEIGHT[size]);
        offset = assets->scratch.base + assets->scratch.next_offset;
        assets->scratch.next_offset += spacing;
    }

    assets->scratch.count++;
    return offset;
}

void retro_vram_assets_free_scratch(vram_assets_t *assets,
                                     uint16_t offset)
{
    /* In strided mode, individual free is complex - use reset instead */
    (void)assets;
    (void)offset;
}

void retro_vram_assets_reset_scratch(vram_assets_t *assets)
{
    assets->scratch.next_offset = 0;
    assets->scratch.count = 0;
}

/*============================================================================
 * LEVEL INTEGRATION
 *============================================================================*/

int retro_vram_assets_on_level_change(vram_assets_t *assets,
                                       uint8_t old_level,
                                       uint8_t new_level)
{
    uint8_t i;
    int changes = 0;
    uint8_t old_mask = (old_level < 8) ? (1 << old_level) : 0;
    uint8_t new_mask = (new_level < 8) ? (1 << new_level) : 0;

    assets->current_level = new_level;

    for (i = 0; i < assets->sheet_count; i++) {
        vram_sheet_loaded_t *loaded = &assets->sheets[i];

        if (!loaded->loaded || loaded->def == (vram_sheet_def_t*)0) {
            continue;
        }

        /* Unload sheets not needed by new level */
        if ((loaded->def->level_mask & old_mask) &&
            !(loaded->def->level_mask & new_mask)) {
            if (loaded->ref_count <= 1) {
                loaded->loaded = 0;
                loaded->ref_count = 0;
                changes++;
            }
        }
    }

    /* TODO: Auto-load sheets needed by new level */
    /* This would require maintaining a global sheet registry */

    return changes;
}

void retro_vram_assets_bind_to_level(vram_assets_t *assets,
                                      const vram_sheet_def_t *sheet,
                                      uint8_t level_mask)
{
    /* Note: This modifies the sheet definition, which should be mutable */
    /* In practice, the caller should set level_mask in the sheet def */
    (void)assets;
    (void)sheet;
    (void)level_mask;
}

/*============================================================================
 * FRAME UPDATE
 *============================================================================*/

void retro_vram_assets_frame_update(vram_assets_t *assets)
{
    assets->frame_counter++;
}

/*============================================================================
 * QUERY / DEBUG
 *============================================================================*/

uint16_t retro_vram_assets_free_tile_space(const vram_assets_t *assets)
{
    return assets->tile_end - assets->tile_next;
}

uint16_t retro_vram_assets_free_sprite_space(const vram_assets_t *assets)
{
    return assets->sprite_end - assets->sprite_next;
}

/*============================================================================
 * SPACE CALCULATION HELPERS
 *============================================================================*/

uint16_t retro_vram_sheet_required_space(const vram_sheet_def_t *sheet, uint8_t mode)
{
    uint16_t asset_bytes;

    if (sheet == (const vram_sheet_def_t*)0) {
        return 0;
    }

    /* Calculate per-asset size based on type */
    if (sheet->type == VRAM_ASSET_TILE) {
        asset_bytes = retro_vram_tile_bytes(sheet->size, mode);
    } else if (sheet->type == VRAM_ASSET_SPRITE_MIRROR) {
        asset_bytes = retro_vram_sprite_mirror_bytes(sheet->size, mode);
    } else {
        /* Normal sprite */
        asset_bytes = retro_vram_sprite_bytes(sheet->size, mode);
    }

    return asset_bytes * sheet->count;
}

uint16_t retro_vram_sheets_total_space(const vram_sheet_def_t **sheets, uint8_t mode)
{
    uint16_t total = 0;

    if (sheets == (const vram_sheet_def_t**)0) {
        return 0;
    }

    while (*sheets != (const vram_sheet_def_t*)0) {
        total += retro_vram_sheet_required_space(*sheets, mode);
        sheets++;
    }

    return total;
}

vram_error_t retro_vram_assets_validate_sheets(
    const vram_assets_t *assets,
    const vram_sheet_def_t **sheets,
    const vram_sheet_def_t **error_sheet,
    uint16_t *required,
    uint16_t *available)
{
    uint16_t tile_required = 0;
    uint16_t sprite_required = 0;
    uint16_t tile_avail, sprite_avail;
    const vram_sheet_def_t **p;

    if (error_sheet) *error_sheet = (const vram_sheet_def_t*)0;
    if (required) *required = 0;
    if (available) *available = 0;

    if (sheets == (const vram_sheet_def_t**)0) {
        return VRAM_OK;
    }

    /* Calculate space available */
    tile_avail = assets->tile_end - assets->tile_base;
    sprite_avail = assets->sprite_end - assets->sprite_base;

    /* Calculate space required, separated by type */
    for (p = sheets; *p != (const vram_sheet_def_t*)0; p++) {
        uint16_t space = retro_vram_sheet_required_space(*p, assets->mode);

        if ((*p)->type == VRAM_ASSET_TILE) {
            tile_required += space;
        } else {
            sprite_required += space;
        }
    }

    /* Check tile region */
    if (tile_required > tile_avail) {
        /* Find first tile sheet that overflows */
        uint16_t running = 0;
        for (p = sheets; *p != (const vram_sheet_def_t*)0; p++) {
            if ((*p)->type == VRAM_ASSET_TILE) {
                running += retro_vram_sheet_required_space(*p, assets->mode);
                if (running > tile_avail) {
                    if (error_sheet) *error_sheet = *p;
                    break;
                }
            }
        }
        if (required) *required = tile_required;
        if (available) *available = tile_avail;
        return VRAM_ERR_NO_SPACE;
    }

    /* Check sprite region */
    if (sprite_required > sprite_avail) {
        /* Find first sprite sheet that overflows */
        uint16_t running = 0;
        for (p = sheets; *p != (const vram_sheet_def_t*)0; p++) {
            if ((*p)->type != VRAM_ASSET_TILE) {
                running += retro_vram_sheet_required_space(*p, assets->mode);
                if (running > sprite_avail) {
                    if (error_sheet) *error_sheet = *p;
                    break;
                }
            }
        }
        if (required) *required = sprite_required;
        if (available) *available = sprite_avail;
        return VRAM_ERR_NO_SPACE;
    }

    return VRAM_OK;
}

uint8_t retro_vram_assets_loaded_count(const vram_assets_t *assets)
{
    uint8_t count = 0;
    uint8_t i;

    for (i = 0; i < assets->sheet_count; i++) {
        if (assets->sheets[i].loaded) {
            count++;
        }
    }

    return count;
}

void retro_vram_assets_debug_print(const vram_assets_t *assets)
{
    /* Printf-based debug output - requires stdio */
    (void)assets;
}
