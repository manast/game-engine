/*
 * level.c - Level and goal management implementation
 */

#include "retro/level.h"
#include <string.h>

/*============================================================================
 * GOAL INITIALIZATION
 *============================================================================*/

void retro_goal_init(retro_goal_t *goal)
{
    memset(goal, 0, sizeof(retro_goal_t));
    goal->type = GOAL_TYPE_NONE;
    goal->state = GOAL_STATE_INACTIVE;
    goal->required = 1;  /* Default to required */
    goal->show_progress = 1;
}

void retro_goal_init_kill(retro_goal_t *goal, uint16_t kill_count)
{
    retro_goal_init(goal);
    goal->type = GOAL_TYPE_KILL;
    goal->state = GOAL_STATE_ACTIVE;
    goal->target = kill_count;
}

void retro_goal_init_collect(retro_goal_t *goal, uint16_t item_count)
{
    retro_goal_init(goal);
    goal->type = GOAL_TYPE_COLLECT;
    goal->state = GOAL_STATE_ACTIVE;
    goal->target = item_count;
}

void retro_goal_init_reach(retro_goal_t *goal,
                           int16_t x, int16_t y,
                           int16_t w, int16_t h)
{
    retro_goal_init(goal);
    goal->type = GOAL_TYPE_REACH;
    goal->state = GOAL_STATE_ACTIVE;
    goal->target = 1;  /* Boolean: reached or not */
    goal->zone_x = x;
    goal->zone_y = y;
    goal->zone_w = w;
    goal->zone_h = h;
    goal->show_progress = 0;  /* No progress bar for reach goals */
}

void retro_goal_init_survive(retro_goal_t *goal, uint16_t frames)
{
    retro_goal_init(goal);
    goal->type = GOAL_TYPE_SURVIVE;
    goal->state = GOAL_STATE_ACTIVE;
    goal->target = frames;
}

void retro_goal_init_destroy(retro_goal_t *goal, uint16_t destroy_count)
{
    retro_goal_init(goal);
    goal->type = GOAL_TYPE_DESTROY;
    goal->state = GOAL_STATE_ACTIVE;
    goal->target = destroy_count;
}

void retro_goal_init_protect(retro_goal_t *goal, uint16_t frames)
{
    retro_goal_init(goal);
    goal->type = GOAL_TYPE_PROTECT;
    goal->state = GOAL_STATE_ACTIVE;
    goal->target = frames;
}

void retro_goal_init_custom(retro_goal_t *goal, uint16_t target)
{
    retro_goal_init(goal);
    goal->type = GOAL_TYPE_CUSTOM;
    goal->state = GOAL_STATE_ACTIVE;
    goal->target = target;
}

/*============================================================================
 * GOAL CONFIGURATION
 *============================================================================*/

void retro_goal_set_id(retro_goal_t *goal, uint8_t id)
{
    goal->id = id;
}

void retro_goal_set_required(retro_goal_t *goal, uint8_t required)
{
    goal->required = required;
}

void retro_goal_set_hidden(retro_goal_t *goal, uint8_t hidden)
{
    goal->hidden = hidden;
}

void retro_goal_set_description(retro_goal_t *goal, const char *desc)
{
    goal->description = desc;
}

/*============================================================================
 * GOAL PROGRESS
 *============================================================================*/

int retro_goal_add_progress(retro_goal_t *goal, uint16_t amount)
{
    if (goal->state != GOAL_STATE_ACTIVE) {
        return 0;
    }
    
    goal->current += amount;
    
    if (goal->current >= goal->target) {
        goal->current = goal->target;
        goal->state = GOAL_STATE_COMPLETE;
        return 1;
    }
    
    return 0;
}

int retro_goal_set_progress(retro_goal_t *goal, uint16_t value)
{
    if (goal->state != GOAL_STATE_ACTIVE) {
        return 0;
    }
    
    goal->current = value;
    
    if (goal->current >= goal->target) {
        goal->current = goal->target;
        goal->state = GOAL_STATE_COMPLETE;
        return 1;
    }
    
    return 0;
}

int retro_goal_check_reach(retro_goal_t *goal,
                           int16_t entity_x, int16_t entity_y,
                           int16_t entity_w, int16_t entity_h)
{
    int16_t zone_right, zone_bottom;
    int16_t entity_right, entity_bottom;
    
    if (goal->type != GOAL_TYPE_REACH || goal->state != GOAL_STATE_ACTIVE) {
        return 0;
    }
    
    zone_right = goal->zone_x + goal->zone_w;
    zone_bottom = goal->zone_y + goal->zone_h;
    entity_right = entity_x + entity_w;
    entity_bottom = entity_y + entity_h;
    
    /* Check AABB overlap */
    if (entity_x < zone_right && entity_right > goal->zone_x &&
        entity_y < zone_bottom && entity_bottom > goal->zone_y) {
        goal->current = 1;
        goal->state = GOAL_STATE_COMPLETE;
        return 1;
    }
    
    return 0;
}

void retro_goal_complete(retro_goal_t *goal)
{
    if (goal->state == GOAL_STATE_ACTIVE) {
        goal->current = goal->target;
        goal->state = GOAL_STATE_COMPLETE;
    }
}

void retro_goal_fail(retro_goal_t *goal)
{
    if (goal->state == GOAL_STATE_ACTIVE) {
        goal->state = GOAL_STATE_FAILED;
    }
}

void retro_goal_activate(retro_goal_t *goal)
{
    if (goal->state == GOAL_STATE_INACTIVE) {
        goal->state = GOAL_STATE_ACTIVE;
    }
}

/*============================================================================
 * GOAL QUERIES
 *============================================================================*/

int retro_goal_is_active(const retro_goal_t *goal)
{
    return goal->state == GOAL_STATE_ACTIVE;
}

int retro_goal_is_complete(const retro_goal_t *goal)
{
    return goal->state == GOAL_STATE_COMPLETE;
}

int retro_goal_is_failed(const retro_goal_t *goal)
{
    return goal->state == GOAL_STATE_FAILED;
}

uint16_t retro_goal_get_progress(const retro_goal_t *goal)
{
    return goal->current;
}

uint16_t retro_goal_get_target(const retro_goal_t *goal)
{
    return goal->target;
}

/*============================================================================
 * LEVEL INITIALIZATION
 *============================================================================*/

void retro_level_init(retro_level_t *level,
                      retro_goal_t *goals,
                      uint8_t goal_count,
                      uint8_t goals_required)
{
    memset(level, 0, sizeof(retro_level_t));
    level->current_room_index = RETRO_LEVEL_NO_ROOM;
    level->state = LEVEL_STATE_LOADING;
    level->goals = goals;
    level->goal_count = goal_count;
    level->goals_required = goals_required;
    level->allow_fail_optional = 1;
}

void retro_level_init_ex(retro_level_t *level,
                         retro_goal_t *goals,
                         uint8_t goal_count,
                         const retro_level_config_t *config)
{
    memset(level, 0, sizeof(retro_level_t));
    level->current_room_index = RETRO_LEVEL_NO_ROOM;
    level->state = LEVEL_STATE_LOADING;
    level->goals = goals;
    level->goal_count = goal_count;
    level->goals_required = config->goals_required;
    level->allow_fail_optional = config->allow_fail_optional;
    level->time_remaining = config->time_limit_frames;
    level->on_complete = config->on_complete;
    level->on_goal_complete = config->on_goal_complete;
}

void retro_level_set_id(retro_level_t *level, uint8_t id)
{
    level->id = id;
}

void retro_level_set_time_limit(retro_level_t *level, uint16_t frames)
{
    level->time_remaining = frames;
}

void retro_level_set_complete_callback(retro_level_t *level,
                                       retro_level_complete_fn callback)
{
    level->on_complete = callback;
}

void retro_level_set_goal_callback(retro_level_t *level,
                                   retro_goal_complete_fn callback)
{
    level->on_goal_complete = callback;
}

/*============================================================================
 * ROOM MANAGEMENT
 *============================================================================*/

void retro_level_set_rooms(retro_level_t *level,
                           const retro_level_room_t *rooms,
                           uint8_t room_count,
                           retro_level_room_load_fn load_callback,
                           retro_level_room_unload_fn unload_callback,
                           void *user_data)
{
    if (!level) return;

    retro_level_leave_room(level);
    level->rooms = rooms;
    level->room_count = rooms ? room_count : 0;
    level->on_room_load = load_callback;
    level->on_room_unload = unload_callback;
    level->room_user_data = user_data;
}

const retro_level_room_t *retro_level_find_room(
    const retro_level_t *level, uint8_t room_id)
{
    uint8_t i;

    if (!level || !level->rooms) return (const retro_level_room_t *)0;
    for (i = 0; i < level->room_count; i++) {
        if (level->rooms[i].id == room_id) return &level->rooms[i];
    }
    return (const retro_level_room_t *)0;
}

const retro_level_room_t *retro_level_get_current_room(
    const retro_level_t *level)
{
    if (!level || !level->rooms ||
        level->current_room_index >= level->room_count) {
        return (const retro_level_room_t *)0;
    }
    return &level->rooms[level->current_room_index];
}

void retro_level_leave_room(retro_level_t *level)
{
    const retro_level_room_t *room;

    if (!level) return;
    room = retro_level_get_current_room(level);
    if (!room) {
        level->current_room_index = RETRO_LEVEL_NO_ROOM;
        level->room_transitioning = 0;
        return;
    }

    level->room_transitioning = 1;
    if (level->on_room_unload)
        level->on_room_unload(level->id, room, level->room_user_data);
    level->current_room_index = RETRO_LEVEL_NO_ROOM;
    level->room_transitioning = 0;
}

int retro_level_enter_room(retro_level_t *level, uint8_t room_id)
{
    const retro_level_room_t *room;
    const retro_level_room_t *current;
    uint8_t index;

    if (!level || !level->rooms || level->room_transitioning) return 0;
    current = retro_level_get_current_room(level);
    if (current && current->id == room_id) return 1;

    room = retro_level_find_room(level, room_id);
    if (!room) return 0;
    index = (uint8_t)(room - level->rooms);

    level->room_transitioning = 1;
    if (current && level->on_room_unload)
        level->on_room_unload(level->id, current, level->room_user_data);
    level->current_room_index = index;

    if (level->on_room_load &&
        !level->on_room_load(level->id, room, level->room_user_data)) {
        level->current_room_index = RETRO_LEVEL_NO_ROOM;
        level->room_transitioning = 0;
        return 0;
    }

    level->room_transitioning = 0;
    return 1;
}

int retro_level_is_room_transitioning(const retro_level_t *level)
{
    return level && level->room_transitioning;
}

/*============================================================================
 * LEVEL CONTROL
 *============================================================================*/

void retro_level_start(retro_level_t *level)
{
    if (level->state == LEVEL_STATE_LOADING || 
        level->state == LEVEL_STATE_INTRO) {
        level->state = LEVEL_STATE_PLAYING;
        level->time_elapsed = 0;
    }
}

void retro_level_pause(retro_level_t *level)
{
    if (level->state == LEVEL_STATE_PLAYING) {
        level->state = LEVEL_STATE_PAUSED;
    }
}

void retro_level_resume(retro_level_t *level)
{
    if (level->state == LEVEL_STATE_PAUSED) {
        level->state = LEVEL_STATE_PLAYING;
    }
}

void retro_level_force_complete(retro_level_t *level)
{
    if (level->state == LEVEL_STATE_PLAYING) {
        level->state = LEVEL_STATE_COMPLETE;
        level->just_completed = 1;
        if (level->on_complete) {
            level->on_complete(level->id, 1);
        }
    }
}

void retro_level_force_fail(retro_level_t *level)
{
    if (level->state == LEVEL_STATE_PLAYING) {
        level->state = LEVEL_STATE_FAILED;
        level->just_failed = 1;
        if (level->on_complete) {
            level->on_complete(level->id, 0);
        }
    }
}

void retro_level_reset(retro_level_t *level)
{
    uint8_t i;
    
    level->state = LEVEL_STATE_LOADING;
    level->goals_completed = 0;
    level->required_completed = 0;
    level->time_elapsed = 0;
    level->just_completed = 0;
    level->just_failed = 0;
    
    /* Reset all goals */
    for (i = 0; i < level->goal_count; i++) {
        level->goals[i].current = 0;
        if (level->goals[i].hidden) {
            level->goals[i].state = GOAL_STATE_INACTIVE;
        } else {
            level->goals[i].state = GOAL_STATE_ACTIVE;
        }
    }
}

/*============================================================================
 * LEVEL UPDATE
 *============================================================================*/

/*
 * Internal: count completed goals and check completion conditions
 */
static void level_check_completion(retro_level_t *level)
{
    uint8_t i;
    uint8_t completed = 0;
    uint8_t required_completed = 0;
    uint8_t required_failed = 0;
    
    for (i = 0; i < level->goal_count; i++) {
        retro_goal_t *goal = &level->goals[i];
        
        if (goal->state == GOAL_STATE_COMPLETE) {
            completed++;
            if (goal->required) {
                required_completed++;
            }
        } else if (goal->state == GOAL_STATE_FAILED) {
            if (goal->required) {
                required_failed++;
            }
        }
    }
    
    level->goals_completed = completed;
    level->required_completed = required_completed;
    
    /* Check for failure: required goal failed */
    if (required_failed > 0 && !level->allow_fail_optional) {
        level->state = LEVEL_STATE_FAILED;
        level->just_failed = 1;
        if (level->on_complete) {
            level->on_complete(level->id, 0);
        }
        return;
    }
    
    /* Check for completion: enough goals completed */
    if (completed >= level->goals_required) {
        level->state = LEVEL_STATE_COMPLETE;
        level->just_completed = 1;
        if (level->on_complete) {
            level->on_complete(level->id, 1);
        }
    }
}

int retro_level_update(retro_level_t *level)
{
    uint8_t i;
    
    /* Clear one-frame flags */
    level->just_completed = 0;
    level->just_failed = 0;
    
    /* Only update when playing */
    if (level->state != LEVEL_STATE_PLAYING) {
        return 0;
    }
    
    /* Update time */
    level->time_elapsed++;
    
    /* Check time limit */
    if (level->time_remaining > 0) {
        level->time_remaining--;
        if (level->time_remaining == 0) {
            level->state = LEVEL_STATE_FAILED;
            level->just_failed = 1;
            if (level->on_complete) {
                level->on_complete(level->id, 0);
            }
            return 1;
        }
    }
    
    /* Update time-based goals (survive, protect) */
    for (i = 0; i < level->goal_count; i++) {
        retro_goal_t *goal = &level->goals[i];
        
        if (goal->state != GOAL_STATE_ACTIVE) {
            continue;
        }
        
        switch (goal->type) {
            case GOAL_TYPE_SURVIVE:
                goal->current++;
                if (goal->current >= goal->target) {
                    goal->current = goal->target;
                    goal->state = GOAL_STATE_COMPLETE;
                    if (level->on_goal_complete) {
                        level->on_goal_complete(goal->id, 1);
                    }
                }
                break;
                
            case GOAL_TYPE_PROTECT:
                goal->current++;
                if (goal->current >= goal->target) {
                    goal->current = goal->target;
                    goal->state = GOAL_STATE_COMPLETE;
                    if (level->on_goal_complete) {
                        level->on_goal_complete(goal->id, 1);
                    }
                }
                break;
                
            default:
                break;
        }
    }
    
    /* Check completion conditions */
    level_check_completion(level);
    
    return level->just_completed || level->just_failed;
}

void retro_level_check_reach_goals(retro_level_t *level,
                                   int16_t player_x, int16_t player_y,
                                   int16_t player_w, int16_t player_h)
{
    uint8_t i;
    
    if (level->state != LEVEL_STATE_PLAYING) {
        return;
    }
    
    for (i = 0; i < level->goal_count; i++) {
        retro_goal_t *goal = &level->goals[i];
        
        if (goal->type == GOAL_TYPE_REACH && goal->state == GOAL_STATE_ACTIVE) {
            if (retro_goal_check_reach(goal, player_x, player_y, player_w, player_h)) {
                if (level->on_goal_complete) {
                    level->on_goal_complete(goal->id, 1);
                }
            }
        }
    }
}

/*============================================================================
 * LEVEL QUERIES
 *============================================================================*/

int retro_level_is_playing(const retro_level_t *level)
{
    return level->state == LEVEL_STATE_PLAYING;
}

int retro_level_is_paused(const retro_level_t *level)
{
    return level->state == LEVEL_STATE_PAUSED;
}

int retro_level_is_complete(const retro_level_t *level)
{
    return level->state == LEVEL_STATE_COMPLETE;
}

int retro_level_is_failed(const retro_level_t *level)
{
    return level->state == LEVEL_STATE_FAILED;
}

uint8_t retro_level_get_goals_completed(const retro_level_t *level)
{
    return level->goals_completed;
}

uint8_t retro_level_get_goals_required(const retro_level_t *level)
{
    return level->goals_required;
}

uint16_t retro_level_get_time_remaining(const retro_level_t *level)
{
    return level->time_remaining;
}

uint16_t retro_level_get_time_elapsed(const retro_level_t *level)
{
    return level->time_elapsed;
}

retro_goal_t* retro_level_find_goal(retro_level_t *level, uint8_t goal_id)
{
    uint8_t i;
    
    for (i = 0; i < level->goal_count; i++) {
        if (level->goals[i].id == goal_id) {
            return &level->goals[i];
        }
    }
    
    return (retro_goal_t*)0;
}

/*============================================================================
 * DEBUG
 *============================================================================*/

const char* retro_goal_type_name(retro_goal_type_t type)
{
    switch (type) {
        case GOAL_TYPE_NONE:    return "NONE";
        case GOAL_TYPE_KILL:    return "KILL";
        case GOAL_TYPE_COLLECT: return "COLLECT";
        case GOAL_TYPE_REACH:   return "REACH";
        case GOAL_TYPE_SURVIVE: return "SURVIVE";
        case GOAL_TYPE_DESTROY: return "DESTROY";
        case GOAL_TYPE_PROTECT: return "PROTECT";
        case GOAL_TYPE_CUSTOM:  return "CUSTOM";
        default:                return "UNKNOWN";
    }
}

const char* retro_goal_state_name(retro_goal_state_t state)
{
    switch (state) {
        case GOAL_STATE_INACTIVE: return "INACTIVE";
        case GOAL_STATE_ACTIVE:   return "ACTIVE";
        case GOAL_STATE_COMPLETE: return "COMPLETE";
        case GOAL_STATE_FAILED:   return "FAILED";
        default:                  return "UNKNOWN";
    }
}

const char* retro_level_state_name(retro_level_state_t state)
{
    switch (state) {
        case LEVEL_STATE_LOADING:  return "LOADING";
        case LEVEL_STATE_INTRO:    return "INTRO";
        case LEVEL_STATE_PLAYING:  return "PLAYING";
        case LEVEL_STATE_PAUSED:   return "PAUSED";
        case LEVEL_STATE_COMPLETE: return "COMPLETE";
        case LEVEL_STATE_FAILED:   return "FAILED";
        case LEVEL_STATE_EXITING:  return "EXITING";
        default:                   return "UNKNOWN";
    }
}
