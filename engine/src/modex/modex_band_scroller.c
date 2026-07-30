/*
 * modex_band_scroller.c - Configurable Mode X split-screen band scrolling
 */

#include <stdint.h>
#include <string.h>

#include "retro/modex_band_scroller.h"
#include "retro/modex_blit.h"

#define BAND_TILE_SIZE       16
#define BAND_TILE_ROW_BYTES   4
#define BAND_MAX_COLUMNS    256

static int32_t floor_div4(int32_t value)
{
    if (value >= 0) return value >> 2;
    return -(((-value) + 3) >> 2);
}

static uint16_t wrap_byte(int32_t value, uint16_t width)
{
    int32_t wrapped = value % width;

    if (wrapped < 0) wrapped += width;
    return (uint16_t)wrapped;
}

static uint16_t tile_source(const retro_modex_band_scroller_t *scroller,
                            const retro_modex_band_state_t *band,
                            uint8_t tile_row, int32_t world_byte)
{
    uint16_t strip_bytes = (uint16_t)(band->strip_columns * 4);
    uint16_t wrapped = wrap_byte(world_byte, strip_bytes);
    uint16_t tile_column = wrapped >> 2;
    uint16_t strip_index =
        (uint16_t)tile_row * band->strip_columns + tile_column;
    uint8_t tile_id = band->tile_strip[strip_index];
    uint16_t source;

    if (scroller->tile_offsets != (const uint16_t __far *)0) {
        source = scroller->tile_offsets[tile_id];
    } else {
        source = scroller->tile_cache_addr +
            (uint16_t)tile_id * scroller->tile_stride;
    }
    return source + (wrapped & 3);
}

static uint16_t tile_row_height(const retro_modex_band_state_t *band,
                                uint8_t tile_row)
{
    uint16_t consumed = (uint16_t)tile_row * BAND_TILE_SIZE;
    uint16_t remaining = band->height - consumed;

    return remaining < BAND_TILE_SIZE ? remaining : BAND_TILE_SIZE;
}

retro_modex_band_result_t retro_modex_band_scroller_init(
    retro_modex_band_scroller_t *scroller,
    const retro_modex_band_scroller_config_t *config)
{
    uint32_t total_height = 0;
    uint32_t last_address;
    uint16_t band_index;

    if (scroller == (retro_modex_band_scroller_t *)0 ||
        config == (const retro_modex_band_scroller_config_t *)0 ||
        config->bands == (const retro_modex_band_def_t __far *)0) {
        return RETRO_MODEX_BAND_ERROR_NULL;
    }
    if (config->band_count == 0 ||
        config->band_count > RETRO_MODEX_BAND_MAX_BANDS) {
        return RETRO_MODEX_BAND_ERROR_COUNT;
    }
    if (config->screen_stride < RETRO_MODEX_BAND_VISIBLE_BYTES) {
        return RETRO_MODEX_BAND_ERROR_LAYOUT;
    }
    if (config->tile_offsets == (const uint16_t __far *)0 &&
        config->tile_stride < BAND_TILE_SIZE * BAND_TILE_ROW_BYTES) {
        return RETRO_MODEX_BAND_ERROR_LAYOUT;
    }

    for (band_index = 0; band_index < config->band_count; band_index++) {
        const retro_modex_band_def_t __far *definition =
            &config->bands[band_index];
        uint16_t tile_rows;
        uint32_t tile_count;
        uint32_t strip_index;

        if (definition->height == 0 || (definition->height & 7) != 0) {
            return RETRO_MODEX_BAND_ERROR_HEIGHT;
        }
        total_height += definition->height;
        if (total_height > RETRO_MODEX_BAND_MAX_HEIGHT) {
            return RETRO_MODEX_BAND_ERROR_HEIGHT;
        }
        if (definition->tile_strip == (const uint8_t __far *)0 ||
            definition->strip_columns == 0 ||
            definition->strip_columns > BAND_MAX_COLUMNS) {
            return RETRO_MODEX_BAND_ERROR_STRIP;
        }
        if (definition->speed_pixels > RETRO_MODEX_BAND_MAX_SPEED) {
            return RETRO_MODEX_BAND_ERROR_SPEED;
        }

        tile_rows = (definition->height + BAND_TILE_SIZE - 1) /
            BAND_TILE_SIZE;
        tile_count = (uint32_t)tile_rows * definition->strip_columns;
        for (strip_index = 0; strip_index < tile_count; strip_index++) {
            uint8_t tile_id = definition->tile_strip[strip_index];
            uint32_t source;

            if (config->tile_offsets != (const uint16_t __far *)0) {
                source = config->tile_offsets[tile_id];
            } else {
                source = (uint32_t)config->tile_cache_addr +
                    (uint32_t)tile_id * config->tile_stride;
            }
            if (source + 63 > 0xFFFFUL) {
                return RETRO_MODEX_BAND_ERROR_LAYOUT;
            }
        }
    }

    last_address = (uint32_t)config->base_offset +
        (total_height - 1) * config->screen_stride +
        RETRO_MODEX_BAND_VISIBLE_BYTES - 1;
    if (last_address > 0xFFFFUL) {
        return RETRO_MODEX_BAND_ERROR_LAYOUT;
    }

    memset(scroller, 0, sizeof(*scroller));
    scroller->base_offset = config->base_offset;
    scroller->screen_stride = config->screen_stride;
    scroller->tile_cache_addr = config->tile_cache_addr;
    scroller->tile_stride = config->tile_stride;
    scroller->tile_offsets = config->tile_offsets;
    scroller->total_height = (uint16_t)total_height;
    scroller->band_count = (uint8_t)config->band_count;

    total_height = 0;
    for (band_index = 0; band_index < config->band_count; band_index++) {
        const retro_modex_band_def_t __far *definition =
            &config->bands[band_index];
        retro_modex_band_state_t *band = &scroller->bands[band_index];

        band->tile_strip = definition->tile_strip;
        band->base_offset = config->base_offset +
            (uint16_t)(total_height * config->screen_stride);
        band->height = definition->height;
        band->strip_columns = definition->strip_columns;
        band->tile_rows = (uint8_t)((definition->height +
            BAND_TILE_SIZE - 1) / BAND_TILE_SIZE);
        band->speed_pixels = (uint8_t)definition->speed_pixels;
        total_height += definition->height;
    }

    scroller->initialized = 1;
    return RETRO_MODEX_BAND_OK;
}

retro_modex_band_result_t retro_modex_band_scroller_draw_initial(
    retro_modex_band_scroller_t *scroller)
{
    uint16_t band_index;

    if (scroller == (retro_modex_band_scroller_t *)0) {
        return RETRO_MODEX_BAND_ERROR_NULL;
    }
    if (!scroller->initialized || scroller->prepared) {
        return RETRO_MODEX_BAND_ERROR_STATE;
    }

    for (band_index = 0; band_index < scroller->band_count; band_index++) {
        retro_modex_band_state_t *band = &scroller->bands[band_index];
        uint8_t tile_row;

        for (tile_row = 0; tile_row < band->tile_rows; tile_row++) {
            uint16_t rows = tile_row_height(band, tile_row);
            uint16_t x_byte;
            uint16_t count = 0;

            for (x_byte = 0;
                 x_byte < RETRO_MODEX_BAND_VISIBLE_BYTES; x_byte++) {
                retro_modex_band_edge_desc_t *descriptor =
                    &scroller->edge_descs[count++];

                descriptor->dest_offset = band->base_offset +
                    (uint16_t)tile_row * BAND_TILE_SIZE *
                        scroller->screen_stride + x_byte;
                descriptor->source_offset = tile_source(
                    scroller, band, tile_row, x_byte);
                descriptor->rows = rows;

                if (count == RETRO_MODEX_BAND_MAX_EDGE_DESCS) {
                    modex_band_stream_edges_batch(
                        (const retro_modex_band_edge_desc_t __far *)
                            scroller->edge_descs,
                        count, scroller->screen_stride);
                    count = 0;
                }
            }
            if (count != 0) {
                modex_band_stream_edges_batch(
                    (const retro_modex_band_edge_desc_t __far *)
                        scroller->edge_descs,
                    count, scroller->screen_stride);
            }
        }
    }

    scroller->edge_count = 0;
    return RETRO_MODEX_BAND_OK;
}

retro_modex_band_result_t retro_modex_band_scroller_prepare(
    retro_modex_band_scroller_t *scroller, int16_t direction)
{
    uint16_t band_index;

    if (scroller == (retro_modex_band_scroller_t *)0) {
        return RETRO_MODEX_BAND_ERROR_NULL;
    }
    if (!scroller->initialized) return RETRO_MODEX_BAND_ERROR_STATE;
    if (scroller->prepared) return RETRO_MODEX_BAND_ERROR_PENDING;
    if (direction < -1 || direction > 1) {
        return RETRO_MODEX_BAND_ERROR_DIRECTION;
    }
    if (direction == 0) return RETRO_MODEX_BAND_OK;

    scroller->shift_count = 0;
    scroller->edge_count = 0;
    scroller->pending_direction = (int8_t)direction;

    for (band_index = 0; band_index < scroller->band_count; band_index++) {
        retro_modex_band_state_t *band = &scroller->bands[band_index];
        int32_t exact_pixels = (int32_t)band->pixel_remainder +
            (int32_t)direction * band->speed_pixels;
        int16_t amount = (int16_t)floor_div4(exact_pixels);
        uint16_t amount_abs;
        uint16_t strip_bytes;
        uint16_t column;

        band->pixel_remainder = (uint8_t)(exact_pixels -
            (int32_t)amount * 4);
        if (amount == 0) continue;

        strip_bytes = (uint16_t)(band->strip_columns * 4);
        band->scroll_byte = wrap_byte(
            (int32_t)band->scroll_byte + amount, strip_bytes);

        scroller->shift_descs[scroller->shift_count].base_offset =
            band->base_offset;
        scroller->shift_descs[scroller->shift_count].rows = band->height;
        scroller->shift_descs[scroller->shift_count].amount = amount;
        scroller->shift_count++;

        amount_abs = amount > 0 ? (uint16_t)amount : (uint16_t)-amount;
        for (column = 0; column < amount_abs; column++) {
            int32_t world_byte;
            uint16_t dest_column;
            uint8_t tile_row;

            if (amount > 0) {
                world_byte = (int32_t)band->scroll_byte +
                    RETRO_MODEX_BAND_VISIBLE_BYTES - amount_abs + column;
                dest_column = RETRO_MODEX_BAND_VISIBLE_BYTES -
                    amount_abs + column;
            } else {
                world_byte = (int32_t)band->scroll_byte + column;
                dest_column = column;
            }

            for (tile_row = 0; tile_row < band->tile_rows; tile_row++) {
                retro_modex_band_edge_desc_t *descriptor;

                if (scroller->edge_count >=
                    RETRO_MODEX_BAND_MAX_EDGE_DESCS) {
                    return RETRO_MODEX_BAND_ERROR_LAYOUT;
                }
                descriptor = &scroller->edge_descs[scroller->edge_count++];
                descriptor->dest_offset = band->base_offset +
                    (uint16_t)tile_row * BAND_TILE_SIZE *
                        scroller->screen_stride + dest_column;
                descriptor->source_offset = tile_source(
                    scroller, band, tile_row, world_byte);
                descriptor->rows = tile_row_height(band, tile_row);
            }
        }
    }

    scroller->prepared = 1;
    return RETRO_MODEX_BAND_OK;
}

retro_modex_band_result_t retro_modex_band_scroller_apply(
    retro_modex_band_scroller_t *scroller)
{
    if (scroller == (retro_modex_band_scroller_t *)0) {
        return RETRO_MODEX_BAND_ERROR_NULL;
    }
    if (!scroller->initialized || !scroller->prepared) {
        return RETRO_MODEX_BAND_ERROR_STATE;
    }

    if (scroller->shift_count != 0) {
        modex_band_shift_batch(
            (const retro_modex_band_shift_desc_t __far *)
                scroller->shift_descs,
            scroller->shift_count, scroller->screen_stride);
    }
    if (scroller->edge_count != 0) {
        modex_band_stream_edges_batch(
            (const retro_modex_band_edge_desc_t __far *)
                scroller->edge_descs,
            scroller->edge_count, scroller->screen_stride);
    }

    scroller->prepared = 0;
    scroller->shift_count = 0;
    scroller->edge_count = 0;
    return RETRO_MODEX_BAND_OK;
}
