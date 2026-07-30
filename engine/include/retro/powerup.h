/*
 * powerup.h - Allocation-free pickup and power-up effect management
 *
 * The engine owns pickup pooling, movement, collection, stacking, and
 * duration. Games own rendering and apply effects through callbacks.
 */

#ifndef RETRO_POWERUP_H
#define RETRO_POWERUP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RETRO_POWERUP_MAX_PICKUPS 16
#define RETRO_POWERUP_MAX_TYPES   16

#define RETRO_POWERUP_FLAG_INSTANT      0x01
#define RETRO_POWERUP_FLAG_TIMED        0x02
#define RETRO_POWERUP_FLAG_STACK_LEVEL  0x04
#define RETRO_POWERUP_FLAG_ADD_TIME     0x08

typedef struct retro_powerup_definition {
    uint8_t type;
    uint8_t flags;
    uint8_t max_level;
    uint8_t width;
    uint8_t height;
    int16_t velocity_x;
    int16_t velocity_y;
    uint16_t lifetime;
    uint16_t duration;
} retro_powerup_definition_t;

typedef struct retro_powerup_pickup {
    int16_t x;
    int16_t y;
    int16_t velocity_x;
    int16_t velocity_y;
    uint16_t lifetime;
    uint16_t user_data;
    uint8_t type;
    uint8_t active;
} retro_powerup_pickup_t;

typedef struct retro_powerup_effect {
    uint16_t timer;
    uint8_t level;
    uint8_t active;
} retro_powerup_effect_t;

typedef void (*retro_powerup_collect_callback_t)(
    const retro_powerup_definition_t *definition,
    const retro_powerup_pickup_t *pickup,
    uint8_t level,
    void *user_data);

typedef void (*retro_powerup_expire_callback_t)(
    const retro_powerup_definition_t *definition,
    void *user_data);

typedef struct retro_powerup_manager {
    const retro_powerup_definition_t *definitions;
    retro_powerup_pickup_t pickups[RETRO_POWERUP_MAX_PICKUPS];
    retro_powerup_effect_t effects[RETRO_POWERUP_MAX_TYPES];
    retro_powerup_collect_callback_t on_collect;
    retro_powerup_expire_callback_t on_expire;
    void *user_data;
    uint8_t definition_count;
    uint8_t active_count;
    int16_t despawn_margin;
} retro_powerup_manager_t;

int retro_powerup_manager_init(
    retro_powerup_manager_t *manager,
    const retro_powerup_definition_t *definitions,
    uint8_t definition_count);

void retro_powerup_manager_reset(retro_powerup_manager_t *manager);

void retro_powerup_manager_set_callbacks(
    retro_powerup_manager_t *manager,
    retro_powerup_collect_callback_t on_collect,
    retro_powerup_expire_callback_t on_expire,
    void *user_data);

void retro_powerup_manager_set_despawn_margin(
    retro_powerup_manager_t *manager,
    int16_t margin);

retro_powerup_pickup_t *retro_powerup_spawn(
    retro_powerup_manager_t *manager,
    uint8_t type,
    int16_t x,
    int16_t y,
    uint16_t user_data);

retro_powerup_pickup_t *retro_powerup_spawn_ex(
    retro_powerup_manager_t *manager,
    uint8_t type,
    int16_t x,
    int16_t y,
    int16_t velocity_x,
    int16_t velocity_y,
    uint16_t lifetime,
    uint16_t user_data);

void retro_powerup_despawn(
    retro_powerup_manager_t *manager,
    retro_powerup_pickup_t *pickup);

void retro_powerup_manager_update(
    retro_powerup_manager_t *manager,
    int16_t camera_x,
    int16_t camera_y,
    uint16_t viewport_width,
    uint16_t viewport_height);

uint8_t retro_powerup_manager_collect(
    retro_powerup_manager_t *manager,
    int16_t x,
    int16_t y,
    uint8_t width,
    uint8_t height);

uint8_t retro_powerup_grant(
    retro_powerup_manager_t *manager,
    uint8_t type,
    uint16_t user_data);

void retro_powerup_clear_effect(
    retro_powerup_manager_t *manager,
    uint8_t type,
    uint8_t notify);

uint8_t retro_powerup_is_active(
    const retro_powerup_manager_t *manager,
    uint8_t type);

uint8_t retro_powerup_get_level(
    const retro_powerup_manager_t *manager,
    uint8_t type);

uint16_t retro_powerup_get_time(
    const retro_powerup_manager_t *manager,
    uint8_t type);

uint8_t retro_powerup_active_pickups(
    const retro_powerup_manager_t *manager);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_POWERUP_H */
