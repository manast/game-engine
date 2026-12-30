/*
 * level.h - Level and goal management system
 *
 * Provides level state machine with goal tracking:
 * - Multiple goal types (kill, collect, reach, survive, custom)
 * - Required vs optional goals
 * - Flexible completion conditions (e.g., "complete 3 of 5 goals")
 * - Progress tracking with callbacks
 *
 * Usage:
 *   retro_level_t level;
 *   retro_goal_t goals[3];
 *   
 *   // Define goals
 *   retro_goal_init_kill(&goals[0], 10);      // Kill 10 enemies
 *   retro_goal_init_collect(&goals[1], 5);    // Collect 5 items
 *   retro_goal_init_reach(&goals[2], 500, 100, 32, 32);  // Reach exit zone
 *   
 *   // Initialize level: need 2 of 3 goals to complete
 *   retro_level_init(&level, goals, 3, 2);
 *   
 *   // In game loop:
 *   retro_goal_add_progress(&goals[0], 1);    // Killed an enemy
 *   retro_level_update(&level);               // Check completion
 *   
 *   if (retro_level_is_complete(&level)) {
 *       // Transition to next level
 *   }
 */

#ifndef RETRO_LEVEL_H
#define RETRO_LEVEL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * CONSTANTS
 *============================================================================*/

#define RETRO_MAX_GOALS_PER_LEVEL  16   /* Maximum goals in a level */
#define RETRO_LEVEL_NO_ROOM        0xFFu

/*============================================================================
 * ROOM DATA AND LIFECYCLE
 *============================================================================*/

/*
 * Static room metadata owned by the game. The content pointer may reference
 * any game-specific immutable room data, such as tilemaps, depth objects,
 * triggers, encounters, and asset manifests.
 */
typedef struct {
    uint8_t id;
    int16_t world_x;
    int16_t world_y;
    uint16_t world_width;
    uint16_t world_height;
    int16_t spawn_x;
    int16_t spawn_y;
    const void *content;
} retro_level_room_t;

/* Return non-zero when the room loaded successfully. */
typedef int (*retro_level_room_load_fn)(uint8_t level_id,
                                        const retro_level_room_t *room,
                                        void *user_data);

typedef void (*retro_level_room_unload_fn)(uint8_t level_id,
                                           const retro_level_room_t *room,
                                           void *user_data);

/*============================================================================
 * GOAL TYPES
 *============================================================================*/

typedef enum {
    GOAL_TYPE_NONE = 0,         /* Empty/unused goal slot */
    GOAL_TYPE_KILL,             /* Kill N enemies */
    GOAL_TYPE_COLLECT,          /* Collect N items */
    GOAL_TYPE_REACH,            /* Reach a location/zone */
    GOAL_TYPE_SURVIVE,          /* Survive for N frames */
    GOAL_TYPE_DESTROY,          /* Destroy N objects */
    GOAL_TYPE_PROTECT,          /* Keep entity alive for N frames */
    GOAL_TYPE_CUSTOM            /* Custom goal (app-defined) */
} retro_goal_type_t;

/*============================================================================
 * GOAL STATE
 *============================================================================*/

typedef enum {
    GOAL_STATE_INACTIVE = 0,    /* Goal not yet active */
    GOAL_STATE_ACTIVE,          /* Goal in progress */
    GOAL_STATE_COMPLETE,        /* Goal completed successfully */
    GOAL_STATE_FAILED           /* Goal failed (for time-limited/protect goals) */
} retro_goal_state_t;

/*============================================================================
 * GOAL STRUCTURE
 *============================================================================*/

/*
 * Goal definition and progress tracking
 */
typedef struct {
    /* Goal identification */
    retro_goal_type_t type;
    uint8_t id;                 /* User-defined ID for lookup */
    
    /* State */
    retro_goal_state_t state;
    
    /* Progress tracking */
    uint16_t current;           /* Current progress value */
    uint16_t target;            /* Target value for completion */
    
    /* For REACH goals: zone coordinates */
    int16_t zone_x;
    int16_t zone_y;
    int16_t zone_w;
    int16_t zone_h;
    
    /* Flags */
    uint8_t required;           /* 1 = must complete, 0 = optional/bonus */
    uint8_t hidden;             /* 1 = don't show in UI until discovered */
    uint8_t show_progress;      /* 1 = show progress (e.g., "3/10") */
    
    /* Optional description for UI */
    const char *description;
} retro_goal_t;

/*============================================================================
 * LEVEL STATE
 *============================================================================*/

typedef enum {
    LEVEL_STATE_LOADING = 0,    /* Level is being loaded/initialized */
    LEVEL_STATE_INTRO,          /* Playing intro sequence */
    LEVEL_STATE_PLAYING,        /* Active gameplay */
    LEVEL_STATE_PAUSED,         /* Paused */
    LEVEL_STATE_COMPLETE,       /* Level completed successfully */
    LEVEL_STATE_FAILED,         /* Level failed (player died, time out) */
    LEVEL_STATE_EXITING         /* Transitioning to next level */
} retro_level_state_t;

/*
 * Level completion callback
 * Called when level state changes to COMPLETE or FAILED
 */
typedef void (*retro_level_complete_fn)(uint8_t level_id, uint8_t success);

/*
 * Goal completion callback
 * Called when any goal completes or fails
 */
typedef void (*retro_goal_complete_fn)(uint8_t goal_id, uint8_t success);

/*
 * Level configuration
 */
typedef struct {
    uint8_t goals_required;         /* Number of goals required to complete */
    uint8_t allow_fail_optional;    /* 1 = can complete even if optional goals fail */
    uint16_t time_limit_frames;     /* 0 = no time limit, else frames until fail */
    retro_level_complete_fn on_complete;
    retro_goal_complete_fn on_goal_complete;
} retro_level_config_t;

/*
 * Level state
 */
typedef struct {
    /* Level identification */
    uint8_t id;
    
    /* State */
    retro_level_state_t state;
    
    /* Goals */
    retro_goal_t *goals;
    uint8_t goal_count;
    uint8_t goals_required;
    uint8_t goals_completed;
    uint8_t required_completed;
    
    /* Timer */
    uint16_t time_remaining;        /* Frames remaining (0 = no limit) */
    uint16_t time_elapsed;          /* Frames since level start */
    
    /* Configuration */
    uint8_t allow_fail_optional;
    
    /* Callbacks */
    retro_level_complete_fn on_complete;
    retro_goal_complete_fn on_goal_complete;
    
    /* Flags */
    uint8_t just_completed;         /* Set for one frame when level completes */
    uint8_t just_failed;            /* Set for one frame when level fails */

    /* Optional room lifecycle */
    const retro_level_room_t *rooms;
    uint8_t room_count;
    uint8_t current_room_index;
    uint8_t room_transitioning;
    retro_level_room_load_fn on_room_load;
    retro_level_room_unload_fn on_room_unload;
    void *room_user_data;
} retro_level_t;

/*============================================================================
 * GOAL INITIALIZATION
 *============================================================================*/

/*
 * Initialize an empty goal
 */
void retro_goal_init(retro_goal_t *goal);

/*
 * Initialize a kill goal (kill N enemies)
 */
void retro_goal_init_kill(retro_goal_t *goal, uint16_t kill_count);

/*
 * Initialize a collect goal (collect N items)
 */
void retro_goal_init_collect(retro_goal_t *goal, uint16_t item_count);

/*
 * Initialize a reach goal (reach a zone)
 */
void retro_goal_init_reach(retro_goal_t *goal, 
                           int16_t x, int16_t y, 
                           int16_t w, int16_t h);

/*
 * Initialize a survive goal (survive for N frames)
 */
void retro_goal_init_survive(retro_goal_t *goal, uint16_t frames);

/*
 * Initialize a destroy goal (destroy N objects)
 */
void retro_goal_init_destroy(retro_goal_t *goal, uint16_t destroy_count);

/*
 * Initialize a protect goal (keep entity alive for N frames)
 */
void retro_goal_init_protect(retro_goal_t *goal, uint16_t frames);

/*
 * Initialize a custom goal
 */
void retro_goal_init_custom(retro_goal_t *goal, uint16_t target);

/*============================================================================
 * GOAL CONFIGURATION
 *============================================================================*/

/*
 * Set goal ID for lookup
 */
void retro_goal_set_id(retro_goal_t *goal, uint8_t id);

/*
 * Set goal as required (must complete to finish level)
 */
void retro_goal_set_required(retro_goal_t *goal, uint8_t required);

/*
 * Set goal as hidden until discovered
 */
void retro_goal_set_hidden(retro_goal_t *goal, uint8_t hidden);

/*
 * Set goal description for UI
 */
void retro_goal_set_description(retro_goal_t *goal, const char *desc);

/*============================================================================
 * GOAL PROGRESS
 *============================================================================*/

/*
 * Add progress to a goal (for kill, collect, destroy goals)
 * Returns 1 if goal just completed, 0 otherwise
 */
int retro_goal_add_progress(retro_goal_t *goal, uint16_t amount);

/*
 * Set progress directly (for custom goals)
 * Returns 1 if goal just completed, 0 otherwise
 */
int retro_goal_set_progress(retro_goal_t *goal, uint16_t value);

/*
 * Check if entity is in reach goal zone
 * Returns 1 if in zone, 0 otherwise
 */
int retro_goal_check_reach(retro_goal_t *goal, 
                           int16_t entity_x, int16_t entity_y,
                           int16_t entity_w, int16_t entity_h);

/*
 * Mark goal as complete manually
 */
void retro_goal_complete(retro_goal_t *goal);

/*
 * Mark goal as failed
 */
void retro_goal_fail(retro_goal_t *goal);

/*
 * Activate a goal (for hidden/timed goals)
 */
void retro_goal_activate(retro_goal_t *goal);

/*============================================================================
 * GOAL QUERIES
 *============================================================================*/

int retro_goal_is_active(const retro_goal_t *goal);
int retro_goal_is_complete(const retro_goal_t *goal);
int retro_goal_is_failed(const retro_goal_t *goal);
uint16_t retro_goal_get_progress(const retro_goal_t *goal);
uint16_t retro_goal_get_target(const retro_goal_t *goal);

/*============================================================================
 * LEVEL INITIALIZATION
 *============================================================================*/

/*
 * Initialize level with goals array
 * 
 * @param level         Level to initialize
 * @param goals         Array of goals (caller owns memory)
 * @param goal_count    Number of goals in array
 * @param goals_required Number of goals required to complete level
 */
void retro_level_init(retro_level_t *level,
                      retro_goal_t *goals,
                      uint8_t goal_count,
                      uint8_t goals_required);

/*
 * Initialize level with full configuration
 */
void retro_level_init_ex(retro_level_t *level,
                         retro_goal_t *goals,
                         uint8_t goal_count,
                         const retro_level_config_t *config);

/*
 * Set level ID
 */
void retro_level_set_id(retro_level_t *level, uint8_t id);

/*
 * Set time limit (0 = no limit)
 */
void retro_level_set_time_limit(retro_level_t *level, uint16_t frames);

/*
 * Set callbacks
 */
void retro_level_set_complete_callback(retro_level_t *level, 
                                       retro_level_complete_fn callback);
void retro_level_set_goal_callback(retro_level_t *level,
                                   retro_goal_complete_fn callback);

/*============================================================================
 * ROOM MANAGEMENT
 *============================================================================*/

/*
 * Attach caller-owned room definitions and lifecycle callbacks to a level.
 * A room transition is synchronous: unload and load finish before this call
 * returns, making it a safe boundary for asset upload and page rebuilding.
 */
void retro_level_set_rooms(retro_level_t *level,
                           const retro_level_room_t *rooms,
                           uint8_t room_count,
                           retro_level_room_load_fn load_callback,
                           retro_level_room_unload_fn unload_callback,
                           void *user_data);

/* Enter a room by ID. Returns non-zero on success. */
int retro_level_enter_room(retro_level_t *level, uint8_t room_id);

/* Unload the current room, if any. */
void retro_level_leave_room(retro_level_t *level);

const retro_level_room_t *retro_level_find_room(
    const retro_level_t *level, uint8_t room_id);

const retro_level_room_t *retro_level_get_current_room(
    const retro_level_t *level);

int retro_level_is_room_transitioning(const retro_level_t *level);

/*============================================================================
 * LEVEL CONTROL
 *============================================================================*/

/*
 * Start level (transition from LOADING/INTRO to PLAYING)
 */
void retro_level_start(retro_level_t *level);

/*
 * Pause level
 */
void retro_level_pause(retro_level_t *level);

/*
 * Resume level from pause
 */
void retro_level_resume(retro_level_t *level);

/*
 * Force level completion (cheat/debug)
 */
void retro_level_force_complete(retro_level_t *level);

/*
 * Force level failure
 */
void retro_level_force_fail(retro_level_t *level);

/*
 * Reset level to initial state
 */
void retro_level_reset(retro_level_t *level);

/*============================================================================
 * LEVEL UPDATE
 *============================================================================*/

/*
 * Update level state.
 * - Checks goal completion
 * - Updates time-based goals (survive, protect)
 * - Handles time limit
 * - Triggers callbacks
 * 
 * Call once per frame.
 * 
 * @return  1 if level just completed or failed, 0 otherwise
 */
int retro_level_update(retro_level_t *level);

/*
 * Check player position against reach goals
 * Convenience function that checks all REACH goals
 */
void retro_level_check_reach_goals(retro_level_t *level,
                                   int16_t player_x, int16_t player_y,
                                   int16_t player_w, int16_t player_h);

/*============================================================================
 * LEVEL QUERIES
 *============================================================================*/

int retro_level_is_playing(const retro_level_t *level);
int retro_level_is_paused(const retro_level_t *level);
int retro_level_is_complete(const retro_level_t *level);
int retro_level_is_failed(const retro_level_t *level);

uint8_t retro_level_get_goals_completed(const retro_level_t *level);
uint8_t retro_level_get_goals_required(const retro_level_t *level);
uint16_t retro_level_get_time_remaining(const retro_level_t *level);
uint16_t retro_level_get_time_elapsed(const retro_level_t *level);

/*
 * Find goal by ID
 * Returns NULL if not found
 */
retro_goal_t* retro_level_find_goal(retro_level_t *level, uint8_t goal_id);

/*============================================================================
 * DEBUG
 *============================================================================*/

const char* retro_goal_type_name(retro_goal_type_t type);
const char* retro_goal_state_name(retro_goal_state_t state);
const char* retro_level_state_name(retro_level_state_t state);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_LEVEL_H */
