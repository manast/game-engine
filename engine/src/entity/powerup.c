/*
 * powerup.c - Allocation-free pickup and power-up effect management
 */

#include "retro/powerup.h"

#include <string.h>

static int16_t find_definition(
    const retro_powerup_manager_t *manager,
    uint8_t type)
{
    uint8_t index;

    for (index = 0; index < manager->definition_count; index++) {
        if (manager->definitions[index].type == type) return index;
    }
    return -1;
}

static uint8_t effect_level_limit(
    const retro_powerup_definition_t *definition)
{
    return definition->max_level == 0 ? 1 : definition->max_level;
}

static uint16_t add_time_clamped(uint16_t current, uint16_t amount)
{
    if (current > (uint16_t)(0xFFFFU - amount)) return 0xFFFFU;
    return (uint16_t)(current + amount);
}

static uint8_t apply_definition(
    retro_powerup_manager_t *manager,
    uint8_t definition_index)
{
    const retro_powerup_definition_t *definition;
    retro_powerup_effect_t *effect;
    uint8_t was_active;

    definition = &manager->definitions[definition_index];
    if (definition->flags & RETRO_POWERUP_FLAG_INSTANT) return 1;

    effect = &manager->effects[definition_index];
    was_active = effect->active;
    if (!was_active) {
        effect->active = 1;
        effect->level = 1;
    } else if ((definition->flags & RETRO_POWERUP_FLAG_STACK_LEVEL) &&
               effect->level < effect_level_limit(definition)) {
        effect->level++;
    }

    if (definition->flags & RETRO_POWERUP_FLAG_TIMED) {
        if (was_active &&
            (definition->flags & RETRO_POWERUP_FLAG_ADD_TIME)) {
            effect->timer = add_time_clamped(effect->timer,
                                             definition->duration);
        } else {
            effect->timer = definition->duration;
        }
    } else {
        effect->timer = 0;
    }

    return effect->level;
}

static void collect_definition(
    retro_powerup_manager_t *manager,
    uint8_t definition_index,
    const retro_powerup_pickup_t *pickup,
    uint16_t user_data)
{
    const retro_powerup_definition_t *definition;
    retro_powerup_pickup_t granted;
    uint8_t level;

    definition = &manager->definitions[definition_index];
    level = apply_definition(manager, definition_index);

    if (manager->on_collect == NULL) return;

    if (pickup != NULL) {
        manager->on_collect(definition, pickup, level, manager->user_data);
        return;
    }

    memset(&granted, 0, sizeof(granted));
    granted.type = definition->type;
    granted.user_data = user_data;
    manager->on_collect(definition, &granted, level, manager->user_data);
}

int retro_powerup_manager_init(
    retro_powerup_manager_t *manager,
    const retro_powerup_definition_t *definitions,
    uint8_t definition_count)
{
    uint8_t first;
    uint8_t second;

    if (manager == NULL || definitions == NULL || definition_count == 0 ||
        definition_count > RETRO_POWERUP_MAX_TYPES) return -1;

    for (first = 0; first < definition_count; first++) {
        if (definitions[first].width == 0 || definitions[first].height == 0)
            return -1;
        if ((definitions[first].flags & RETRO_POWERUP_FLAG_TIMED) &&
            definitions[first].duration == 0) return -1;
        for (second = (uint8_t)(first + 1);
             second < definition_count; second++) {
            if (definitions[first].type == definitions[second].type)
                return -1;
        }
    }

    memset(manager, 0, sizeof(*manager));
    manager->definitions = definitions;
    manager->definition_count = definition_count;
    manager->despawn_margin = 32;
    return 0;
}

void retro_powerup_manager_reset(retro_powerup_manager_t *manager)
{
    memset(manager->pickups, 0, sizeof(manager->pickups));
    memset(manager->effects, 0, sizeof(manager->effects));
    manager->active_count = 0;
}

void retro_powerup_manager_set_callbacks(
    retro_powerup_manager_t *manager,
    retro_powerup_collect_callback_t on_collect,
    retro_powerup_expire_callback_t on_expire,
    void *user_data)
{
    manager->on_collect = on_collect;
    manager->on_expire = on_expire;
    manager->user_data = user_data;
}

void retro_powerup_manager_set_despawn_margin(
    retro_powerup_manager_t *manager,
    int16_t margin)
{
    manager->despawn_margin = margin < 0 ? 0 : margin;
}

retro_powerup_pickup_t *retro_powerup_spawn_ex(
    retro_powerup_manager_t *manager,
    uint8_t type,
    int16_t x,
    int16_t y,
    int16_t velocity_x,
    int16_t velocity_y,
    uint16_t lifetime,
    uint16_t user_data)
{
    retro_powerup_pickup_t *pickup;
    uint8_t index;

    if (find_definition(manager, type) < 0) return NULL;

    for (index = 0; index < RETRO_POWERUP_MAX_PICKUPS; index++) {
        pickup = &manager->pickups[index];
        if (!pickup->active) {
            pickup->x = x;
            pickup->y = y;
            pickup->velocity_x = velocity_x;
            pickup->velocity_y = velocity_y;
            pickup->lifetime = lifetime;
            pickup->user_data = user_data;
            pickup->type = type;
            pickup->active = 1;
            manager->active_count++;
            return pickup;
        }
    }

    return NULL;
}

retro_powerup_pickup_t *retro_powerup_spawn(
    retro_powerup_manager_t *manager,
    uint8_t type,
    int16_t x,
    int16_t y,
    uint16_t user_data)
{
    int16_t definition_index;
    const retro_powerup_definition_t *definition;

    definition_index = find_definition(manager, type);
    if (definition_index < 0) return NULL;
    definition = &manager->definitions[definition_index];

    return retro_powerup_spawn_ex(manager, type, x, y,
                                  definition->velocity_x,
                                  definition->velocity_y,
                                  definition->lifetime,
                                  user_data);
}

void retro_powerup_despawn(
    retro_powerup_manager_t *manager,
    retro_powerup_pickup_t *pickup)
{
    if (pickup == NULL || !pickup->active) return;
    pickup->active = 0;
    if (manager->active_count > 0) manager->active_count--;
}

void retro_powerup_clear_effect(
    retro_powerup_manager_t *manager,
    uint8_t type,
    uint8_t notify)
{
    int16_t definition_index;
    retro_powerup_effect_t *effect;

    definition_index = find_definition(manager, type);
    if (definition_index < 0) return;

    effect = &manager->effects[definition_index];
    if (!effect->active) return;

    memset(effect, 0, sizeof(*effect));
    if (notify && manager->on_expire != NULL) {
        manager->on_expire(&manager->definitions[definition_index],
                           manager->user_data);
    }
}

void retro_powerup_manager_update(
    retro_powerup_manager_t *manager,
    int16_t camera_x,
    int16_t camera_y,
    uint16_t viewport_width,
    uint16_t viewport_height)
{
    uint8_t index;
    int16_t definition_index;
    const retro_powerup_definition_t *definition;
    retro_powerup_pickup_t *pickup;
    retro_powerup_effect_t *effect;
    int16_t left;
    int16_t top;
    int16_t right;
    int16_t bottom;

    left = camera_x - manager->despawn_margin;
    top = camera_y - manager->despawn_margin;
    right = camera_x + (int16_t)viewport_width + manager->despawn_margin;
    bottom = camera_y + (int16_t)viewport_height + manager->despawn_margin;

    for (index = 0; index < RETRO_POWERUP_MAX_PICKUPS; index++) {
        pickup = &manager->pickups[index];
        if (!pickup->active) continue;

        definition_index = find_definition(manager, pickup->type);
        if (definition_index < 0) {
            retro_powerup_despawn(manager, pickup);
            continue;
        }
        definition = &manager->definitions[definition_index];

        pickup->x += pickup->velocity_x;
        pickup->y += pickup->velocity_y;
        if (pickup->lifetime > 0) {
            pickup->lifetime--;
            if (pickup->lifetime == 0) {
                retro_powerup_despawn(manager, pickup);
                continue;
            }
        }

        if (pickup->x + definition->width < left || pickup->x > right ||
            pickup->y + definition->height < top || pickup->y > bottom) {
            retro_powerup_despawn(manager, pickup);
        }
    }

    for (index = 0; index < manager->definition_count; index++) {
        definition = &manager->definitions[index];
        effect = &manager->effects[index];
        if (!effect->active ||
            !(definition->flags & RETRO_POWERUP_FLAG_TIMED)) continue;

        if (effect->timer > 0) effect->timer--;
        if (effect->timer == 0) {
            memset(effect, 0, sizeof(*effect));
            if (manager->on_expire != NULL)
                manager->on_expire(definition, manager->user_data);
        }
    }
}

uint8_t retro_powerup_manager_collect(
    retro_powerup_manager_t *manager,
    int16_t x,
    int16_t y,
    uint8_t width,
    uint8_t height)
{
    retro_powerup_pickup_t *pickup;
    retro_powerup_pickup_t collected;
    const retro_powerup_definition_t *definition;
    int16_t definition_index;
    uint8_t index;
    uint8_t count;

    count = 0;
    for (index = 0; index < RETRO_POWERUP_MAX_PICKUPS; index++) {
        pickup = &manager->pickups[index];
        if (!pickup->active) continue;

        definition_index = find_definition(manager, pickup->type);
        if (definition_index < 0) continue;
        definition = &manager->definitions[definition_index];

        if (x < pickup->x + definition->width &&
            x + width > pickup->x &&
            y < pickup->y + definition->height &&
            y + height > pickup->y) {
            collected = *pickup;
            retro_powerup_despawn(manager, pickup);
            collect_definition(manager, (uint8_t)definition_index,
                               &collected, collected.user_data);
            count++;
        }
    }
    return count;
}

uint8_t retro_powerup_grant(
    retro_powerup_manager_t *manager,
    uint8_t type,
    uint16_t user_data)
{
    int16_t definition_index;

    definition_index = find_definition(manager, type);
    if (definition_index < 0) return 0;
    collect_definition(manager, (uint8_t)definition_index, NULL, user_data);
    return 1;
}

uint8_t retro_powerup_is_active(
    const retro_powerup_manager_t *manager,
    uint8_t type)
{
    int16_t definition_index;

    definition_index = find_definition(manager, type);
    if (definition_index < 0) return 0;
    return manager->effects[definition_index].active;
}

uint8_t retro_powerup_get_level(
    const retro_powerup_manager_t *manager,
    uint8_t type)
{
    int16_t definition_index;

    definition_index = find_definition(manager, type);
    if (definition_index < 0) return 0;
    return manager->effects[definition_index].level;
}

uint16_t retro_powerup_get_time(
    const retro_powerup_manager_t *manager,
    uint8_t type)
{
    int16_t definition_index;

    definition_index = find_definition(manager, type);
    if (definition_index < 0) return 0;
    return manager->effects[definition_index].timer;
}

uint8_t retro_powerup_active_pickups(
    const retro_powerup_manager_t *manager)
{
    return manager->active_count;
}
