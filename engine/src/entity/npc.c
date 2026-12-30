#include <limits.h>
#include <string.h>

#include "retro/npc.h"

static int16_t npc_add_saturated(int16_t value, int16_t delta)
{
    int32_t result = (int32_t)value + delta;

    if (result > 32767L) return 32767;
    if (result < -32768L) return (int16_t)-32768L;
    return (int16_t)result;
}

static int16_t npc_delta_saturated(int16_t destination, int16_t origin)
{
    int32_t delta = (int32_t)destination - origin;

    if (delta > 32767L) return 32767;
    if (delta < -32768L) return (int16_t)-32768L;
    return (int16_t)delta;
}

static uint16_t npc_distance(
    int16_t first_x, int16_t first_y,
    int16_t second_x, int16_t second_y)
{
    int32_t dx = (int32_t)first_x - second_x;
    int32_t dy = (int32_t)first_y - second_y;
    int32_t distance;

    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    distance = dx > dy ? dx : dy;
    if (distance > 65535L) return 65535u;
    return (uint16_t)distance;
}

static int16_t npc_axis_step(int16_t origin, int16_t destination, uint8_t speed)
{
    int32_t delta = (int32_t)destination - origin;

    if (delta > speed) return speed;
    if (delta < -(int16_t)speed) return -(int16_t)speed;
    return (int16_t)delta;
}

static const retro_npc_definition_t *npc_find_definition(
    const retro_npc_manager_t *manager,
    uint8_t type)
{
    uint8_t index;

    for (index = 0; index < manager->definition_count; index++) {
        if (manager->definitions[index].type == type)
            return &manager->definitions[index];
    }
    return NULL;
}

static void npc_emit(
    retro_npc_manager_t *manager,
    retro_npc_t *npc,
    const retro_npc_target_t *target,
    retro_npc_event_type_t type,
    uint16_t service,
    uint16_t payload)
{
    retro_npc_event_t event;

    if (!manager->on_event) return;
    memset(&event, 0, sizeof(event));
    event.npc = npc;
    if (target) event.target = *target;
    event.services = npc->services;
    event.service = service;
    event.payload = payload;
    event.type = (uint8_t)type;
    manager->on_event(&event, manager->user_data);
}

static void npc_face_movement(retro_npc_t *npc, int16_t dx, int16_t dy)
{
    int32_t abs_x = dx;
    int32_t abs_y = dy;

    if (abs_x < 0) abs_x = -abs_x;
    if (abs_y < 0) abs_y = -abs_y;
    if (abs_x >= abs_y && dx != 0)
        npc->facing = dx < 0 ? RETRO_NPC_FACING_WEST
                             : RETRO_NPC_FACING_EAST;
    else if (dy != 0)
        npc->facing = dy < 0 ? RETRO_NPC_FACING_NORTH
                             : RETRO_NPC_FACING_SOUTH;
}

static void npc_move_toward(
    const retro_npc_t *npc,
    int16_t x,
    int16_t y,
    retro_npc_intent_t *intent)
{
    intent->dx = npc_axis_step(npc->x, x, npc->definition->speed);
    intent->dy = npc_axis_step(npc->y, y, npc->definition->speed);
}

static void npc_move_away(
    const retro_npc_t *npc,
    int16_t x,
    int16_t y,
    retro_npc_intent_t *intent)
{
    uint8_t speed = npc->definition->speed;

    if (npc->x < x) intent->dx = -(int16_t)speed;
    else if (npc->x > x) intent->dx = speed;
    if (npc->y < y) intent->dy = -(int16_t)speed;
    else if (npc->y > y) intent->dy = speed;
}

static uint16_t npc_random(retro_npc_t *npc)
{
    npc->random_state = (uint16_t)(
        (uint32_t)npc->random_state * 25173u + 13849u);
    return npc->random_state;
}

static void npc_update_wander(
    retro_npc_t *npc,
    retro_npc_intent_t *intent)
{
    uint16_t random_value;
    uint8_t speed = npc->definition->speed;
    uint8_t radius = npc->definition->roam_radius;

    if (radius && npc_distance(npc->x, npc->y,
                               npc->home_x, npc->home_y) >= radius) {
        npc_move_toward(npc, npc->home_x, npc->home_y, intent);
        npc->behavior_timer = 0;
        return;
    }
    if (!npc->behavior_timer) {
        random_value = npc_random(npc);
        npc->wander_dx = 0;
        npc->wander_dy = 0;
        switch (random_value & 3u) {
        case 0: npc->wander_dx = -1; break;
        case 1: npc->wander_dx = 1; break;
        case 2: npc->wander_dy = -1; break;
        default: npc->wander_dy = 1; break;
        }
        npc->behavior_timer = (uint16_t)(16u + ((random_value >> 2) & 31u));
    }
    intent->dx = (int16_t)(npc->wander_dx * speed);
    intent->dy = (int16_t)(npc->wander_dy * speed);
}

static uint8_t npc_update_behavior(
    retro_npc_manager_t *manager,
    retro_npc_t *npc,
    const retro_npc_target_t *target,
    retro_npc_intent_t *intent)
{
    int16_t path_x;
    int16_t path_y;
    uint16_t distance;

    switch ((retro_npc_behavior_t)npc->behavior) {
    case RETRO_NPC_BEHAVIOR_PATH:
        if (!npc->path_attached) break;
        retro_path_update(&npc->path);
        retro_path_get_position(&npc->path, &path_x, &path_y);
        intent->dx = npc_delta_saturated(path_x, npc->x);
        intent->dy = npc_delta_saturated(path_y, npc->y);
        if (retro_path_is_finished(&npc->path) &&
            !npc->path_finished_reported) {
            npc->path_finished_reported = 1;
            return 1;
        }
        break;

    case RETRO_NPC_BEHAVIOR_WANDER:
        npc_update_wander(npc, intent);
        break;

    case RETRO_NPC_BEHAVIOR_FOLLOW:
        if (target && target->active &&
            npc_distance(npc->x, npc->y, target->x, target->y) >
                npc->definition->interaction_range)
            npc_move_toward(npc, target->x, target->y, intent);
        break;

    case RETRO_NPC_BEHAVIOR_FLEE:
        if (target && target->active &&
            npc_distance(npc->x, npc->y, target->x, target->y) <=
                npc->definition->awareness_range)
            npc_move_away(npc, target->x, target->y, intent);
        break;

    case RETRO_NPC_BEHAVIOR_GUARD:
        if (target && target->active) {
            distance = npc_distance(npc->x, npc->y, target->x, target->y);
            if (distance <= npc->definition->awareness_range)
                npc_move_toward(npc, target->x, target->y, intent);
            else if (npc->x != npc->home_x || npc->y != npc->home_y)
                npc_move_toward(npc, npc->home_x, npc->home_y, intent);
        }
        break;

    case RETRO_NPC_BEHAVIOR_CUSTOM:
        if (manager->on_think)
            manager->on_think(npc, target, intent, manager->user_data);
        break;

    case RETRO_NPC_BEHAVIOR_IDLE:
    default:
        break;
    }
    return 0;
}

static void npc_choose_attack(
    retro_npc_t *npc,
    const retro_npc_target_t *target,
    retro_npc_intent_t *intent)
{
    uint16_t distance;

    if (!target || !target->active || npc->action_timer ||
        npc->disposition != RETRO_NPC_HOSTILE ||
        intent->event != RETRO_NPC_EVENT_NONE)
        return;
    distance = npc_distance(npc->x, npc->y, target->x, target->y);
    if ((npc->services & RETRO_NPC_SERVICE_MELEE) &&
        distance <= npc->definition->melee_range) {
        intent->event = RETRO_NPC_EVENT_MELEE;
        intent->payload = npc->definition->user_data;
        intent->dx = 0;
        intent->dy = 0;
    } else if ((npc->services & RETRO_NPC_SERVICE_RANGED) &&
               distance <= npc->definition->ranged_range) {
        intent->event = RETRO_NPC_EVENT_RANGED;
        intent->payload = npc->definition->user_data;
        intent->dx = 0;
        intent->dy = 0;
    }
}

static uint8_t npc_apply_movement(
    retro_npc_manager_t *manager,
    retro_npc_t *npc,
    const retro_npc_intent_t *intent)
{
    int16_t result_x;
    int16_t result_y;
    uint8_t moved;

    if (!intent->dx && !intent->dy) return 0;
    result_x = npc_add_saturated(npc->x, intent->dx);
    result_y = npc_add_saturated(npc->y, intent->dy);
    if (manager->on_move) {
        manager->on_move(npc, intent->dx, intent->dy,
                         &result_x, &result_y, manager->user_data);
    }
    moved = result_x != npc->x || result_y != npc->y;
    npc_face_movement(npc,
                      npc_delta_saturated(result_x, npc->x),
                      npc_delta_saturated(result_y, npc->y));
    npc->x = result_x;
    npc->y = result_y;
    return moved;
}

int retro_npc_manager_init(
    retro_npc_manager_t *manager,
    const retro_npc_definition_t *definitions,
    uint8_t definition_count)
{
    uint8_t first;
    uint8_t second;

    if (!manager || !definitions || !definition_count) return -1;
    for (first = 0; first < definition_count; first++) {
        const retro_npc_definition_t *definition = &definitions[first];

        if (definition->behavior > RETRO_NPC_BEHAVIOR_CUSTOM ||
            definition->disposition > RETRO_NPC_HOSTILE ||
            (definition->primary_service & ~definition->services) != 0 ||
            (definition->primary_service &&
             (definition->primary_service &
              (definition->primary_service - 1u)) != 0))
            return -1;
        for (second = (uint8_t)(first + 1); second < definition_count; second++) {
            if (definition->type == definitions[second].type) return -1;
        }
    }
    memset(manager, 0, sizeof(*manager));
    manager->definitions = definitions;
    manager->definition_count = definition_count;
    return 0;
}

void retro_npc_manager_reset(retro_npc_manager_t *manager)
{
    if (!manager) return;
    memset(manager->npcs, 0, sizeof(manager->npcs));
    manager->active_count = 0;
}

void retro_npc_manager_set_callbacks(
    retro_npc_manager_t *manager,
    retro_npc_move_callback_t on_move,
    retro_npc_event_callback_t on_event,
    retro_npc_think_callback_t on_think,
    void *user_data)
{
    if (!manager) return;
    manager->on_move = on_move;
    manager->on_event = on_event;
    manager->on_think = on_think;
    manager->user_data = user_data;
}

retro_npc_t *retro_npc_spawn(
    retro_npc_manager_t *manager,
    uint8_t type,
    int16_t x,
    int16_t y)
{
    const retro_npc_definition_t *definition;
    retro_npc_t *npc;
    uint8_t index;

    if (!manager || manager->active_count >= RETRO_NPC_MAX) return NULL;
    definition = npc_find_definition(manager, type);
    if (!definition) return NULL;
    for (index = 0; index < RETRO_NPC_MAX; index++) {
        npc = &manager->npcs[index];
        if (npc->active) continue;
        memset(npc, 0, sizeof(*npc));
        npc->definition = definition;
        npc->x = npc->home_x = x;
        npc->y = npc->home_y = y;
        npc->services = definition->services;
        npc->behavior = definition->behavior;
        npc->disposition = definition->disposition;
        npc->facing = RETRO_NPC_FACING_SOUTH;
        npc->random_state = (uint16_t)(
            0xA361u ^ ((uint16_t)type << 8) ^
            (uint16_t)x ^ ((uint16_t)y << 1));
        if (!npc->random_state) npc->random_state = 1;
        npc->active = 1;
        manager->active_count++;
        return npc;
    }
    return NULL;
}

void retro_npc_despawn(
    retro_npc_manager_t *manager,
    retro_npc_t *npc)
{
    if (!manager || !npc || !npc->active) return;
    memset(npc, 0, sizeof(*npc));
    if (manager->active_count) manager->active_count--;
}

void retro_npc_manager_update(
    retro_npc_manager_t *manager,
    const retro_npc_target_t *target)
{
    retro_npc_intent_t intent;
    retro_npc_t *npc;
    uint8_t arrived;
    uint8_t moved;
    uint8_t index;

    if (!manager) return;
    for (index = 0; index < RETRO_NPC_MAX; index++) {
        npc = &manager->npcs[index];
        if (!npc->active) continue;
        if (npc->behavior_timer) npc->behavior_timer--;
        if (npc->action_timer) npc->action_timer--;
        memset(&intent, 0, sizeof(intent));
        arrived = npc_update_behavior(manager, npc, target, &intent);
        npc_choose_attack(npc, target, &intent);
        moved = npc_apply_movement(manager, npc, &intent);
        if (!npc->active) continue;
        npc->state = moved ? RETRO_NPC_STATE_MOVING : RETRO_NPC_STATE_IDLE;
        if (arrived) {
            npc_emit(manager, npc, target, RETRO_NPC_EVENT_ARRIVED,
                     0, npc->definition->user_data);
            if (!npc->active) continue;
        }
        if (intent.event != RETRO_NPC_EVENT_NONE) {
            uint16_t service = 0;

            npc->state = RETRO_NPC_STATE_ACTING;
            if (intent.event == RETRO_NPC_EVENT_MELEE)
                service = RETRO_NPC_SERVICE_MELEE;
            else if (intent.event == RETRO_NPC_EVENT_RANGED)
                service = RETRO_NPC_SERVICE_RANGED;
            if (intent.event == RETRO_NPC_EVENT_MELEE ||
                intent.event == RETRO_NPC_EVENT_RANGED)
                npc->action_timer = npc->definition->action_cooldown;
            npc_emit(manager, npc, target,
                     (retro_npc_event_type_t)intent.event,
                     service, intent.payload);
        }
    }
}

retro_npc_t *retro_npc_manager_find_interaction(
    retro_npc_manager_t *manager,
    const retro_npc_target_t *target)
{
    retro_npc_t *nearest = NULL;
    uint16_t nearest_distance = 65535u;
    uint16_t distance;
    uint8_t index;

    if (!manager || !target || !target->active) return NULL;
    for (index = 0; index < RETRO_NPC_MAX; index++) {
        retro_npc_t *npc = &manager->npcs[index];

        if (!npc->active ||
            !(npc->services & RETRO_NPC_SERVICE_INTERACTION_MASK))
            continue;
        distance = npc_distance(npc->x, npc->y, target->x, target->y);
        if (distance <= npc->definition->interaction_range &&
            distance < nearest_distance) {
            nearest = npc;
            nearest_distance = distance;
        }
    }
    return nearest;
}

retro_npc_t *retro_npc_manager_interact(
    retro_npc_manager_t *manager,
    const retro_npc_target_t *target)
{
    retro_npc_t *nearest = retro_npc_manager_find_interaction(
        manager, target);

    if (nearest) {
        uint16_t primary_service = nearest->definition->primary_service;

        if (!(nearest->services & primary_service)) primary_service = 0;
        npc_emit(manager, nearest, target, RETRO_NPC_EVENT_INTERACT,
                 primary_service,
                 nearest->definition->user_data);
    }
    return nearest;
}

int retro_npc_request_service(
    retro_npc_manager_t *manager,
    retro_npc_t *npc,
    const retro_npc_target_t *target,
    uint16_t service)
{
    if (!manager || !npc || !npc->active || !service ||
        (service & (service - 1u)) != 0 ||
        !(npc->services & service))
        return 0;
    npc_emit(manager, npc, target, RETRO_NPC_EVENT_SERVICE,
             service, npc->definition->user_data);
    return 1;
}

void retro_npc_set_position(retro_npc_t *npc, int16_t x, int16_t y)
{
    if (!npc) return;
    npc->x = x;
    npc->y = y;
}

void retro_npc_set_home(retro_npc_t *npc, int16_t x, int16_t y)
{
    if (!npc) return;
    npc->home_x = x;
    npc->home_y = y;
}

void retro_npc_set_behavior(retro_npc_t *npc, retro_npc_behavior_t behavior)
{
    if (!npc || behavior > RETRO_NPC_BEHAVIOR_CUSTOM) return;
    npc->behavior = (uint8_t)behavior;
    npc->behavior_timer = 0;
    npc->wander_dx = 0;
    npc->wander_dy = 0;
}

void retro_npc_set_disposition(
    retro_npc_t *npc,
    retro_npc_disposition_t disposition)
{
    if (!npc || disposition > RETRO_NPC_HOSTILE) return;
    npc->disposition = (uint8_t)disposition;
}

void retro_npc_set_services(retro_npc_t *npc, uint16_t services)
{
    if (!npc) return;
    npc->services = services;
}

int retro_npc_set_path(
    retro_npc_t *npc,
    const retro_path_keyframe_t *keyframes,
    uint8_t count,
    retro_path_mode_t mode)
{
    if (!npc || !keyframes || count < 2 ||
        count > RETRO_PATH_MAX_KEYFRAMES || mode > RETRO_PATH_PINGPONG)
        return -1;
    retro_path_init(&npc->path, keyframes, count, mode);
    npc->path_attached = 1;
    npc->path_finished_reported = 0;
    return 0;
}

void retro_npc_clear_path(retro_npc_t *npc)
{
    if (!npc) return;
    memset(&npc->path, 0, sizeof(npc->path));
    npc->path_attached = 0;
    npc->path_finished_reported = 0;
}

uint8_t retro_npc_manager_active_count(const retro_npc_manager_t *manager)
{
    return manager ? manager->active_count : 0;
}
