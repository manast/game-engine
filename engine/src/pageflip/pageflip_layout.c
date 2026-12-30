/*
 * Pure VRAM layout planning for dual-page vertical Mode X rooms.
 */

#include <string.h>
#include "retro/pageflip.h"
#include "retro/vram_cache.h"

static uint32_t pixels_to_bytes(uint16_t pixels)
{
    return ((uint32_t)pixels +
            RETRO_PAGEFLIP_MODEX_PIXELS_PER_BYTE - 1) /
           RETRO_PAGEFLIP_MODEX_PIXELS_PER_BYTE;
}

retro_pageflip_layout_error_t retro_pageflip_plan_vertical_room(
    const retro_pageflip_vertical_room_config_t *config,
    retro_pageflip_vertical_room_layout_t *layout)
{
    retro_vram_cache_t packing;
    uint32_t room_bytes;
    uint32_t viewport_bytes;
    uint32_t hud_bytes;
    uint32_t page_width;
    uint32_t max_page_width;
    uint32_t tile_columns;
    uint32_t scratch_allocations;
    uint32_t index;

    if (!config || !layout) return RETRO_PAGEFLIP_LAYOUT_INVALID_ARGUMENT;
    memset(layout, 0, sizeof(*layout));
    if (config->room_width_pixels == 0 ||
        config->viewport_width_pixels == 0 ||
        config->hud_width_pixels == 0 ||
        config->hud_height_rows >= RETRO_PAGEFLIP_VERTICAL_BUFFER_ROWS ||
        (config->tile_count != 0 &&
         (config->tile_width_bytes == 0 ||
          config->tile_height_rows == 0)) ||
        (config->scratch_slots != 0 &&
         (config->scratch_width_bytes == 0 ||
          config->scratch_height_rows == 0))) {
        return RETRO_PAGEFLIP_LAYOUT_INVALID_ARGUMENT;
    }

    room_bytes = pixels_to_bytes(config->room_width_pixels);
    viewport_bytes = pixels_to_bytes(config->viewport_width_pixels);
    hud_bytes = pixels_to_bytes(config->hud_width_pixels);
    if (hud_bytes >= RETRO_PAGEFLIP_VERTICAL_STRIDE) {
        return RETRO_PAGEFLIP_LAYOUT_INVALID_ARGUMENT;
    }

    page_width = room_bytes > viewport_bytes ? room_bytes : viewport_bytes;
    max_page_width =
        (RETRO_PAGEFLIP_VERTICAL_STRIDE - hud_bytes) /
        RETRO_PAGEFLIP_PAGE_COUNT;
    layout->max_room_width_pixels = (uint16_t)(
        max_page_width * RETRO_PAGEFLIP_MODEX_PIXELS_PER_BYTE);
    layout->page_width = (uint16_t)page_width;
    if (page_width > max_page_width) {
        return RETRO_PAGEFLIP_LAYOUT_ROOM_TOO_WIDE;
    }

    layout->cache_columns = (uint16_t)(
        RETRO_PAGEFLIP_VERTICAL_STRIDE -
        RETRO_PAGEFLIP_PAGE_COUNT * page_width);
    layout->cache_start_row = config->hud_height_rows;
    layout->page_col[0] = layout->cache_columns;
    layout->page_col[1] = (uint16_t)(
        layout->cache_columns + page_width);
    layout->cache_bytes =
        (uint32_t)layout->cache_columns *
        (RETRO_PAGEFLIP_VERTICAL_BUFFER_ROWS - config->hud_height_rows);
    layout->hud_hidden_bytes =
        (uint32_t)(layout->cache_columns - hud_bytes) *
        config->hud_height_rows;
    layout->total_cache_bytes =
        layout->cache_bytes + layout->hud_hidden_bytes;

    tile_columns = (uint32_t)config->tile_count *
                   config->tile_width_bytes;
    layout->tile_bytes = tile_columns * config->tile_height_rows;
    scratch_allocations = (uint32_t)config->scratch_slots *
                          RETRO_PAGEFLIP_PAGE_COUNT;
    layout->scratch_bytes = scratch_allocations *
                            config->scratch_width_bytes *
                            config->scratch_height_rows;
    layout->required_bytes = layout->tile_bytes + layout->scratch_bytes;
    layout->free_bytes = layout->required_bytes <= layout->cache_bytes
        ? layout->cache_bytes - layout->required_bytes : 0;

    if (tile_columns > layout->cache_columns || tile_columns > 255UL ||
        (config->scratch_slots != 0 &&
         config->scratch_width_bytes > layout->cache_columns)) {
        return RETRO_PAGEFLIP_LAYOUT_ASSET_TOO_WIDE;
    }
    if (layout->required_bytes > layout->cache_bytes) {
        return RETRO_PAGEFLIP_LAYOUT_OUT_OF_VRAM;
    }

    retro_vram_cache_init_region(
        &packing, RETRO_PAGEFLIP_VERTICAL_STRIDE,
        0, layout->cache_columns, config->hud_height_rows,
        RETRO_PAGEFLIP_VERTICAL_BUFFER_ROWS);
    if (config->tile_count != 0 &&
        retro_vram_cache_alloc(
            &packing, (uint8_t)tile_columns,
            config->tile_height_rows) == VRAM_CACHE_INVALID) {
        return RETRO_PAGEFLIP_LAYOUT_OUT_OF_VRAM;
    }
    for (index = 0; index < scratch_allocations; index++) {
        if (retro_vram_cache_alloc(
                &packing, config->scratch_width_bytes,
                config->scratch_height_rows) == VRAM_CACHE_INVALID) {
            return RETRO_PAGEFLIP_LAYOUT_OUT_OF_VRAM;
        }
    }
    layout->cache_end_row = (uint16_t)(
        packing.cur_row + packing.row_height);
    return RETRO_PAGEFLIP_LAYOUT_OK;
}
