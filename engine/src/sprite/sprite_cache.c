#include <stdlib.h>
#include <string.h>

#include "retro/sprite_cache.h"

static RetroSpriteCacheConfig g_cache_cfg;
static RetroSpriteCacheEntry *g_entries = 0;
static uint16_t g_entry_count = 0;

bool retro_sprite_cache_init(const RetroSpriteCacheConfig *config)
{
    if (config == 0 || config->max_entries == 0) {
        return false;
    }

    retro_sprite_cache_shutdown();

    g_entry_count = config->max_entries;
    g_entries = (RetroSpriteCacheEntry *)malloc(sizeof(RetroSpriteCacheEntry) * g_entry_count);
    if (g_entries == 0) {
        g_entry_count = 0;
        return false;
    }

    memset(g_entries, 0, sizeof(RetroSpriteCacheEntry) * g_entry_count);
    g_cache_cfg = *config;
    return true;
}

void retro_sprite_cache_shutdown(void)
{
    if (g_entries != 0) {
        free(g_entries);
        g_entries = 0;
    }
    g_entry_count = 0;
    memset(&g_cache_cfg, 0, sizeof(g_cache_cfg));
}

static RetroSpriteCacheEntry *retro_sprite_cache_find_free(void)
{
    uint16_t i;
    for (i = 0; i < g_entry_count; ++i) {
        if (!g_entries[i].in_use) {
            return &g_entries[i];
        }
    }
    return 0;
}

bool retro_sprite_cache_stage(const RetroSpriteDescriptor *desc, RetroSpriteHandle *out_handle)
{
    RetroSpriteCacheEntry *entry;
    if (desc == 0 || out_handle == 0 || desc->width_pixels == 0 || desc->height_pixels == 0) {
        return false;
    }

    entry = retro_sprite_cache_find_free();
    if (entry == 0) {
        return false;
    }

    entry->descriptor = *desc;
    entry->vram_offset = 0;
    entry->in_use = true;
    entry->in_vram = false;

    out_handle->slot_index = (int16_t)(entry - g_entries);
    return true;
}

const RetroSpriteCacheEntry *retro_sprite_cache_get(const RetroSpriteHandle *handle)
{
    if (handle == 0 || handle->slot_index < 0 || handle->slot_index >= (int16_t)g_entry_count) {
        return 0;
    }
    if (g_entries == 0) {
        return 0;
    }
    if (!g_entries[handle->slot_index].in_use) {
        return 0;
    }
    return &g_entries[handle->slot_index];
}

bool retro_sprite_cache_mark_uploaded(const RetroSpriteHandle *handle, uint32_t vram_offset)
{
    RetroSpriteCacheEntry *entry;
    if (handle == 0 || g_entries == 0) {
        return false;
    }
    if (handle->slot_index < 0 || handle->slot_index >= (int16_t)g_entry_count) {
        return false;
    }

    entry = &g_entries[handle->slot_index];
    if (!entry->in_use) {
        return false;
    }

    entry->vram_offset = vram_offset;
    entry->in_vram = true;
    return true;
}

void retro_sprite_cache_evict_all(void)
{
    uint16_t i;
    if (g_entries == 0) {
        return;
    }
    for (i = 0; i < g_entry_count; ++i) {
        g_entries[i].in_use = false;
        g_entries[i].in_vram = false;
        g_entries[i].vram_offset = 0;
    }
}
