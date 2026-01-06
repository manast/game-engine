#ifndef RETRO_SPRITE_CACHE_H
#define RETRO_SPRITE_CACHE_H

#include "retro/base_types.h"

#define RETRO_SPRITE_MAX_PLANES 4
#define RETRO_SPRITE_MAX_PRESHIFTS 8

typedef struct RetroSpriteDescriptor {
    const uint8_t RETRO_FAR *mask;                 /* Precomputed AND mask per byte. */
    const uint8_t RETRO_FAR *planes[RETRO_SPRITE_MAX_PLANES];
    uint16_t width_pixels;
    uint16_t height_pixels;
    uint16_t stride_bytes;                        /* Bytes per row per plane. */
    uint8_t preshift;                             /* 0-7 horizontal preshift bucket. */
} RetroSpriteDescriptor;

typedef struct RetroSpriteHandle {
    int16_t slot_index;                           /* -1 means invalid. */
} RetroSpriteHandle;

typedef struct RetroSpriteCacheEntry {
    RetroSpriteDescriptor descriptor;
    uint32_t vram_offset;                         /* Offset into VGA memory once uploaded. */
    bool in_use;
    bool in_vram;
} RetroSpriteCacheEntry;

typedef struct RetroSpriteCacheConfig {
    uint16_t max_entries;
    uint32_t vram_budget_bytes;
    uint32_t staging_buffer_bytes;
} RetroSpriteCacheConfig;

bool retro_sprite_cache_init(const RetroSpriteCacheConfig *config);
void retro_sprite_cache_shutdown(void);
bool retro_sprite_cache_stage(const RetroSpriteDescriptor *desc, RetroSpriteHandle *out_handle);
const RetroSpriteCacheEntry *retro_sprite_cache_get(const RetroSpriteHandle *handle);
bool retro_sprite_cache_mark_uploaded(const RetroSpriteHandle *handle, uint32_t vram_offset);
void retro_sprite_cache_evict_all(void);

#endif /* RETRO_SPRITE_CACHE_H */
