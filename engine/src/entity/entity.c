/*
 * entity.c - Game entity lifecycle implementation
 */

#include "retro/entity.h"

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_entity_init_ex(retro_entity_t *entity, 
                          const retro_entity_config_t *config)
{
    entity->state = ENTITY_STATE_ALIVE;
    entity->health = config->max_health;
    entity->max_health = config->max_health;
    entity->death_timer = 0;
    entity->invincible_timer = 0;
    entity->death_timer_frames = config->death_timer_frames;
    entity->invincible_frames = config->invincible_frames;
    entity->flash_rate = config->flash_rate;
    entity->death_mode = config->death_mode;
    entity->spawn_x = 0;
    entity->spawn_y = 0;
    entity->frame_counter = 0;
    entity->just_died = 0;
    entity->just_respawned = 0;
    entity->just_damaged = 0;
}

void retro_entity_init(retro_entity_t *entity, 
                       uint8_t health, 
                       uint8_t death_frames)
{
    retro_entity_config_t config;
    config.max_health = health;
    config.death_timer_frames = death_frames;
    config.invincible_frames = 60;  /* 1 second default invincibility */
    config.flash_rate = 2;          /* Flash every 4 frames */
    config.death_mode = ENTITY_DEATH_RESPAWN;
    
    retro_entity_init_ex(entity, &config);
}

void retro_entity_set_spawn(retro_entity_t *entity, int16_t x, int16_t y)
{
    entity->spawn_x = x;
    entity->spawn_y = y;
}

/*============================================================================
 * UPDATE
 *============================================================================*/

int retro_entity_update(retro_entity_t *entity)
{
    /* Clear one-frame flags */
    entity->just_died = 0;
    entity->just_respawned = 0;
    entity->just_damaged = 0;
    
    /* Increment frame counter for flash effect */
    entity->frame_counter++;
    
    switch (entity->state) {
        case ENTITY_STATE_DYING:
            if (entity->death_timer > 0) {
                entity->death_timer--;
            }
            if (entity->death_timer == 0) {
                entity->state = ENTITY_STATE_DEAD;
                entity->just_died = 1;
                return 1;  /* Transitioned to DEAD */
            }
            break;
            
        case ENTITY_STATE_INVINCIBLE:
            if (entity->invincible_timer > 0) {
                entity->invincible_timer--;
            }
            if (entity->invincible_timer == 0) {
                entity->state = ENTITY_STATE_ALIVE;
            }
            break;
            
        case ENTITY_STATE_ALIVE:
        case ENTITY_STATE_DEAD:
        default:
            break;
    }
    
    return 0;
}

/*============================================================================
 * DAMAGE AND DEATH
 *============================================================================*/

int retro_entity_damage(retro_entity_t *entity, uint8_t amount)
{
    /* Can only damage if alive (not invincible, dying, or dead) */
    if (entity->state != ENTITY_STATE_ALIVE) {
        return 0;
    }
    
    entity->just_damaged = 1;
    
    /* Apply damage */
    if (amount >= entity->health) {
        entity->health = 0;
    } else {
        entity->health -= amount;
    }
    
    /* Check for death */
    if (entity->health == 0) {
        if (entity->death_timer_frames > 0) {
            entity->state = ENTITY_STATE_DYING;
            entity->death_timer = entity->death_timer_frames;
        } else {
            /* Instant death (no death animation) */
            entity->state = ENTITY_STATE_DEAD;
            entity->just_died = 1;
        }
        return 1;  /* Entity died */
    }
    
    /* Survived - enter invincibility */
    if (entity->invincible_frames > 0) {
        entity->state = ENTITY_STATE_INVINCIBLE;
        entity->invincible_timer = entity->invincible_frames;
    }
    
    return 0;
}

void retro_entity_kill(retro_entity_t *entity)
{
    /* Force instant death regardless of health */
    entity->health = 0;
    
    if (entity->death_timer_frames > 0) {
        entity->state = ENTITY_STATE_DYING;
        entity->death_timer = entity->death_timer_frames;
    } else {
        entity->state = ENTITY_STATE_DEAD;
        entity->just_died = 1;
    }
}

void retro_entity_heal(retro_entity_t *entity, uint8_t amount)
{
    /* Can only heal if alive */
    if (!retro_entity_is_alive(entity)) {
        return;
    }
    
    entity->health += amount;
    if (entity->health > entity->max_health) {
        entity->health = entity->max_health;
    }
}

void retro_entity_respawn(retro_entity_t *entity)
{
    entity->state = ENTITY_STATE_ALIVE;
    entity->health = entity->max_health;
    entity->death_timer = 0;
    entity->invincible_timer = 0;
    entity->just_respawned = 1;
    /* Note: Caller must update position to spawn_x/spawn_y */
}

/*============================================================================
 * STATE QUERIES
 *============================================================================*/

int retro_entity_is_alive(const retro_entity_t *entity)
{
    return (entity->state == ENTITY_STATE_ALIVE || 
            entity->state == ENTITY_STATE_INVINCIBLE);
}

int retro_entity_can_take_damage(const retro_entity_t *entity)
{
    return (entity->state == ENTITY_STATE_ALIVE);
}

int retro_entity_should_draw(const retro_entity_t *entity)
{
    /* Always draw if alive */
    if (entity->state == ENTITY_STATE_ALIVE) {
        return 1;
    }
    
    /* Flash during invincibility and dying states */
    if (entity->state == ENTITY_STATE_INVINCIBLE ||
        entity->state == ENTITY_STATE_DYING) {
        /* Use frame counter with flash rate as mask */
        /* flash_rate=2 means mask=0x03, flashes every 4 frames */
        uint8_t mask = (1 << entity->flash_rate) - 1;
        return (entity->frame_counter & mask) < (mask / 2 + 1);
    }
    
    /* Don't draw if dead */
    return 0;
}

int retro_entity_is_dying(const retro_entity_t *entity)
{
    return (entity->state == ENTITY_STATE_DYING);
}

int retro_entity_is_dead(const retro_entity_t *entity)
{
    return (entity->state == ENTITY_STATE_DEAD);
}

/*============================================================================
 * DEBUG
 *============================================================================*/

const char* retro_entity_state_name(retro_entity_state_t state)
{
    switch (state) {
        case ENTITY_STATE_ALIVE: return "ALIVE";
        case ENTITY_STATE_DYING: return "DYING";
        case ENTITY_STATE_DEAD: return "DEAD";
        case ENTITY_STATE_INVINCIBLE: return "INVINCIBLE";
        default: return "UNKNOWN";
    }
}
