/*
 * spawn.c - Trigger-based enemy spawn system implementation
 */

#include "retro/spawn.h"
#include <string.h>

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_spawn_manager_init(retro_spawn_manager_t *mgr,
                              const retro_spawn_def_t *spawns,
                              uint16_t count)
{
    memset(mgr, 0, sizeof(*mgr));
    mgr->spawns = spawns;
    mgr->spawn_count = count;
    mgr->next_spawn_index = 0;
    mgr->spawning_enabled = 1;
    mgr->last_scroll_y = -1;  /* Invalid initial value */
    mgr->on_spawn = NULL;
    mgr->on_update = NULL;
    mgr->user_data = NULL;
    
    /* Initialize all enemy slots as inactive */
    {
        uint8_t i;
        for (i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
            mgr->enemies[i].state = ENEMY_STATE_INACTIVE;
        }
    }
}

void retro_spawn_manager_reset(retro_spawn_manager_t *mgr)
{
    uint8_t i;
    
    mgr->next_spawn_index = 0;
    mgr->active_count = 0;
    mgr->last_scroll_y = -1;
    
    /* Deactivate all enemies */
    for (i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        mgr->enemies[i].state = ENEMY_STATE_INACTIVE;
    }
}

/*============================================================================
 * CONFIGURATION
 *============================================================================*/

void retro_spawn_manager_set_spawn_callback(retro_spawn_manager_t *mgr,
                                            retro_spawn_callback_t callback,
                                            void *user_data)
{
    mgr->on_spawn = callback;
    mgr->user_data = user_data;
}

void retro_spawn_manager_set_update_callback(retro_spawn_manager_t *mgr,
                                             retro_enemy_update_callback_t callback)
{
    mgr->on_update = callback;
}

void retro_spawn_manager_enable(retro_spawn_manager_t *mgr, uint8_t enabled)
{
    mgr->spawning_enabled = enabled;
}

void retro_spawn_manager_set_reverse_scroll(retro_spawn_manager_t *mgr, uint8_t reverse)
{
    mgr->reverse_scroll = reverse;
}

/*============================================================================
 * SLOT MANAGEMENT
 *============================================================================*/

int8_t retro_spawn_manager_find_free_slot(retro_spawn_manager_t *mgr)
{
    uint8_t i;
    for (i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        if (mgr->enemies[i].state == ENEMY_STATE_INACTIVE) {
            return (int8_t)i;
        }
    }
    return -1;  /* No free slots */
}

void retro_spawn_manager_activate_slot(retro_spawn_manager_t *mgr,
                                       uint8_t slot,
                                       const retro_spawn_def_t *def,
                                       int16_t scroll_y)
{
    retro_enemy_slot_t *enemy;
    
    if (slot >= RETRO_SPAWN_MAX_ACTIVE) return;
    
    enemy = &mgr->enemies[slot];
    
    /* Initialize enemy from spawn definition */
    enemy->enemy_type = def->enemy_type;
    enemy->path_id = def->path_id;
    enemy->flags = def->flags;
    enemy->screen_x = def->spawn_x;
    enemy->screen_y = def->spawn_y;
    enemy->path_time = 0;
    enemy->health = 1;  /* Default health, can be overridden by callback */
    enemy->fire_timer = 0;
    enemy->death_timer = 0;
    enemy->anim_frame = 0;
    enemy->user_data = 0;
    
    /* Calculate world position */
    enemy->world_x = def->spawn_x;  /* For screen-relative, world = screen initially */
    enemy->world_y = def->spawn_y + scroll_y;
    
    /* Handle spawn delay */
    if (def->delay > 0 || (def->flags & SPAWN_FLAG_DELAYED)) {
        enemy->spawn_delay = def->delay > 0 ? def->delay : 30;  /* Default 0.5s delay */
        enemy->state = ENEMY_STATE_SPAWNING;
    } else {
        enemy->spawn_delay = 0;
        enemy->state = ENEMY_STATE_ACTIVE;
    }
    
    mgr->active_count++;
}

void retro_spawn_manager_deactivate_slot(retro_spawn_manager_t *mgr, uint8_t slot)
{
    if (slot >= RETRO_SPAWN_MAX_ACTIVE) return;
    
    if (mgr->enemies[slot].state != ENEMY_STATE_INACTIVE) {
        mgr->enemies[slot].state = ENEMY_STATE_INACTIVE;
        if (mgr->active_count > 0) {
            mgr->active_count--;
        }
    }
}

void retro_spawn_manager_kill_enemy(retro_spawn_manager_t *mgr, uint8_t slot)
{
    retro_spawn_manager_kill_enemy_ex(mgr, slot, 30);  /* Default 0.5s death anim */
}

void retro_spawn_manager_kill_enemy_ex(retro_spawn_manager_t *mgr, 
                                       uint8_t slot, 
                                       uint8_t death_frames)
{
    retro_enemy_slot_t *enemy;
    
    if (slot >= RETRO_SPAWN_MAX_ACTIVE) return;
    
    enemy = &mgr->enemies[slot];
    if (enemy->state == ENEMY_STATE_ACTIVE) {
        enemy->state = ENEMY_STATE_DYING;
        enemy->death_timer = death_frames;
        enemy->anim_frame = 0;
    }
}

void retro_spawn_manager_set_exiting(retro_spawn_manager_t *mgr, uint8_t slot)
{
    retro_enemy_slot_t *enemy;
    
    if (slot >= RETRO_SPAWN_MAX_ACTIVE) return;
    
    enemy = &mgr->enemies[slot];
    if (enemy->state == ENEMY_STATE_ACTIVE || enemy->state == ENEMY_STATE_DYING) {
        enemy->state = ENEMY_STATE_EXITING;
        enemy->anim_frame = 0;
    }
}

uint8_t retro_enemy_death_complete(const retro_enemy_slot_t *enemy)
{
    return (enemy->state == ENEMY_STATE_DYING && enemy->death_timer == 0);
}

uint8_t retro_enemy_is_offscreen(const retro_enemy_slot_t *enemy, int16_t margin)
{
    return (enemy->screen_y > (200 + margin) || 
            enemy->screen_y < -margin ||
            enemy->screen_x > (320 + margin) || 
            enemy->screen_x < -margin);
}

/*============================================================================
 * UPDATE
 *============================================================================*/

void retro_spawn_manager_update(retro_spawn_manager_t *mgr, int16_t scroll_y)
{
    uint8_t i;
    
    /* Update all active enemies FIRST (before spawning new ones) */
    /* This ensures newly spawned enemies aren't updated in the same frame */
    for (i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        retro_enemy_slot_t *enemy = &mgr->enemies[i];
        
        switch (enemy->state) {
            case ENEMY_STATE_INACTIVE:
                /* Skip inactive slots */
                break;
                
            case ENEMY_STATE_SPAWNING:
                /* Count down spawn delay */
                if (enemy->spawn_delay > 0) {
                    enemy->spawn_delay--;
                } else {
                    enemy->state = ENEMY_STATE_ACTIVE;
                }
                break;
                
            case ENEMY_STATE_ACTIVE:
            case ENEMY_STATE_DYING:
            case ENEMY_STATE_EXITING:
                /* Update via callback if provided */
                if (mgr->on_update != NULL) {
                    if (!mgr->on_update(enemy, scroll_y, mgr->user_data)) {
                        /* Callback returned 0, deactivate this enemy */
                        retro_spawn_manager_deactivate_slot(mgr, i);
                    }
                } else {
                    /* Default behavior: check if off-screen */
                    if (enemy->screen_y > 220 || enemy->screen_y < -50 ||
                        enemy->screen_x > 340 || enemy->screen_x < -20) {
                        /* Off screen, deactivate */
                        retro_spawn_manager_deactivate_slot(mgr, i);
                    }
                }
                break;
        }
    }
    
    /* Check for new spawns if enabled (AFTER updating existing enemies) */
    if (mgr->spawning_enabled && mgr->spawns != NULL) {
        /* Process all spawns that have been triggered */
        while (mgr->next_spawn_index < mgr->spawn_count) {
            const retro_spawn_def_t *def = &mgr->spawns[mgr->next_spawn_index];
            
            /* Check trigger condition based on scroll direction:
             * - Normal (scroll_y increases): trigger when scroll_y >= trigger_y
             *   Spawns sorted ascending: 100, 200, 300... break when scroll_y < trigger_y
             * - Reverse (scroll_y decreases): trigger when scroll_y <= trigger_y
             *   Spawns sorted descending: 3800, 3700, 3600... break when scroll_y > trigger_y
             */
            int triggered = mgr->reverse_scroll 
                          ? (scroll_y <= def->trigger_y)
                          : (scroll_y >= def->trigger_y);
            
            if (triggered) {
                /* This spawn is triggered! */
                int8_t slot;
                
                if (mgr->on_spawn != NULL) {
                    /* Use callback to handle spawn */
                    slot = mgr->on_spawn(def, scroll_y, mgr->user_data);
                } else {
                    /* Default: auto-activate in first free slot */
                    slot = retro_spawn_manager_find_free_slot(mgr);
                    if (slot >= 0) {
                        retro_spawn_manager_activate_slot(mgr, (uint8_t)slot, def, scroll_y);
                    }
                }
                
                mgr->next_spawn_index++;
            } else {
                /* Spawns are sorted by trigger_y:
                 * - Normal: ascending, so if current didn't trigger, none after will
                 * - Reverse: descending, so if current didn't trigger, none after will
                 * Both cases: stop checking */
                break;
            }
        }
    }
    
    mgr->last_scroll_y = scroll_y;
}

/*============================================================================
 * QUERIES
 *============================================================================*/

uint8_t retro_spawn_manager_active_count(const retro_spawn_manager_t *mgr)
{
    return mgr->active_count;
}

retro_enemy_slot_t *retro_spawn_manager_get_enemies(retro_spawn_manager_t *mgr)
{
    return mgr->enemies;
}

/*============================================================================
 * UTILITY FUNCTIONS
 *============================================================================*/

uint8_t retro_spawn_is_triggered(const retro_spawn_def_t *def, int16_t scroll_y)
{
    return scroll_y >= def->trigger_y;
}

void retro_spawn_screen_to_world(int16_t screen_x, int16_t screen_y,
                                 int16_t scroll_x, int16_t scroll_y,
                                 int16_t *world_x, int16_t *world_y)
{
    *world_x = screen_x + scroll_x;
    *world_y = screen_y + scroll_y;
}

void retro_spawn_world_to_screen(int16_t world_x, int16_t world_y,
                                 int16_t scroll_x, int16_t scroll_y,
                                 int16_t *screen_x, int16_t *screen_y)
{
    *screen_x = world_x - scroll_x;
    *screen_y = world_y - scroll_y;
}
