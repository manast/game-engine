/*
 * Render Pipeline Implementation
 * 
 * See render_pipeline.h for API documentation.
 */

#include "retro/render_pipeline.h"
#include "retro/modex_sprite_blit.h"
#include "retro/projectile.h"
#include <string.h>

/*============================================================================
 * INTERNAL HELPERS
 *============================================================================*/

/* Compare function for sorting draw commands by layer (for qsort) */
static int compare_draw_by_layer(const void *a, const void *b)
{
    const retro_render_draw_cmd_t *da = (const retro_render_draw_cmd_t *)a;
    const retro_render_draw_cmd_t *db = (const retro_render_draw_cmd_t *)b;
    /* Can't access pipeline from here, so we store layer in sprite_idx high bits */
    /* Actually, we'll sort differently - see below */
    return 0;  /* Placeholder - we'll use insertion sort inline */
}

/* Simple insertion into sorted position by layer */
static void insert_draw_cmd_sorted(retro_render_pipeline_t *rp,
                                    const retro_render_draw_cmd_t *cmd,
                                    uint8_t layer)
{
    int i;
    int insert_pos = rp->draw_count;
    
    /* Find insertion point (maintain ascending layer order) */
    for (i = 0; i < rp->draw_count; i++) {
        uint8_t existing_layer = rp->sprites[rp->draw_queue[i].sprite_idx].layer;
        if (layer < existing_layer) {
            insert_pos = i;
            break;
        }
    }
    
    /* Shift commands to make room */
    for (i = rp->draw_count; i > insert_pos; i--) {
        rp->draw_queue[i] = rp->draw_queue[i - 1];
    }
    
    /* Insert new command */
    rp->draw_queue[insert_pos] = *cmd;
    rp->draw_count++;
}

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_render_pipeline_init(retro_render_pipeline_t *rp,
                                 retro_pageflip_t *pageflip,
                                 uint16_t screen_stride)
{
    memset(rp, 0, sizeof(*rp));
    rp->pageflip = pageflip;
    rp->screen_stride = screen_stride;
    rp->sprite_count = 0;
    rp->draw_count = 0;
    rp->tile_stream_fn = NULL;
    rp->tile_stream_user_data = NULL;
    
    /* Projectile pool not attached by default */
    rp->projectile_pool = NULL;
    rp->projectile_base_slot = -1;
    rp->projectile_max_count = 0;
}

/*============================================================================
 * SPRITE MANAGEMENT
 *============================================================================*/

int retro_render_pipeline_alloc_sprite(retro_render_pipeline_t *rp,
                                        uint16_t scratch_page0,
                                        uint16_t scratch_page1,
                                        uint8_t layer)
{
    int i;
    
    /* Find free slot */
    for (i = 0; i < RENDER_PIPELINE_MAX_SPRITES; i++) {
        if (!rp->sprites[i].active) {
            rp->sprites[i].page_state[0].vram_addr = 0;
            rp->sprites[i].page_state[0].scratch_addr = scratch_page0;
            rp->sprites[i].page_state[0].bg_saved = 0;
            rp->sprites[i].page_state[0].x_offset = 0;
            
            rp->sprites[i].page_state[1].vram_addr = 0;
            rp->sprites[i].page_state[1].scratch_addr = scratch_page1;
            rp->sprites[i].page_state[1].bg_saved = 0;
            rp->sprites[i].page_state[1].x_offset = 0;
            
            rp->sprites[i].layer = layer;
            rp->sprites[i].active = 1;
            
            if (i >= rp->sprite_count) {
                rp->sprite_count = i + 1;
            }
            
            return i;
        }
    }
    
    return -1;  /* Pool full */
}

void retro_render_pipeline_free_sprite(retro_render_pipeline_t *rp, int slot)
{
    if (slot >= 0 && slot < RENDER_PIPELINE_MAX_SPRITES) {
        rp->sprites[slot].active = 0;
    }
}

retro_render_sprite_t *retro_render_pipeline_get_sprite(retro_render_pipeline_t *rp,
                                                         int slot)
{
    if (slot >= 0 && slot < RENDER_PIPELINE_MAX_SPRITES && rp->sprites[slot].active) {
        return &rp->sprites[slot];
    }
    return NULL;
}

/*============================================================================
 * TILE STREAMING
 *============================================================================*/

void retro_render_pipeline_set_tile_streamer(retro_render_pipeline_t *rp,
                                              retro_tile_stream_fn fn,
                                              void *user_data)
{
    rp->tile_stream_fn = fn;
    rp->tile_stream_user_data = user_data;
}

/*============================================================================
 * FRAME RENDERING
 *============================================================================*/

void retro_render_pipeline_begin_frame(retro_render_pipeline_t *rp,
                                        int16_t scroll_x,
                                        int16_t scroll_y)
{
    rp->scroll_x = scroll_x;
    rp->scroll_y = scroll_y;
    /* Default: camera = scroll (for backwards compatibility) */
    rp->cam_x = scroll_x;
    rp->cam_y = scroll_y;
    rp->render_page = retro_pageflip_get_draw_page(rp->pageflip);
    rp->draw_count = 0;  /* Clear draw queue */
}

int retro_render_pipeline_queue_sprite(retro_render_pipeline_t *rp,
                                        int slot,
                                        int16_t screen_x,
                                        int16_t screen_y,
                                        retro_sprite_draw_fn draw_fn,
                                        void *user_data)
{
    uint16_t vram_addr;
    uint8_t x_offset;
    
    if (slot < 0 || slot >= RENDER_PIPELINE_MAX_SPRITES || !rp->sprites[slot].active) {
        return -1;
    }
    
    /* Calculate VRAM address and x_offset for auto-dispatch */
    vram_addr = retro_pageflip_calc_sprite_vram_ex(rp->pageflip, rp->render_page,
                                                    screen_x, screen_y,
                                                    rp->scroll_x, rp->scroll_y,
                                                    &x_offset);
    
    return retro_render_pipeline_queue_sprite_ex(rp, slot, vram_addr, x_offset,
                                                  draw_fn, user_data);
}

int retro_render_pipeline_queue_sprite_at(retro_render_pipeline_t *rp,
                                           int slot,
                                           uint16_t vram_addr,
                                           retro_sprite_draw_fn draw_fn,
                                           void *user_data)
{
    /* Backwards compatibility: assume aligned (x_offset=0) */
    return retro_render_pipeline_queue_sprite_ex(rp, slot, vram_addr, 0,
                                                  draw_fn, user_data);
}

int retro_render_pipeline_queue_sprite_ex(retro_render_pipeline_t *rp,
                                           int slot,
                                           uint16_t vram_addr,
                                           uint8_t x_offset,
                                           retro_sprite_draw_fn draw_fn,
                                           void *user_data)
{
    retro_render_draw_cmd_t cmd;
    
    if (slot < 0 || slot >= RENDER_PIPELINE_MAX_SPRITES || !rp->sprites[slot].active) {
        return -1;
    }
    
    if (rp->draw_count >= RENDER_PIPELINE_MAX_DRAWS) {
        return -1;  /* Queue full */
    }
    
    cmd.sprite_idx = (uint16_t)slot;
    cmd.vram_addr = vram_addr;
    cmd.x_offset = x_offset;
    cmd.use_ex_cb = 0;  /* Standard callback */
    cmd.restore_only = 0;
    cmd.draw_fn = draw_fn;
    cmd.draw_ex_fn = NULL;
    cmd.user_data = user_data;
    
    /* Insert sorted by layer */
    insert_draw_cmd_sorted(rp, &cmd, rp->sprites[slot].layer);
    
    return 0;
}

int retro_render_pipeline_queue_sprite_ext(retro_render_pipeline_t *rp,
                                            int slot,
                                            int16_t screen_x,
                                            int16_t screen_y,
                                            retro_sprite_draw_ex_fn draw_ex_fn,
                                            void *user_data)
{
    retro_render_draw_cmd_t cmd;
    uint16_t vram_addr;
    uint8_t x_offset;
    
    if (slot < 0 || slot >= RENDER_PIPELINE_MAX_SPRITES || !rp->sprites[slot].active) {
        return -1;
    }
    
    if (rp->draw_count >= RENDER_PIPELINE_MAX_DRAWS) {
        return -1;  /* Queue full */
    }
    
    /* Calculate VRAM address and x_offset for auto-dispatch */
    vram_addr = retro_pageflip_calc_sprite_vram_ex(rp->pageflip, rp->render_page,
                                                    screen_x, screen_y,
                                                    rp->scroll_x, rp->scroll_y,
                                                    &x_offset);
    
    cmd.sprite_idx = (uint16_t)slot;
    cmd.vram_addr = vram_addr;
    cmd.x_offset = x_offset;
    cmd.use_ex_cb = 1;  /* Extended callback with x_offset */
    cmd.restore_only = 0;
    cmd.draw_fn = NULL;
    cmd.draw_ex_fn = draw_ex_fn;
    cmd.user_data = user_data;
    
    /* Insert sorted by layer */
    insert_draw_cmd_sorted(rp, &cmd, rp->sprites[slot].layer);
    
    return 0;
}

/* Internal: Queue projectile with extended callback */
static int queue_projectile_sprite(retro_render_pipeline_t *rp,
                                    int slot,
                                    uint16_t vram_addr,
                                    uint8_t x_offset,
                                    retro_sprite_draw_ex_fn draw_fn,
                                    void *user_data)
{
    retro_render_draw_cmd_t cmd;
    
    if (slot < 0 || slot >= RENDER_PIPELINE_MAX_SPRITES || !rp->sprites[slot].active) {
        return -1;
    }
    
    if (rp->draw_count >= RENDER_PIPELINE_MAX_DRAWS) {
        return -1;  /* Queue full */
    }
    
    cmd.sprite_idx = (uint16_t)slot;
    cmd.vram_addr = vram_addr;
    cmd.x_offset = x_offset;
    cmd.use_ex_cb = 1;  /* Extended callback with x_offset */
    cmd.restore_only = 0;
    cmd.draw_fn = NULL;
    cmd.draw_ex_fn = draw_fn;
    cmd.user_data = user_data;
    
    /* Insert sorted by layer */
    insert_draw_cmd_sorted(rp, &cmd, rp->sprites[slot].layer);
    
    return 0;
}

void retro_render_pipeline_queue_restore(retro_render_pipeline_t *rp,
                                          int slot, int num_slots)
{
    int i;
    
    if (!rp || slot < 0 || slot + num_slots > RENDER_PIPELINE_MAX_SPRITES) {
        return;
    }
    
    /* Mark each slot for cleanup on BOTH pages over the next 2 frames.
     * This handles the page-flip case where a sprite was drawn on both pages
     * and needs its background restored on each. */
    for (i = 0; i < num_slots; i++) {
        int s = slot + i;
        retro_render_sprite_t *sprite = &rp->sprites[s];
        
        /* Set cleanup counter to 2 (one for each page) */
        sprite->pending_cleanup = 2;
    }
}

/*============================================================================
 * PIPELINE EXECUTION
 *============================================================================*/

void retro_render_pipeline_restore_all(retro_render_pipeline_t *rp)
{
    int i;
    int page = rp->render_page;
    
    /* First, handle restore-only entries from the draw queue.
     * These are sprites that were deactivated and need final cleanup. */
    for (i = 0; i < rp->draw_count; i++) {
        retro_render_draw_cmd_t *cmd = &rp->draw_queue[i];
        if (cmd->restore_only) {
            retro_render_sprite_t *sprite = &rp->sprites[cmd->sprite_idx];
            if (sprite->page_state[page].bg_saved) {
                modex_restore_bg_auto(
                    sprite->page_state[page].vram_addr,
                    sprite->page_state[page].scratch_addr,
                    sprite->page_state[page].x_offset,
                    rp->screen_stride);
                sprite->page_state[page].bg_saved = 0;
            }
        }
    }
    
    /* Then, restore all active sprites with saved backgrounds.
     * Order doesn't matter here since we're just erasing sprites -
     * no visual layering concerns during restore.
     * Auto-dispatch uses fast aligned routine when x_offset == 0. */
    for (i = rp->sprite_count - 1; i >= 0; i--) {
        retro_render_sprite_t *sprite = &rp->sprites[i];
        if (sprite->active && sprite->page_state[page].bg_saved) {
            modex_restore_bg_auto(
                sprite->page_state[page].vram_addr,
                sprite->page_state[page].scratch_addr,
                sprite->page_state[page].x_offset,
                rp->screen_stride);
            sprite->page_state[page].bg_saved = 0;
        }
    }
    
    /* Finally, handle sprites with pending cleanup from deactivation.
     * These were drawn on both pages and need background restored on each
     * page over 2 frames. ALWAYS decrement counter to ensure cleanup
     * completes in exactly 2 frames, even if one page had nothing saved. */
    for (i = 0; i < rp->sprite_count; i++) {
        retro_render_sprite_t *sprite = &rp->sprites[i];
        if (sprite->pending_cleanup > 0) {
            /* Restore background if saved on this page */
            if (sprite->page_state[page].bg_saved) {
                modex_restore_bg_auto(
                    sprite->page_state[page].vram_addr,
                    sprite->page_state[page].scratch_addr,
                    sprite->page_state[page].x_offset,
                    rp->screen_stride);
                sprite->page_state[page].bg_saved = 0;
            }
            /* Always decrement - ensures cleanup finishes in 2 frames */
            sprite->pending_cleanup--;
        }
    }
}

void retro_render_pipeline_stream_tiles(retro_render_pipeline_t *rp)
{
    int16_t last_scroll_x, last_scroll_y;
    
    if (!rp->tile_stream_fn) {
        return;
    }
    
    /* Get last scroll position for this page */
    retro_pageflip_get_page_scroll(rp->pageflip, rp->render_page,
                                    &last_scroll_x, &last_scroll_y);
    
    /* Stream tiles if scroll changed */
    if (rp->scroll_x != last_scroll_x || rp->scroll_y != last_scroll_y) {
        rp->tile_stream_fn(rp->render_page,
                           last_scroll_x, last_scroll_y,
                           rp->scroll_x, rp->scroll_y,
                           rp->tile_stream_user_data);
    }
}

void retro_render_pipeline_save_and_draw_all(retro_render_pipeline_t *rp)
{
    int i;
    int page = rp->render_page;
    
    /* CRITICAL: Save ALL backgrounds FIRST, before drawing ANY sprite.
     * This prevents overlapping sprites from capturing each other in their
     * background saves. For example: if flame overlaps player quadrants,
     * we must save both backgrounds before drawing either one.
     */
    
    /* Pass 1: SAVE all backgrounds (layer order for consistency).
     * Auto-dispatch uses fast aligned routine when x_offset == 0.
     * Skip restore_only entries - they're queued for cleanup only. */
    for (i = 0; i < rp->draw_count; i++) {
        retro_render_draw_cmd_t *cmd = &rp->draw_queue[i];
        retro_render_sprite_t *sprite = &rp->sprites[cmd->sprite_idx];
        
        if (cmd->restore_only) {
            continue;  /* Skip save for restore-only (deactivation cleanup) */
        }
        
        modex_save_bg_auto(
            cmd->vram_addr,
            sprite->page_state[page].scratch_addr,
            cmd->x_offset,
            rp->screen_stride);
        sprite->page_state[page].vram_addr = cmd->vram_addr;
        sprite->page_state[page].x_offset = cmd->x_offset;  /* Save for restore */
        sprite->page_state[page].bg_saved = 1;
    }
    
    /* Pass 2: DRAW all sprites (layer order - lower layers first).
     * Skip restore_only entries. */
    for (i = 0; i < rp->draw_count; i++) {
        retro_render_draw_cmd_t *cmd = &rp->draw_queue[i];
        
        if (cmd->restore_only) {
            continue;  /* Skip draw for restore-only (deactivation cleanup) */
        }
        
        if (cmd->use_ex_cb && cmd->draw_ex_fn) {
            /* Extended callback with x_offset for auto-dispatch */
            cmd->draw_ex_fn(cmd->vram_addr, cmd->x_offset, cmd->user_data);
        } else if (cmd->draw_fn) {
            /* Standard callback */
            cmd->draw_fn(cmd->vram_addr, cmd->user_data);
        }
    }
}

void retro_render_pipeline_flip(retro_render_pipeline_t *rp)
{
    retro_pageflip_flip(rp->pageflip, rp->scroll_x, rp->scroll_y);
}

/* Internal: Queue all active projectiles from the attached pool */
static void queue_projectiles(retro_render_pipeline_t *rp)
{
    retro_projectile_t *proj;
    int slot_idx;
    int pi;  /* loop index - C89 compatible */
    int16_t screen_x, screen_y;
    uint16_t vram_addr;
    uint8_t x_offset;
    int slot;
    
    if (!rp->projectile_pool) {
        return;
    }
    
    slot_idx = 0;
    
    /* Iterate projectile pool (C89-compatible, no RETRO_PROJECTILE_FOREACH) */
    for (pi = 0; pi < rp->projectile_pool->capacity; pi++) {
        proj = &rp->projectile_pool->projectiles[pi];
        if (!proj->active) {
            continue;
        }
        
        if (slot_idx >= rp->projectile_max_count) {
            break;  /* No more slots */
        }
        
        /* Convert world to screen coordinates */
        screen_x = proj->x - rp->cam_x;
        screen_y = proj->y - rp->cam_y;
        
        /* Check visibility (with margin for partially visible sprites) */
        if (screen_x >= -16 && screen_x < 320 &&
            screen_y >= -16 && screen_y < 200) {
            
            slot = rp->projectile_base_slot + slot_idx;
            
            /* Calculate VRAM address and x_offset */
            vram_addr = retro_pageflip_calc_sprite_vram_ex(
                rp->pageflip, rp->render_page,
                screen_x, screen_y,
                rp->scroll_x, rp->scroll_y,
                &x_offset);
            
            /* Queue with extended callback that receives x_offset */
            queue_projectile_sprite(
                rp, slot, vram_addr, x_offset,
                rp->projectile_draw_fn, (void *)proj);
            
            slot_idx++;
        }
    }
}

void retro_render_pipeline_end_frame(retro_render_pipeline_t *rp)
{
    /* Auto-queue projectiles if pool is attached */
    queue_projectiles(rp);
    
    /* Execute full pipeline in correct order */
    
    /* 1. RESTORE: Erase sprites from 2 frames ago */
    retro_render_pipeline_restore_all(rp);
    
    /* 2. STREAM: Draw new tiles if scroll changed */
    retro_render_pipeline_stream_tiles(rp);
    
    /* 3 & 4. SAVE + DRAW: Save backgrounds and draw sprites */
    retro_render_pipeline_save_and_draw_all(rp);
    
    /* 5. FLIP: Show the rendered page */
    retro_render_pipeline_flip(rp);
}

/*============================================================================
 * UTILITIES
 *============================================================================*/

int retro_render_pipeline_get_render_page(const retro_render_pipeline_t *rp)
{
    return rp->render_page;
}

uint16_t retro_render_pipeline_calc_vram(const retro_render_pipeline_t *rp,
                                          int16_t screen_x,
                                          int16_t screen_y)
{
    return retro_pageflip_calc_sprite_vram(rp->pageflip, rp->render_page,
                                            screen_x, screen_y,
                                            rp->scroll_x, rp->scroll_y);
}

/*============================================================================
 * PROJECTILE POOL INTEGRATION
 *============================================================================*/

int retro_render_pipeline_attach_projectiles(retro_render_pipeline_t *rp,
                                              const retro_projectile_attach_config_t *config)
{
    uint16_t i;
    int base_slot;
    int slot;
    
    if (!config || !config->pool || config->max_projectiles == 0) {
        return -1;
    }
    
    if (!config->scratch_page0 || !config->scratch_page1) {
        return -1;  /* Must provide scratch address arrays */
    }
    
    /* Allocate sprite slots for projectiles */
    base_slot = -1;
    for (i = 0; i < config->max_projectiles; i++) {
        slot = retro_render_pipeline_alloc_sprite(rp, 
                    config->scratch_page0[i], 
                    config->scratch_page1[i], 
                    config->layer);
        if (slot < 0) {
            /* Failed to allocate - roll back */
            while (i > 0) {
                i--;
                retro_render_pipeline_free_sprite(rp, base_slot + (int)i);
            }
            return -1;
        }
        
        if (i == 0) {
            base_slot = slot;
        }
    }
    
    /* Store configuration */
    rp->projectile_pool = config->pool;
    rp->projectile_sprite_cache = config->sprite_cache;
    rp->projectile_sprite_stride = config->sprite_stride;
    rp->projectile_draw_fn = config->draw_fn;
    rp->projectile_draw_user_data = config->draw_user_data;
    rp->projectile_layer = config->layer;
    rp->projectile_max_count = config->max_projectiles;
    rp->projectile_base_slot = base_slot;
    
    return 0;
}

void retro_render_pipeline_detach_projectiles(retro_render_pipeline_t *rp)
{
    int i;
    
    if (rp->projectile_base_slot < 0 || !rp->projectile_pool) {
        return;
    }
    
    /* Free all projectile sprite slots */
    for (i = 0; i < rp->projectile_max_count; i++) {
        retro_render_pipeline_free_sprite(rp, rp->projectile_base_slot + i);
    }
    
    /* Clear state */
    rp->projectile_pool = NULL;
    rp->projectile_base_slot = -1;
    rp->projectile_max_count = 0;
}

void retro_render_pipeline_set_camera(retro_render_pipeline_t *rp,
                                       int16_t cam_x, int16_t cam_y)
{
    rp->cam_x = cam_x;
    rp->cam_y = cam_y;
}

void retro_render_pipeline_begin_frame_ex(retro_render_pipeline_t *rp,
                                           int16_t scroll_x,
                                           int16_t scroll_y,
                                           int16_t cam_x,
                                           int16_t cam_y)
{
    retro_render_pipeline_begin_frame(rp, scroll_x, scroll_y);
    rp->cam_x = cam_x;
    rp->cam_y = cam_y;
}
