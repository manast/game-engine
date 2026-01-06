#include <stddef.h>

#include "retro/sprite_sheet.h"

static const uint8_t RETRO_FAR *retro_sheet_offset_ptr(const uint8_t RETRO_FAR *base,
                                                       uint32_t byte_offset)
{
    if (base == 0) {
        return 0;
    }
    return base + byte_offset;
}

static bool retro_sprite_sheet_validate(const RetroSpriteSheetSource *sheet,
                                        uint16_t frame_index)
{
    if (sheet == 0) {
        return false;
    }
    if (sheet->frame_width_pixels == 0 || sheet->frame_height_pixels == 0) {
        return false;
    }
    if (sheet->plane_row_stride_bytes == 0) {
        return false;
    }
    if (sheet->frame_count == 0) {
        return false;
    }
    if (frame_index >= sheet->frame_count) {
        return false;
    }
    return true;
}

bool retro_sprite_sheet_descriptor(const RetroSpriteSheetSource *sheet,
                                   uint16_t frame_index,
                                   RetroSpriteDescriptor *out_desc)
{
    uint32_t plane_frame_bytes;
    uint32_t mask_frame_bytes;
    uint32_t plane_offset;
    uint32_t mask_offset;
    uint8_t i;

    if (!retro_sprite_sheet_validate(sheet, frame_index) || out_desc == 0) {
        return false;
    }

    plane_frame_bytes = (uint32_t)sheet->plane_row_stride_bytes * (uint32_t)sheet->frame_height_pixels;

    if (sheet->mask_row_stride_bytes != 0) {
        mask_frame_bytes = (uint32_t)sheet->mask_row_stride_bytes * (uint32_t)sheet->frame_height_pixels;
    } else {
        mask_frame_bytes = plane_frame_bytes;
    }

    plane_offset = plane_frame_bytes * (uint32_t)frame_index;
    mask_offset = mask_frame_bytes * (uint32_t)frame_index;

    out_desc->mask = retro_sheet_offset_ptr(sheet->mask, mask_offset);
    for (i = 0; i < RETRO_SPRITE_MAX_PLANES; ++i) {
        out_desc->planes[i] = retro_sheet_offset_ptr(sheet->planes[i], plane_offset);
    }
    out_desc->width_pixels = sheet->frame_width_pixels;
    out_desc->height_pixels = sheet->frame_height_pixels;
    out_desc->stride_bytes = sheet->plane_row_stride_bytes;
    out_desc->preshift = sheet->preshift;
    return true;
}

bool retro_sprite_cache_stage_sheet_frame(const RetroSpriteSheetSource *sheet,
                                          uint16_t frame_index,
                                          RetroSpriteHandle *out_handle)
{
    RetroSpriteDescriptor desc;
    if (!retro_sprite_sheet_descriptor(sheet, frame_index, &desc)) {
        return false;
    }
    return retro_sprite_cache_stage(&desc, out_handle);
}
