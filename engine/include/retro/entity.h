/*
 * entity.h - Game entity lifecycle management
 *
 * Provides entity state machine (alive, dying, dead) with:
 * - Health/damage system
 * - Death timer and respawn support
 * - Invincibility frames after taking damage
 * - Integration with actor (rendering) and collision systems
 *
 * Usage:
 *   retro_entity_t player;
 *   retro_entity_init(&player, 3, 60);  // 3 health, 60-frame death timer
 *   
 *   // In game loop:
 *   if (collision_with_enemy) {
 *       retro_entity_damage(&player, 1);  // Take 1 damage
 *   }
 *   retro_entity_update(&player);  // Update timers
 *   
 *   if (retro_entity_is_alive(&player)) {
 *       // Process input, move, etc.
 *   }
 *   
 *   if (retro_entity_should_flash(&player)) {
 *       // Skip drawing for flash effect
 *   }
 *   
 *   if (player.state == ENTITY_STATE_DEAD) {
 *       // Respawn or game over
 *       retro_entity_respawn(&player);
 *   }
 */

#ifndef RETRO_ENTITY_H
#define RETRO_ENTITY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * ENTITY STATES
 *============================================================================*/

/*
 * Entity lifecycle states
 */
typedef enum {
    ENTITY_STATE_ALIVE = 0,     /* Normal active state, can take damage */
    ENTITY_STATE_DYING = 1,     /* Death animation playing, no collision */
    ENTITY_STATE_DEAD = 2,      /* Fully dead, awaiting respawn/removal */
    ENTITY_STATE_INVINCIBLE = 3 /* Temporarily invincible (after damage) */
} retro_entity_state_t;

/*
 * Entity death behavior
 */
typedef enum {
    ENTITY_DEATH_REMOVE = 0,    /* Remove entity when dead (enemies) */
    ENTITY_DEATH_RESPAWN = 1    /* Respawn at spawn point (player) */
} retro_entity_death_mode_t;

/*============================================================================
 * ENTITY STRUCTURE
 *============================================================================*/

/*
 * Entity configuration
 */
typedef struct {
    uint8_t max_health;             /* Maximum health points */
    uint8_t death_timer_frames;     /* Frames to stay in DYING state */
    uint8_t invincible_frames;      /* Frames of invincibility after damage */
    uint8_t flash_rate;             /* Flash toggle rate (frames, power of 2) */
    retro_entity_death_mode_t death_mode;
} retro_entity_config_t;

/*
 * Entity state
 */
typedef struct {
    /* Lifecycle state */
    retro_entity_state_t state;
    
    /* Health */
    uint8_t health;
    uint8_t max_health;
    
    /* Timers */
    uint8_t death_timer;            /* Countdown during DYING state */
    uint8_t invincible_timer;       /* Countdown during INVINCIBLE state */
    
    /* Configuration */
    uint8_t death_timer_frames;     /* Initial value for death_timer */
    uint8_t invincible_frames;      /* Initial value for invincible_timer */
    uint8_t flash_rate;             /* Mask for flash effect (e.g., 2 = every 4 frames) */
    retro_entity_death_mode_t death_mode;
    
    /* Spawn point (for respawn) */
    int16_t spawn_x;
    int16_t spawn_y;
    
    /* Frame counter for flash effect */
    uint8_t frame_counter;
    
    /* Flags */
    uint8_t just_died;              /* Set for one frame when transitioning to DEAD */
    uint8_t just_respawned;         /* Set for one frame after respawn */
    uint8_t just_damaged;           /* Set for one frame when taking damage */
} retro_entity_t;

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/*
 * Initialize entity with full configuration
 */
void retro_entity_init_ex(retro_entity_t *entity, 
                          const retro_entity_config_t *config);

/*
 * Initialize entity with simple parameters
 * 
 * @param entity    Entity to initialize
 * @param health    Starting/max health (1-255)
 * @param death_frames  Frames to stay in DYING state (0 = instant death)
 */
void retro_entity_init(retro_entity_t *entity, 
                       uint8_t health, 
                       uint8_t death_frames);

/*
 * Set spawn point for respawn behavior
 */
void retro_entity_set_spawn(retro_entity_t *entity, int16_t x, int16_t y);

/*============================================================================
 * UPDATE
 *============================================================================*/

/*
 * Update entity timers and state transitions.
 * Call once per frame.
 * 
 * @return  1 if entity transitioned to DEAD this frame, 0 otherwise
 */
int retro_entity_update(retro_entity_t *entity);

/*============================================================================
 * DAMAGE AND DEATH
 *============================================================================*/

/*
 * Apply damage to entity.
 * 
 * @param entity    Entity to damage
 * @param amount    Damage amount (subtracted from health)
 * @return          1 if entity died from this damage, 0 otherwise
 */
int retro_entity_damage(retro_entity_t *entity, uint8_t amount);

/*
 * Kill entity instantly (ignores health)
 */
void retro_entity_kill(retro_entity_t *entity);

/*
 * Heal entity
 * 
 * @param entity    Entity to heal
 * @param amount    Health to restore (clamped to max_health)
 */
void retro_entity_heal(retro_entity_t *entity, uint8_t amount);

/*
 * Respawn entity at spawn point.
 * Resets state to ALIVE with full health.
 */
void retro_entity_respawn(retro_entity_t *entity);

/*============================================================================
 * STATE QUERIES
 *============================================================================*/

/*
 * Check if entity can be controlled (ALIVE or INVINCIBLE)
 */
int retro_entity_is_alive(const retro_entity_t *entity);

/*
 * Check if entity can take damage (ALIVE only, not INVINCIBLE)
 */
int retro_entity_can_take_damage(const retro_entity_t *entity);

/*
 * Check if entity should be drawn this frame.
 * Returns 0 during flash frames (for visual feedback).
 */
int retro_entity_should_draw(const retro_entity_t *entity);

/*
 * Check if entity is in death animation
 */
int retro_entity_is_dying(const retro_entity_t *entity);

/*
 * Check if entity is fully dead
 */
int retro_entity_is_dead(const retro_entity_t *entity);

/*============================================================================
 * DEBUG
 *============================================================================*/

/*
 * Get state name as string
 */
const char* retro_entity_state_name(retro_entity_state_t state);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_ENTITY_H */
