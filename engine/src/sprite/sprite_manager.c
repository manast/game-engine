/*
 * sprite_manager.c - Generic sprite manager implementation for Mode X
 * 
 * Handles batched sprite rendering with phased updates to minimize
 * visual artifacts (tearing, flicker).
 */

#include "retro/sprite_manager.h"
#include "retro/modex_sprite_blit.h"
#include <conio.h>

/* VGA port constants */
#define VGA_SEQ_INDEX   0x3C4
#define VGA_SEQ_DATA    0x3C5
#define VGA_GC_INDEX    0x3CE
#define VGA_GC_DATA     0x3CF

void retro_sprite_mgr_init(retro_sprite_mgr_t *mgr,
                           uint16_t screen_stride,
                           uint16_t scratch_base,
                           uint8_t aligned_mode)
{
    mgr->num_pending = 0;
    mgr->screen_stride = screen_stride;
    mgr->scratch_base = scratch_base;
    mgr->src_stride = screen_stride;  /* Default: same as screen */
    mgr->aligned_mode = aligned_mode;
    mgr->strided_mode = 0;  /* Default: packed storage */
}

void retro_sprite_mgr_set_strided(retro_sprite_mgr_t *mgr, 
                                   uint8_t strided, 
                                   uint16_t src_stride)
{
    mgr->strided_mode = strided;
    if (strided) {
        mgr->src_stride = src_stride;
    }
}

void retro_sprite_mgr_set_aligned(retro_sprite_mgr_t *mgr, uint8_t aligned)
{
    mgr->aligned_mode = aligned;
}

void retro_sprite_mgr_begin_frame(retro_sprite_mgr_t *mgr)
{
    mgr->num_pending = 0;
}

uint16_t retro_sprite_mgr_get_scratch(const retro_sprite_mgr_t *mgr, uint8_t sprite_index)
{
    if (mgr->aligned_mode) {
        return mgr->scratch_base + sprite_index * RETRO_SPRITE_MGR_SCRATCH_ALIGNED;
    } else {
        return mgr->scratch_base + sprite_index * RETRO_SPRITE_MGR_SCRATCH_PRECISE;
    }
}

void retro_sprite_mgr_queue_enter(retro_sprite_mgr_t *mgr,
                                  uint16_t new_screen,
                                  uint16_t sprite_src,
                                  uint8_t sprite_index,
                                  uint8_t x_offset,
                                  uint8_t flip_h)
{
    retro_sprite_update_t *u;
    
    if (mgr->num_pending >= RETRO_SPRITE_MGR_MAX_SPRITES) return;
    
    u = &mgr->updates[mgr->num_pending++];
    u->old_screen = 0;
    u->new_screen = new_screen;
    u->scratch = retro_sprite_mgr_get_scratch(mgr, sprite_index);
    u->sprite_src = sprite_src;
    u->new_x_offset = x_offset;
    u->has_old = 0;
    u->needs_restore_only = 0;
    u->flip_h = flip_h;
}

void retro_sprite_mgr_queue_move(retro_sprite_mgr_t *mgr,
                                 uint16_t old_screen,
                                 uint16_t new_screen,
                                 uint16_t sprite_src,
                                 uint8_t sprite_index,
                                 uint8_t x_offset,
                                 uint8_t flip_h)
{
    retro_sprite_update_t *u;
    
    if (mgr->num_pending >= RETRO_SPRITE_MGR_MAX_SPRITES) return;
    
    u = &mgr->updates[mgr->num_pending++];
    u->old_screen = old_screen;
    u->new_screen = new_screen;
    u->scratch = retro_sprite_mgr_get_scratch(mgr, sprite_index);
    u->sprite_src = sprite_src;
    u->new_x_offset = x_offset;
    u->has_old = 1;
    u->needs_restore_only = 0;
    u->flip_h = flip_h;
}

void retro_sprite_mgr_queue_exit(retro_sprite_mgr_t *mgr,
                                 uint16_t old_screen,
                                 uint8_t sprite_index)
{
    retro_sprite_update_t *u;
    
    if (mgr->num_pending >= RETRO_SPRITE_MGR_MAX_SPRITES) return;
    
    u = &mgr->updates[mgr->num_pending++];
    u->old_screen = old_screen;
    u->new_screen = 0;
    u->scratch = retro_sprite_mgr_get_scratch(mgr, sprite_index);
    u->sprite_src = 0;
    u->new_x_offset = 0;
    u->has_old = 1;
    u->needs_restore_only = 1;
}

/*
 * Execute using per-plane precise mode
 */
static void execute_precise(retro_sprite_mgr_t *mgr)
{
    uint8_t i, plane;
    uint16_t stride = mgr->screen_stride;
    
    /* Process ALL sprites for each plane before switching
     * This reduces plane switches from (12 × num_sprites) to just 4 total!
     */
    for (plane = 0; plane < 4; plane++) {
        /* Set plane for both read and write */
        modex_set_plane_read_write(plane);
        
        /* Phase 1: RESTORE all old backgrounds for this plane */
        for (i = 0; i < mgr->num_pending; i++) {
            if (mgr->updates[i].has_old) {
                modex_restore_bg_plane(mgr->updates[i].old_screen, 
                                       mgr->updates[i].scratch,
                                       stride);
            }
        }
        
        /* Phase 2: SAVE all new backgrounds for this plane */
        for (i = 0; i < mgr->num_pending; i++) {
            if (!mgr->updates[i].needs_restore_only) {
                modex_save_bg_plane(mgr->updates[i].new_screen,
                                    mgr->updates[i].scratch,
                                    stride);
            }
        }
        
        /* Phase 3: BLIT all sprites at new positions for this plane */
        for (i = 0; i < mgr->num_pending; i++) {
            if (!mgr->updates[i].needs_restore_only) {
                modex_sprite_blit_plane(mgr->updates[i].new_screen,
                                        mgr->updates[i].sprite_src,
                                        stride, 
                                        mgr->updates[i].new_x_offset,
                                        plane);
            }
        }
    }
    
    /* Restore all planes enabled */
    modex_restore_all_planes();
}

/*
 * Execute using 4-pixel aligned mode with Write Mode 1 latch copy
 * This is ~4x faster for backgrounds!
 * Supports both packed and strided storage modes.
 * Supports horizontal flip via mirror blitter.
 */
static void execute_aligned(retro_sprite_mgr_t *mgr)
{
    uint8_t i;
    uint16_t stride = mgr->screen_stride;
    uint16_t src_stride = mgr->src_stride;
    
    /* Set Write Mode 1 ONCE for all latch copies */
    modex_set_write_mode_1();
    
    /* Phase 1: RESTORE all old backgrounds */
    for (i = 0; i < mgr->num_pending; i++) {
        if (mgr->updates[i].has_old) {
            if (mgr->strided_mode) {
                modex_restore_bg_aligned_strided(mgr->updates[i].old_screen, 
                                                  mgr->updates[i].scratch,
                                                  stride, stride);
            } else {
                modex_latch_restore_4x16(mgr->updates[i].old_screen, 
                                         mgr->updates[i].scratch,
                                         stride);
            }
        }
    }
    
    /* Phase 2: SAVE all new backgrounds */
    for (i = 0; i < mgr->num_pending; i++) {
        if (!mgr->updates[i].needs_restore_only) {
            if (mgr->strided_mode) {
                modex_save_bg_aligned_strided(mgr->updates[i].new_screen,
                                               mgr->updates[i].scratch,
                                               stride, stride);
            } else {
                modex_latch_save_4x16(mgr->updates[i].new_screen,
                                      mgr->updates[i].scratch,
                                      stride);
            }
        }
    }
    
    /* Restore Write Mode 0 for sprite blitting */
    modex_restore_write_mode_0();
    
    /* Phase 3: BLIT sprites using optimized aligned blit
     * Select normal or mirror blitter based on flip_h flag */
    for (i = 0; i < mgr->num_pending; i++) {
        if (!mgr->updates[i].needs_restore_only) {
            if (mgr->strided_mode) {
                if (mgr->updates[i].flip_h) {
                    modex_sprite_blit_aligned_mirror_strided(
                        mgr->updates[i].new_screen,
                        mgr->updates[i].sprite_src,
                        stride, src_stride);
                } else {
                    modex_sprite_blit_aligned_strided(
                        mgr->updates[i].new_screen,
                        mgr->updates[i].sprite_src,
                        stride, src_stride);
                }
            } else {
                if (mgr->updates[i].flip_h) {
                    modex_sprite_blit_aligned_mirror(
                        mgr->updates[i].new_screen,
                        mgr->updates[i].sprite_src,
                        stride);
                } else {
                    modex_sprite_blit_aligned(
                        mgr->updates[i].new_screen,
                        mgr->updates[i].sprite_src,
                        stride);
                }
            }
        }
    }
}

void retro_sprite_mgr_execute(retro_sprite_mgr_t *mgr)
{
    if (mgr->num_pending == 0) return;
    
    if (mgr->aligned_mode) {
        execute_aligned(mgr);
    } else {
        execute_precise(mgr);
    }
}

uint8_t retro_sprite_mgr_get_pending_count(const retro_sprite_mgr_t *mgr)
{
    return mgr->num_pending;
}
