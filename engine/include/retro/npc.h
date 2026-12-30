/*
 * npc.h - Allocation-free RPG NPC behavior and interaction coordination
 *
 * NPCs produce movement intents and semantic events. Games retain ownership
 * of rendering, collision resolution, dialogue, inventory, quests, economy,
 * damage, projectiles, and persistent world state.
 */

#ifndef RETRO_NPC_H
#define RETRO_NPC_H

#include <stdint.h>
#include "retro/path.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RETRO_NPC_MAX 16

#define RETRO_NPC_SERVICE_TALK       0x0001u
#define RETRO_NPC_SERVICE_TRADE      0x0002u
#define RETRO_NPC_SERVICE_GIVE       0x0004u
#define RETRO_NPC_SERVICE_STEAL      0x0008u
#define RETRO_NPC_SERVICE_HINT       0x0010u
#define RETRO_NPC_SERVICE_QUEST      0x0020u
#define RETRO_NPC_SERVICE_MELEE      0x0040u
#define RETRO_NPC_SERVICE_RANGED     0x0080u
#define RETRO_NPC_SERVICE_INTERACTION_MASK 0x003Fu

typedef enum {
    RETRO_NPC_FRIENDLY = 0,
    RETRO_NPC_NEUTRAL,
    RETRO_NPC_HOSTILE
} retro_npc_disposition_t;

typedef enum {
    RETRO_NPC_BEHAVIOR_IDLE = 0,
    RETRO_NPC_BEHAVIOR_PATH,
    RETRO_NPC_BEHAVIOR_WANDER,
    RETRO_NPC_BEHAVIOR_FOLLOW,
    RETRO_NPC_BEHAVIOR_FLEE,
    RETRO_NPC_BEHAVIOR_GUARD,
    RETRO_NPC_BEHAVIOR_CUSTOM
} retro_npc_behavior_t;

typedef enum {
    RETRO_NPC_STATE_IDLE = 0,
    RETRO_NPC_STATE_MOVING,
    RETRO_NPC_STATE_ACTING
} retro_npc_state_t;

typedef enum {
    RETRO_NPC_FACING_SOUTH = 0,
    RETRO_NPC_FACING_WEST,
    RETRO_NPC_FACING_EAST,
    RETRO_NPC_FACING_NORTH
} retro_npc_facing_t;

typedef enum {
    RETRO_NPC_EVENT_NONE = 0,
    RETRO_NPC_EVENT_INTERACT,
    RETRO_NPC_EVENT_SERVICE,
    RETRO_NPC_EVENT_ARRIVED,
    RETRO_NPC_EVENT_MELEE,
    RETRO_NPC_EVENT_RANGED,
    RETRO_NPC_EVENT_CUSTOM
} retro_npc_event_type_t;

typedef struct retro_npc_definition {
    uint8_t type;
    uint8_t behavior;
    uint8_t disposition;
    uint8_t speed;
    uint16_t services;
    uint16_t primary_service;
    uint8_t interaction_range;
    uint8_t awareness_range;
    uint8_t melee_range;
    uint8_t ranged_range;
    uint8_t action_cooldown;
    uint8_t roam_radius;
    uint16_t user_data;
} retro_npc_definition_t;

typedef struct retro_npc_target {
    int16_t x;
    int16_t y;
    uint16_t user_data;
    uint8_t active;
} retro_npc_target_t;

typedef struct retro_npc_intent {
    int16_t dx;
    int16_t dy;
    uint16_t payload;
    uint8_t event;
} retro_npc_intent_t;

typedef struct retro_npc {
    const retro_npc_definition_t *definition;
    retro_path_t path;
    int16_t x;
    int16_t y;
    int16_t home_x;
    int16_t home_y;
    uint16_t services;
    uint16_t behavior_timer;
    uint16_t action_timer;
    uint16_t random_state;
    int8_t wander_dx;
    int8_t wander_dy;
    uint8_t behavior;
    uint8_t disposition;
    uint8_t state;
    uint8_t facing;
    uint8_t path_attached;
    uint8_t path_finished_reported;
    uint8_t active;
} retro_npc_t;

typedef struct retro_npc_event {
    retro_npc_t *npc;
    retro_npc_target_t target;
    uint16_t services;
    uint16_t service;
    uint16_t payload;
    uint8_t type;
} retro_npc_event_t;

typedef void (*retro_npc_move_callback_t)(
    retro_npc_t *npc,
    int16_t dx,
    int16_t dy,
    int16_t *result_x,
    int16_t *result_y,
    void *user_data);

typedef void (*retro_npc_event_callback_t)(
    const retro_npc_event_t *event,
    void *user_data);

typedef void (*retro_npc_think_callback_t)(
    retro_npc_t *npc,
    const retro_npc_target_t *target,
    retro_npc_intent_t *intent,
    void *user_data);

typedef struct retro_npc_manager {
    const retro_npc_definition_t *definitions;
    retro_npc_t npcs[RETRO_NPC_MAX];
    retro_npc_move_callback_t on_move;
    retro_npc_event_callback_t on_event;
    retro_npc_think_callback_t on_think;
    void *user_data;
    uint8_t definition_count;
    uint8_t active_count;
} retro_npc_manager_t;

int retro_npc_manager_init(
    retro_npc_manager_t *manager,
    const retro_npc_definition_t *definitions,
    uint8_t definition_count);

void retro_npc_manager_reset(retro_npc_manager_t *manager);

void retro_npc_manager_set_callbacks(
    retro_npc_manager_t *manager,
    retro_npc_move_callback_t on_move,
    retro_npc_event_callback_t on_event,
    retro_npc_think_callback_t on_think,
    void *user_data);

retro_npc_t *retro_npc_spawn(
    retro_npc_manager_t *manager,
    uint8_t type,
    int16_t x,
    int16_t y);

void retro_npc_despawn(
    retro_npc_manager_t *manager,
    retro_npc_t *npc);

void retro_npc_manager_update(
    retro_npc_manager_t *manager,
    const retro_npc_target_t *target);

/** Return the nearest in-range interactive NPC without emitting an event. */
retro_npc_t *retro_npc_manager_find_interaction(
    retro_npc_manager_t *manager,
    const retro_npc_target_t *target);

retro_npc_t *retro_npc_manager_interact(
    retro_npc_manager_t *manager,
    const retro_npc_target_t *target);

int retro_npc_request_service(
    retro_npc_manager_t *manager,
    retro_npc_t *npc,
    const retro_npc_target_t *target,
    uint16_t service);

void retro_npc_set_position(retro_npc_t *npc, int16_t x, int16_t y);
void retro_npc_set_home(retro_npc_t *npc, int16_t x, int16_t y);
void retro_npc_set_behavior(retro_npc_t *npc, retro_npc_behavior_t behavior);
void retro_npc_set_disposition(
    retro_npc_t *npc,
    retro_npc_disposition_t disposition);
void retro_npc_set_services(retro_npc_t *npc, uint16_t services);

int retro_npc_set_path(
    retro_npc_t *npc,
    const retro_path_keyframe_t *keyframes,
    uint8_t count,
    retro_path_mode_t mode);

void retro_npc_clear_path(retro_npc_t *npc);
uint8_t retro_npc_manager_active_count(const retro_npc_manager_t *manager);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_NPC_H */
