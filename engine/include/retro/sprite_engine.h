#ifndef RETRO_SPRITE_ENGINE_H
#define RETRO_SPRITE_ENGINE_H

#include "retro/base_types.h"
#include "retro/sprite_cache.h"

typedef struct RetroSpriteEngineConfig {
    uint16_t screen_width;
    uint16_t screen_height;
    uint16_t bytes_per_scanline;
    uint32_t vram_bytes;              /* Total VRAM budget we are allowed to touch (<= 256 KiB). */
    uint16_t invisible_margin_pixels; /* Slack reserved for bidirectional scrolling. */
    uintptr_t frontbuffer_segment;    /* Typically 0xA000. */
    uintptr_t backbuffer_segment;     /* Optional off-screen page for double buffering. */
} RetroSpriteEngineConfig;

typedef struct RetroSpritePlacement {
    uint16_t x;
    uint16_t y;
} RetroSpritePlacement;

bool retro_sprite_engine_init(const RetroSpriteEngineConfig *engine_cfg,
                              const RetroSpriteCacheConfig *cache_cfg);
void retro_sprite_engine_shutdown(void);

bool retro_sprite_engine_begin_frame(uint16_t vram_page_offset);
bool retro_sprite_engine_draw_cached(const RetroSpriteHandle *handle,
                                     const RetroSpritePlacement *placement);
void retro_sprite_engine_end_frame(void);

#endif /* RETRO_SPRITE_ENGINE_H */
