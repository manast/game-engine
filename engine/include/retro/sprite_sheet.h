#ifndef RETRO_SPRITE_SHEET_H
#define RETRO_SPRITE_SHEET_H

#include "retro/sprite_cache.h"

typedef struct RetroSpriteSheetSource {
    const uint8_t RETRO_FAR *mask;                 /* Contiguous mask data for all frames. */
    const uint8_t RETRO_FAR *planes[RETRO_SPRITE_MAX_PLANES];
    uint16_t frame_width_pixels;
    uint16_t frame_height_pixels;
    uint16_t plane_row_stride_bytes;              /* Bytes per row per plane. */
    uint16_t mask_row_stride_bytes;               /* Defaults to plane stride if zero. */
    uint16_t frame_count;
    uint8_t preshift;                             /* Shared preshift bucket for this sheet. */
} RetroSpriteSheetSource;

bool retro_sprite_sheet_descriptor(const RetroSpriteSheetSource *sheet,
                                   uint16_t frame_index,
                                   RetroSpriteDescriptor *out_desc);

bool retro_sprite_cache_stage_sheet_frame(const RetroSpriteSheetSource *sheet,
                                          uint16_t frame_index,
                                          RetroSpriteHandle *out_handle);

#endif /* RETRO_SPRITE_SHEET_H */
