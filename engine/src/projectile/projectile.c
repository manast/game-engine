/**
 * @file projectile.c
 * @brief Projectile pool implementation
 */

#include <retro/projectile.h>
#include <retro/modex_tilemap.h>
#include <retro/modex_sprite_blit.h>
#include <retro/sprite_batch.h>
#include <string.h>

/* Screen dimensions for visibility check */
#define SCREEN_WIDTH  320
#define SCREEN_HEIGHT 200

/* Scratch buffer stride for 16x16 sprites (4 bytes × 16 rows) */
#define SCRATCH_STRIDE_16x16 64

/*---------------------------------------------------------------------------
 * Visibility check
 *---------------------------------------------------------------------------*/
static int projectile_is_visible(const retro_projectile_t *p, 
                                  int16_t cam_x, int16_t cam_y)
{
    int16_t screen_x = p->x - cam_x;
    int16_t screen_y = p->y - cam_y;
    
    /* Check if any part of 16x16 sprite is on screen */
    return (screen_x > -16 && screen_x < SCREEN_WIDTH &&
            screen_y > -16 && screen_y < SCREEN_HEIGHT);
}

/*---------------------------------------------------------------------------
 * Off-screen despawn check (with margin)
 *---------------------------------------------------------------------------*/
static int projectile_should_despawn(const retro_projectile_t *p,
                                      int16_t cam_x, int16_t cam_y,
                                      int16_t margin)
{
    int16_t screen_x = p->x - cam_x;
    int16_t screen_y = p->y - cam_y;
    
    /* Despawn if far off screen */
    return (screen_x < -margin || screen_x > SCREEN_WIDTH + margin ||
            screen_y < -margin || screen_y > SCREEN_HEIGHT + margin);
}

/*---------------------------------------------------------------------------
 * Pool initialization
 *---------------------------------------------------------------------------*/
int retro_projectile_pool_init(retro_projectile_pool_t *pool,
                                const retro_projectile_pool_config_t *config)
{
    int i;
    uint16_t scratch_slot_size;
    
    if (!pool || !config) return -1;
    if (config->capacity > RETRO_PROJECTILE_MAX) return -1;
    if (config->capacity == 0) return -1;
    
    /* Clear all projectiles */
    memset(pool->projectiles, 0, sizeof(pool->projectiles));
    
    /* Store config */
    pool->capacity = config->capacity;
    pool->active_count = 0;
    pool->scratch_base = config->scratch_base;
    pool->sprite_cache = config->sprite_cache;
    pool->sprite_stride = config->sprite_stride;
    pool->screen_stride = config->screen_stride;
    pool->despawn_margin = config->despawn_margin > 0 ? config->despawn_margin : 32;
    pool->strided_mode = config->strided_mode;
    pool->src_stride = config->src_stride > 0 ? config->src_stride : config->screen_stride;
    
    /* For strided mode, scratch slots are 4 bytes apart HORIZONTALLY.
     * The scratch area uses screen_stride between rows, so each 16x16 sprite
     * occupies 4 bytes horizontally × 16 rows at screen_stride spacing.
     * For packed mode, scratch slots are 64 bytes (4 bytes × 16 rows packed).
     * 
     * In strided mode, scratch_addr is just the horizontal offset within row 0
     * of the scratch region. The blitter will use src_stride for row spacing. */
    scratch_slot_size = pool->strided_mode ? 4 : SCRATCH_STRIDE_16x16;
    pool->scratch_stride = SCRATCH_STRIDE_16x16;
    
    /* Pre-assign scratch addresses to each slot */
    for (i = 0; i < config->capacity; i++) {
        pool->projectiles[i].scratch_addr = config->scratch_base + (i * scratch_slot_size);
    }
    
    return 0;
}

/*---------------------------------------------------------------------------
 * Fire a new projectile
 *---------------------------------------------------------------------------*/
retro_projectile_t *retro_projectile_fire(retro_projectile_pool_t *pool,
                                           int16_t x, int16_t y,
                                           int16_t vx, int16_t vy,
                                           uint8_t type)
{
    return retro_projectile_fire_ex(pool, x, y, vx, vy, type, 0, 0, 0);
}

retro_projectile_t *retro_projectile_fire_ex(retro_projectile_pool_t *pool,
                                              int16_t x, int16_t y,
                                              int16_t vx, int16_t vy,
                                              uint8_t type, uint8_t flags,
                                              uint16_t lifetime, uint16_t user_data)
{
    int i;
    retro_projectile_t *p;
    
    if (!pool) return NULL;
    
    /* Find an inactive slot */
    for (i = 0; i < pool->capacity; i++) {
        p = &pool->projectiles[i];
        if (!p->active) {
            /* Initialize projectile */
            p->x = x;
            p->y = y;
            p->vx = vx;
            p->vy = vy;
            p->type = type;
            p->flags = flags;
            p->lifetime = lifetime;
            p->user_data = user_data;
            p->active = 1;
            p->was_visible = 0;
            p->vram_addr = 0;
            /* scratch_addr already set in init */
            
            pool->active_count++;
            return p;
        }
    }
    
    /* Pool full */
    return NULL;
}

/*---------------------------------------------------------------------------
 * Despawn a projectile
 *---------------------------------------------------------------------------*/
void retro_projectile_despawn(retro_projectile_pool_t *pool, retro_projectile_t *proj)
{
    if (!pool || !proj) return;
    if (!proj->active) return;
    
    proj->active = 0;
    pool->active_count--;
}

/*---------------------------------------------------------------------------
 * Update all projectiles (movement, lifetime, bounds)
 *---------------------------------------------------------------------------*/
void retro_projectile_pool_update(retro_projectile_pool_t *pool,
                                   int16_t cam_x, int16_t cam_y)
{
    int i;
    retro_projectile_t *p;
    
    if (!pool) return;
    
    for (i = 0; i < pool->capacity; i++) {
        p = &pool->projectiles[i];
        if (!p->active) continue;
        
        /* Apply velocity */
        p->x += p->vx;
        p->y += p->vy;
        
        /* Apply gravity if flagged */
        if (p->flags & PROJ_FLAG_GRAVITY) {
            p->vy += 1;  /* Simple gravity: 1 pixel/frame^2 */
        }
        
        /* Check lifetime */
        if (p->lifetime > 0) {
            p->lifetime--;
            if (p->lifetime == 0) {
                retro_projectile_despawn(pool, p);
                continue;
            }
        }
        
        /* Check off-screen despawn */
        if (projectile_should_despawn(p, cam_x, cam_y, pool->despawn_margin)) {
            retro_projectile_despawn(pool, p);
        }
    }
}

/*---------------------------------------------------------------------------
 * 3-Phase render all projectiles
 * Note: This standalone function doesn't handle tile streaming interaction.
 * For proper scrolling integration, use the separate phase functions and
 * pass tiles_streamed to retro_projectile_pool_restore().
 *---------------------------------------------------------------------------*/
void retro_projectile_pool_render(retro_projectile_pool_t *pool,
                                   retro_modex_tilemap_t *tilemap,
                                   int16_t cam_x, int16_t cam_y)
{
    int i;
    retro_projectile_t *p;
    uint8_t x_offset;
    uint16_t sprite_src;
    int visible;
    uint8_t tiles_streamed;
    
    if (!pool || !tilemap) return;
    
    /* Check if tiles were streamed */
    tiles_streamed = retro_modex_tilemap_tiles_streamed(tilemap);
    
    /* ===== PHASE 1: RESTORE ALL OLD BACKGROUNDS ===== */
    /* Skip if tiles were streamed - fresh tiles are the new "background" */
    if (!tiles_streamed) {
        for (i = 0; i < pool->capacity; i++) {
            p = &pool->projectiles[i];
            if (p->was_visible) {
                modex_restore_bg_aligned(p->vram_addr, p->scratch_addr, pool->screen_stride);
            }
        }
    }
    
    /* ===== PHASE 2: SAVE ALL NEW BACKGROUNDS ===== */
    /* Calculate new VRAM positions and save backgrounds */
    for (i = 0; i < pool->capacity; i++) {
        p = &pool->projectiles[i];
        if (p->active && projectile_is_visible(p, cam_x, cam_y)) {
            /* Calculate new VRAM position */
            p->vram_addr = retro_modex_tilemap_calc_sprite_vram(
                tilemap, p->x, p->y, &x_offset);
            
            /* Save background at new position */
            modex_save_bg_aligned(p->vram_addr, p->scratch_addr, pool->screen_stride);
        }
    }
    
    /* ===== PHASE 3: DRAW ALL SPRITES ===== */
    for (i = 0; i < pool->capacity; i++) {
        p = &pool->projectiles[i];
        
        if (p->active) {
            visible = projectile_is_visible(p, cam_x, cam_y);
            if (visible) {
                /* Calculate sprite source in cache */
                sprite_src = pool->sprite_cache + (p->type * pool->sprite_stride);
                
                /* Draw sprite (vram_addr was set in Phase 2) */
                modex_sprite_blit_aligned(p->vram_addr, sprite_src, pool->screen_stride);
            }
            p->was_visible = visible;
        } else if (p->was_visible) {
            /* Inactive but was visible - already restored in Phase 1 */
            p->was_visible = 0;
        }
    }
}

/*---------------------------------------------------------------------------
 * Separate phase functions for integration with other sprites
 *---------------------------------------------------------------------------*/

void retro_projectile_pool_restore(retro_projectile_pool_t *pool,
                                    uint8_t tiles_streamed)
{
    int i;
    retro_projectile_t *p;
    
    if (!pool) return;
    
    /* NOTE: tiles_streamed parameter is currently ignored. 
     * We MUST restore projectile backgrounds even when tiles are streamed,
     * otherwise projectiles leave trails.
     * 
     * The tiles_streamed logic is only needed for specific cases where
     * tile streaming overwrites the exact area where a sprite was drawn.
     * For now, always restore.
     */
    (void)tiles_streamed;  /* Suppress unused warning */
    
    /* Restore all old backgrounds using OLD vram_addr */
    for (i = 0; i < pool->capacity; i++) {
        p = &pool->projectiles[i];
        if (p->was_visible) {
            if (pool->strided_mode) {
                modex_restore_bg_aligned_strided(p->vram_addr, p->scratch_addr, 
                                                  pool->screen_stride, pool->src_stride);
            } else {
                modex_restore_bg_aligned(p->vram_addr, p->scratch_addr, pool->screen_stride);
            }
        }
    }
}

void retro_projectile_pool_save(retro_projectile_pool_t *pool,
                                 retro_modex_tilemap_t *tilemap,
                                 int16_t cam_x, int16_t cam_y)
{
    int i;
    retro_projectile_t *p;
    uint8_t x_offset;
    int16_t screen_x, screen_y;
    
    if (!pool || !tilemap) return;
    
    /* Calculate new VRAM positions and save backgrounds */
    for (i = 0; i < pool->capacity; i++) {
        p = &pool->projectiles[i];
        if (p->active && projectile_is_visible(p, cam_x, cam_y)) {
            /* Convert world coords to screen coords */
            screen_x = p->x - cam_x;
            screen_y = p->y - cam_y;
            
            /* Calculate new VRAM position using screen-relative coords */
            p->vram_addr = retro_modex_tilemap_calc_sprite_vram_screen(
                tilemap, screen_x, screen_y, &x_offset);
            
            /* Save background at new position */
            if (pool->strided_mode) {
                modex_save_bg_aligned_strided(p->vram_addr, p->scratch_addr, 
                                               pool->screen_stride, pool->src_stride);
            } else {
                modex_save_bg_aligned(p->vram_addr, p->scratch_addr, pool->screen_stride);
            }
        }
    }
}

void retro_projectile_pool_draw(retro_projectile_pool_t *pool,
                                 int16_t cam_x, int16_t cam_y)
{
    int i;
    retro_projectile_t *p;
    uint16_t sprite_src;
    int visible;
    
    if (!pool) return;
    
    for (i = 0; i < pool->capacity; i++) {
        p = &pool->projectiles[i];
        
        if (p->active) {
            visible = projectile_is_visible(p, cam_x, cam_y);
            if (visible) {
                /* Calculate sprite source in cache */
                sprite_src = pool->sprite_cache + (p->type * pool->sprite_stride);
                
                /* Draw sprite (vram_addr was set in save phase) */
                if (pool->strided_mode) {
                    modex_sprite_blit_aligned_strided(p->vram_addr, sprite_src, 
                                                       pool->screen_stride, pool->src_stride);
                } else {
                    modex_sprite_blit_aligned(p->vram_addr, sprite_src, pool->screen_stride);
                }
            }
            p->was_visible = visible;
        } else if (p->was_visible) {
            /* Inactive but was visible - already restored */
            p->was_visible = 0;
        }
    }
}

/*---------------------------------------------------------------------------
 * Batch integration: Add all projectiles to a sprite batch
 *---------------------------------------------------------------------------*/
uint16_t retro_projectile_pool_add_to_batch(retro_projectile_pool_t *pool,
                                             retro_sprite_batch_t *batch,
                                             retro_modex_tilemap_t *tilemap,
                                             int16_t cam_x, int16_t cam_y)
{
    int i;
    retro_projectile_t *p;
    uint8_t x_offset;
    uint16_t sprite_src;
    int16_t screen_x, screen_y;
    int visible;
    uint16_t added = 0;
    uint8_t flags;
    uint16_t old_vram;
    
    if (!pool || !batch || !tilemap) return 0;
    
    for (i = 0; i < pool->capacity; i++) {
        p = &pool->projectiles[i];
        
        /* Skip inactive projectiles that weren't visible */
        if (!p->active && !p->was_visible) continue;
        
        /* Handle inactive projectile that was visible - needs restore only */
        if (!p->active && p->was_visible) {
            retro_sprite_batch_add(batch, p->vram_addr, 0, p->scratch_addr, 0, 
                                   BATCH_RESTORE);
            p->was_visible = 0;
            added++;
            continue;
        }
        
        /* Active projectile - check visibility */
        visible = projectile_is_visible(p, cam_x, cam_y);
        
        if (!visible) {
            /* Was visible, now off-screen - restore only */
            if (p->was_visible) {
                retro_sprite_batch_add(batch, p->vram_addr, 0, p->scratch_addr, 0,
                                       BATCH_RESTORE);
                p->was_visible = 0;
                added++;
            }
            continue;
        }
        
        /* Calculate new VRAM position */
        screen_x = p->x - cam_x;
        screen_y = p->y - cam_y;
        old_vram = p->vram_addr;
        p->vram_addr = retro_modex_tilemap_calc_sprite_vram_screen(
            tilemap, screen_x, screen_y, &x_offset);
        
        /* Calculate sprite source */
        sprite_src = pool->sprite_cache + (p->type * pool->sprite_stride);
        
        /* Determine flags based on state */
        if (p->was_visible) {
            flags = BATCH_MOVE;  /* RESTORE | SAVE | DRAW */
        } else {
            flags = BATCH_ENTER; /* SAVE | DRAW */
            old_vram = 0;        /* No old position to restore */
        }
        
        /* Add to batch */
        if (retro_sprite_batch_add(batch, old_vram, p->vram_addr, 
                                   p->scratch_addr, sprite_src, flags)) {
            /* Mark pending visibility - will be committed after execute */
            p->was_visible = 2;  /* Use 2 to mark "pending visible" */
            added++;
        }
    }
    
    return added;
}

/*---------------------------------------------------------------------------
 * Batch integration: Commit visibility state after batch execute
 *---------------------------------------------------------------------------*/
void retro_projectile_pool_commit(retro_projectile_pool_t *pool)
{
    int i;
    retro_projectile_t *p;
    
    if (!pool) return;
    
    for (i = 0; i < pool->capacity; i++) {
        p = &pool->projectiles[i];
        
        /* Convert pending visible (2) to visible (1) */
        if (p->was_visible == 2) {
            p->was_visible = 1;
        }
    }
}

/*---------------------------------------------------------------------------
 * Simplified initialization with automatic scratch allocation
 *---------------------------------------------------------------------------*/
#include <retro/vram_cache.h>

int retro_projectile_pool_init_with_cache(retro_projectile_pool_t *pool,
                                           uint16_t capacity,
                                           retro_vram_cache_t *scratch_cache,
                                           uint16_t sprite_cache,
                                           uint16_t screen_stride,
                                           int16_t despawn_margin)
{
    retro_projectile_pool_config_t config = {0};
    uint16_t scratch_base;
    uint8_t scratch_cols;
    
    if (!pool || !scratch_cache) return -1;
    if (capacity > RETRO_PROJECTILE_MAX || capacity == 0) return -1;
    
    /* Allocate scratch space: 5 cols × 16 rows × capacity projectiles
     * We need 5 cols (not 4) because sprites can be at any sub-pixel position */
    scratch_cols = 5;
    scratch_base = retro_vram_cache_alloc(scratch_cache, scratch_cols * capacity, 16);
    if (scratch_base == VRAM_CACHE_INVALID) {
        return -1;
    }
    
    /* Fill in config */
    config.capacity = capacity;
    config.scratch_base = scratch_base;
    config.sprite_cache = sprite_cache;
    config.sprite_stride = 20;  /* 5 cols × 4 bytes per col for strided 16x16 */
    config.screen_stride = screen_stride;
    config.sprite_width = 16;
    config.sprite_height = 16;
    config.despawn_margin = despawn_margin;
    config.strided_mode = 1;  /* Always use strided mode for wide stride architecture */
    config.src_stride = screen_stride;
    
    return retro_projectile_pool_init(pool, &config);
}
