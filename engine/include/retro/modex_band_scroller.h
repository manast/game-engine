/*
 * modex_band_scroller.h - Configurable Mode X split-screen band scrolling
 *
 * Manages one to four horizontally scrolling bands in a fixed 320-pixel-wide
 * VRAM region. Band heights are multiples of 8 pixels and may total at most
 * 200 pixels. Each band repeats a row-major strip of packed 16x16 tile IDs.
 */

#ifndef RETRO_MODEX_BAND_SCROLLER_H
#define RETRO_MODEX_BAND_SCROLLER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RETRO_MODEX_BAND_MAX_BANDS        4
#define RETRO_MODEX_BAND_MAX_HEIGHT       200
#define RETRO_MODEX_BAND_VISIBLE_BYTES    80
#define RETRO_MODEX_BAND_MAX_SPEED        16
#define RETRO_MODEX_BAND_MAX_EDGE_DESCS   64

typedef enum {
    RETRO_MODEX_BAND_OK = 0,
    RETRO_MODEX_BAND_ERROR_NULL = -1,
    RETRO_MODEX_BAND_ERROR_COUNT = -2,
    RETRO_MODEX_BAND_ERROR_HEIGHT = -3,
    RETRO_MODEX_BAND_ERROR_STRIP = -4,
    RETRO_MODEX_BAND_ERROR_SPEED = -5,
    RETRO_MODEX_BAND_ERROR_LAYOUT = -6,
    RETRO_MODEX_BAND_ERROR_DIRECTION = -7,
    RETRO_MODEX_BAND_ERROR_PENDING = -8,
    RETRO_MODEX_BAND_ERROR_STATE = -9
} retro_modex_band_result_t;

/*
 * One repeating band definition.
 *
 * tile_strip is row-major. Each row contains strip_columns tile IDs, and the
 * number of rows is ceil(height / 16). An 8-pixel final row uses the upper
 * half of its source tiles.
 *
 * speed_pixels is the average number of screen pixels moved by each nonzero
 * prepare call. Mode X can physically copy only 4-pixel address units, so
 * rates not divisible by four are distributed over successive updates.
 */
typedef struct {
    uint16_t height;
    uint16_t speed_pixels;
    uint16_t strip_columns;
    const uint8_t __far *tile_strip;
} retro_modex_band_def_t;

typedef struct {
    uint16_t base_offset;
    uint16_t screen_stride;
    uint16_t tile_cache_addr;
    uint16_t tile_stride;
    const uint16_t __far *tile_offsets;
    uint16_t band_count;
    const retro_modex_band_def_t __far *bands;
} retro_modex_band_scroller_config_t;

/* Internal descriptors are public only so the context can be statically sized. */
typedef struct {
    uint16_t base_offset;
    uint16_t rows;
    int16_t amount;
} retro_modex_band_shift_desc_t;

typedef struct {
    uint16_t dest_offset;
    uint16_t source_offset;
    uint16_t rows;
} retro_modex_band_edge_desc_t;

typedef struct {
    const uint8_t __far *tile_strip;
    uint16_t base_offset;
    uint16_t height;
    uint16_t strip_columns;
    uint16_t scroll_byte;
    uint8_t tile_rows;
    uint8_t speed_pixels;
    uint8_t pixel_remainder;
} retro_modex_band_state_t;

typedef struct {
    uint16_t base_offset;
    uint16_t screen_stride;
    uint16_t tile_cache_addr;
    uint16_t tile_stride;
    const uint16_t __far *tile_offsets;
    uint16_t total_height;
    uint8_t band_count;
    uint8_t initialized;
    int8_t pending_direction;
    uint8_t prepared;
    uint8_t shift_count;
    uint8_t edge_count;
    retro_modex_band_state_t bands[RETRO_MODEX_BAND_MAX_BANDS];
    retro_modex_band_shift_desc_t
        shift_descs[RETRO_MODEX_BAND_MAX_BANDS];
    retro_modex_band_edge_desc_t
        edge_descs[RETRO_MODEX_BAND_MAX_EDGE_DESCS];
} retro_modex_band_scroller_t;

/* Validate and copy a band layout. This function does not touch VGA state. */
retro_modex_band_result_t retro_modex_band_scroller_init(
    retro_modex_band_scroller_t *scroller,
    const retro_modex_band_scroller_config_t *config);

/* Draw the complete initial 320-pixel-wide contents into the configured VRAM. */
retro_modex_band_result_t retro_modex_band_scroller_draw_initial(
    retro_modex_band_scroller_t *scroller);

/*
 * Advance cadence and prepare edge descriptors before VBlank.
 * direction=1 moves pixels left; direction=-1 moves pixels right; zero is a
 * no-op. Call apply() later during VBlank when this returns success.
 */
retro_modex_band_result_t retro_modex_band_scroller_prepare(
    retro_modex_band_scroller_t *scroller, int16_t direction);

/* Execute one batched shift session and one batched edge-stream session. */
retro_modex_band_result_t retro_modex_band_scroller_apply(
    retro_modex_band_scroller_t *scroller);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_MODEX_BAND_SCROLLER_H */
