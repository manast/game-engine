/**
 * Shared definitions for the low-level planar blitter.
 */
#ifndef RETRO_SPRITE_BLITTER_H
#define RETRO_SPRITE_BLITTER_H

#include "retro/base_types.h"
#include "retro/sprite_cache.h"

typedef struct RetroSpriteBlitCommand {
    uint16_t width_bytes;
    uint16_t height_lines;
    uint16_t dest_stride_bytes;
    uint16_t dest_segment;
    uint16_t dest_offset;
    const uint8_t RETRO_FAR *mask;
    const uint8_t RETRO_FAR *planes[RETRO_SPRITE_MAX_PLANES];
} RetroSpriteBlitCommand;

#if defined(__WATCOMC__)
#pragma aux retro_sprite_masked_blit_planar parm caller [] modify [ax bx cx dx si di es]
#endif
void retro_sprite_masked_blit_planar(const RetroSpriteBlitCommand *cmd);

#endif /* RETRO_SPRITE_BLITTER_H */
