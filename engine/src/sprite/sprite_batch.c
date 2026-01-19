/**
 * @file sprite_batch.c
 * @brief Batch sprite renderer implementation - minimizes VGA register switches
 * 
 * This module executes sprite operations in an optimized order:
 * 1. All restores (Write Mode 1, all planes simultaneously)
 * 2. All saves (Write Mode 1, all planes simultaneously)  
 * 3. All draws per-plane (one Map Mask switch per plane, process all sprites)
 * 
 * The per-plane draw approach reduces Map Mask switches from N×4 to just 4,
 * where N is the number of sprites. For 10 sprites, that's 40→4 = 10× fewer!
 */

#include <retro/sprite_batch.h>
#include <retro/modex_blit.h>
#include <retro/modex_sprite_blit.h>
#include <string.h>

/*============================================================================
 * TEMPORARY DESCRIPTOR ARRAYS
 * 
 * These hold the packed descriptors for the ASM batch routines.
 * We build them from the full sprite_batch_entry_t array, filtering by flags.
 *============================================================================*/
#define MAX_BATCH_DESC 64

/* Static descriptor buffers - avoid malloc in DOS */
static retro_batch_draw_desc_t g_draw_descs[MAX_BATCH_DESC];
static retro_batch_bg_desc_t g_restore_descs[MAX_BATCH_DESC];
static retro_batch_bg_desc_t g_save_descs[MAX_BATCH_DESC];

/*============================================================================
 * API: Initialize batch
 *============================================================================*/
void retro_sprite_batch_init(retro_sprite_batch_t *batch,
                              retro_sprite_batch_entry_t *buffer,
                              uint16_t capacity,
                              uint16_t stride)
{
    batch->entries = buffer;
    batch->count = 0;
    batch->capacity = capacity;
    batch->stride = stride;
}

/*============================================================================
 * API: Clear batch for new frame
 *============================================================================*/
void retro_sprite_batch_clear(retro_sprite_batch_t *batch)
{
    batch->count = 0;
}

/*============================================================================
 * API: Add sprite to batch
 *============================================================================*/
int retro_sprite_batch_add(retro_sprite_batch_t *batch,
                            uint16_t old_vram,
                            uint16_t new_vram,
                            uint16_t scratch,
                            uint16_t sprite_cache,
                            uint8_t flags)
{
    retro_sprite_batch_entry_t *entry;
    
    if (batch->count >= batch->capacity) {
        return 0;
    }
    
    entry = &batch->entries[batch->count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->scratch = scratch;
    entry->sprite_cache = sprite_cache;
    entry->flags = flags;
    entry->sprite_type = SPRITE_TYPE_NORMAL;
    
    return 1;
}

/*============================================================================
 * API: Add mirrored sprite to batch
 *============================================================================*/
int retro_sprite_batch_add_mirror(retro_sprite_batch_t *batch,
                                   uint16_t old_vram,
                                   uint16_t new_vram,
                                   uint16_t scratch,
                                   uint16_t sprite_cache,
                                   uint8_t flags)
{
    retro_sprite_batch_entry_t *entry;
    
    if (batch->count >= batch->capacity) {
        return 0;
    }
    
    entry = &batch->entries[batch->count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->scratch = scratch;
    entry->sprite_cache = sprite_cache;
    entry->flags = flags;
    entry->sprite_type = SPRITE_TYPE_MIRROR;
    
    return 1;
}

/*============================================================================
 * API: Execute batch - OPTIMIZED per-plane processing
 * 
 * Execution order:
 * 1. Build restore descriptor list → ASM batch restore (Write Mode 1)
 * 2. Build save descriptor list → ASM batch save (Write Mode 1)
 * 3. For each plane 0-3:
 *    - Build draw descriptor list → ASM batch draw for that plane
 * 
 * For mirrored sprites, we fall back to individual blitter calls since
 * the mirror blitter has different logic.
 *============================================================================*/
void retro_sprite_batch_execute(retro_sprite_batch_t *batch)
{
    uint16_t i;
    uint16_t stride = batch->stride;
    uint16_t restore_count = 0;
    uint16_t save_count = 0;
    uint16_t draw_count = 0;
    uint16_t mirror_count = 0;
    
    if (batch->count == 0) {
        return;
    }
    
    /*------------------------------------------------------------------------
     * SINGLE PASS: Build all descriptor lists simultaneously
     *------------------------------------------------------------------------*/
    for (i = 0; i < batch->count; i++) {
        retro_sprite_batch_entry_t *e = &batch->entries[i];
        uint8_t flags = e->flags;
        
        if ((flags & BATCH_RESTORE) && restore_count < MAX_BATCH_DESC) {
            g_restore_descs[restore_count].screen_vram = e->old_vram;
            g_restore_descs[restore_count].scratch_vram = e->scratch;
            restore_count++;
        }
        
        if ((flags & BATCH_SAVE) && save_count < MAX_BATCH_DESC) {
            g_save_descs[save_count].screen_vram = e->new_vram;
            g_save_descs[save_count].scratch_vram = e->scratch;
            save_count++;
        }
        
        if (flags & BATCH_DRAW) {
            if (e->sprite_type == SPRITE_TYPE_NORMAL && draw_count < MAX_BATCH_DESC) {
                g_draw_descs[draw_count].dest_vram = e->new_vram;
                g_draw_descs[draw_count].src_vram = e->sprite_cache;
                draw_count++;
            } else if (e->sprite_type == SPRITE_TYPE_MIRROR) {
                mirror_count++;
            }
        }
    }
    
    /*------------------------------------------------------------------------
     * PHASE 1 & 2: Combined restore+save (single Write Mode 1 setup)
     *------------------------------------------------------------------------*/
    if (restore_count > 0 || save_count > 0) {
        modex_batch_restore_save_bg(
            (retro_batch_bg_desc_t __far *)g_restore_descs, restore_count,
            (retro_batch_bg_desc_t __far *)g_save_descs, save_count,
            stride, stride);
    }
    
    /*------------------------------------------------------------------------
     * PHASE 3: Batch draw normal sprites
     *------------------------------------------------------------------------*/
    if (draw_count > 0) {
        modex_batch_draw_all_planes(
            (retro_batch_draw_desc_t __far *)g_draw_descs,
            draw_count, stride, stride);
    }
    
    /*------------------------------------------------------------------------
     * PHASE 4: Individual draw for mirrored sprites (if any)
     *------------------------------------------------------------------------*/
    if (mirror_count > 0) {
        for (i = 0; i < batch->count; i++) {
            retro_sprite_batch_entry_t *e = &batch->entries[i];
            if ((e->flags & BATCH_DRAW) && e->sprite_type == SPRITE_TYPE_MIRROR) {
                modex_sprite_blit_aligned_mirror_strided(e->new_vram,
                                                          e->sprite_cache,
                                                          stride, stride);
            }
        }
    }
}
