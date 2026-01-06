#include <string.h>
#include <i86.h>
#include "retro/sprite_engine.h"
#include "retro/sprite_blitter.h"

static struct SpriteEngineState {
    RetroSpriteEngineConfig cfg;
    bool initialized;
    uint16_t frame_offset;
} g_engine_state = { {0}, false, 0 };

bool retro_sprite_engine_init(const RetroSpriteEngineConfig *engine_cfg,
                              const RetroSpriteCacheConfig *cache_cfg)
{
    if (engine_cfg == 0 || cache_cfg == 0) {
        return false;
    }
    if (engine_cfg->screen_width == 0 || engine_cfg->screen_height == 0) {
        return false;
    }
    if (!retro_sprite_cache_init(cache_cfg)) {
        return false;
    }

    g_engine_state.cfg = *engine_cfg;
    g_engine_state.initialized = true;
    g_engine_state.frame_offset = 0;
    return true;
}

void retro_sprite_engine_shutdown(void)
{
    retro_sprite_cache_shutdown();
    memset(&g_engine_state, 0, sizeof(g_engine_state));
}

bool retro_sprite_engine_begin_frame(uint16_t vram_page_offset)
{
    if (!g_engine_state.initialized) {
        return false;
    }
    g_engine_state.frame_offset = vram_page_offset;
    return true;
}

static uint32_t retro_sprite_compute_dest_offset(uint16_t x, uint16_t y)
{
    uint32_t offset = (uint32_t)y * (uint32_t)g_engine_state.cfg.bytes_per_scanline;
    offset += (uint32_t)(x >> 3); /* Each byte spans 8 pixels across a plane. */
    offset += g_engine_state.frame_offset;
    return offset;
}

bool retro_sprite_engine_draw_cached(const RetroSpriteHandle *handle,
                                     const RetroSpritePlacement *placement)
{
    const RetroSpriteCacheEntry *entry;
    static RetroSpriteBlitCommand cmd;
    uint32_t byte_offset;

    if (!g_engine_state.initialized || handle == 0 || placement == 0) {
        return false;
    }

    if ((placement->x & 7) != 0) {
        /* We currently require sprite data to be pre-shifted to byte boundaries. */
        return false;
    }

    entry = retro_sprite_cache_get(handle);
    if (entry == 0) {
        return false;
    }

    cmd.width_bytes = entry->descriptor.stride_bytes;
    cmd.height_lines = entry->descriptor.height_pixels;
    cmd.dest_stride_bytes = g_engine_state.cfg.bytes_per_scanline;
    byte_offset = retro_sprite_compute_dest_offset(placement->x, placement->y);
    
    /* VGA memory starts at A000:0000, use offset directly (works for first 64KB) */
    cmd.dest_segment = 0xA000;
    cmd.dest_offset = (uint16_t)byte_offset;
    cmd.mask = entry->descriptor.mask;
    memcpy(cmd.planes, entry->descriptor.planes, sizeof(cmd.planes));

    retro_sprite_masked_blit_planar(&cmd);
    return true;
}

void retro_sprite_engine_end_frame(void)
{
    /* Placeholder for page flipping, throttling, etc. */
}
