/*
 * spawn.h - Trigger-based enemy spawn system
 * 
 * Classic arcade-style spawn management where enemies "wake up" when
 * the camera scroll reaches their trigger position in the level.
 * 
 * Key concepts:
 * - Spawn definitions: Static level data defining when/where enemies appear
 * - Trigger position: Scroll coordinate that activates the spawn
 * - Spawn manager: Tracks which spawns have been activated
 * - Enemy pool: Reusable slots for active enemies
 * 
 * Usage:
 *   1. Define spawn data: enemy_spawn_t spawns[] = { {100, 160, -16, ...}, ... };
 *   2. Initialize manager: retro_spawn_manager_init(&mgr, spawns, count);
 *   3. Each frame: retro_spawn_manager_update(&mgr, scroll_y, spawn_callback);
 *   4. Callback receives spawn info to create actual enemy instance
 * 
 * Coordinate systems:
 * - trigger_y: World/map Y coordinate (compared against scroll_y)
 * - spawn_x/y: Screen coordinates where enemy appears (usually spawn_y < 0)
 * - Paths can be screen-relative or world-relative (see path_mode)
 */

#ifndef RETRO_SPAWN_H
#define RETRO_SPAWN_H

#include <stdint.h>

/*============================================================================
 * CONSTANTS
 *============================================================================*/

#define RETRO_SPAWN_MAX_ACTIVE   16   /* Maximum concurrent active enemies */
#define RETRO_SPAWN_MAX_POOLS    4    /* Maximum enemy type pools */

/*============================================================================
 * SPAWN FLAGS
 *============================================================================*/

typedef enum {
    SPAWN_FLAG_NONE        = 0x00,
    SPAWN_FLAG_MIRROR_X    = 0x01,  /* Mirror path horizontally */
    SPAWN_FLAG_MIRROR_Y    = 0x02,  /* Mirror path vertically */
    SPAWN_FLAG_WORLD_PATH  = 0x04,  /* Path is world-relative (affected by scroll) */
    SPAWN_FLAG_DELAYED     = 0x08,  /* Add random delay before spawning */
    SPAWN_FLAG_LOOPING     = 0x10,  /* Enemy respawns when killed (for infinite waves) */
    SPAWN_FLAG_BOSS        = 0x20   /* Boss enemy (special handling) */
} retro_spawn_flags_t;

/*============================================================================
 * SPAWN DEFINITION - Static level data
 *============================================================================*/

/**
 * Defines when and where an enemy spawns in the level.
 * These are typically stored in ROM/const arrays as level data.
 */
typedef struct {
    int16_t trigger_y;      /* Scroll Y position that activates this spawn */
    int16_t spawn_x;        /* Screen X where enemy appears (0-319) */
    int16_t spawn_y;        /* Screen Y where enemy appears (usually -16 to 0) */
    uint8_t enemy_type;     /* Enemy type ID (game-specific) */
    uint8_t path_id;        /* Path template ID to follow */
    uint8_t flags;          /* Spawn flags (see retro_spawn_flags_t) */
    uint8_t delay;          /* Frames to delay after trigger (0-255) */
} retro_spawn_def_t;

/*============================================================================
 * ACTIVE ENEMY SLOT - Runtime enemy state
 *============================================================================*/

typedef enum {
    ENEMY_STATE_INACTIVE = 0,  /* Slot is free */
    ENEMY_STATE_SPAWNING,      /* Delay countdown */
    ENEMY_STATE_ACTIVE,        /* Alive and updating */
    ENEMY_STATE_DYING,         /* Death animation playing */
    ENEMY_STATE_EXITING        /* Leaving screen, about to deactivate */
} retro_enemy_state_t;

/**
 * Runtime state for an active enemy.
 * Managed by the spawn system's enemy pool.
 */
typedef struct {
    retro_enemy_state_t state;  /* Current state */
    uint8_t enemy_type;         /* Enemy type ID */
    uint8_t path_id;            /* Path being followed */
    uint8_t flags;              /* Spawn flags */
    uint8_t spawn_delay;        /* Remaining delay frames */
    int16_t screen_x;           /* Current screen X */
    int16_t screen_y;           /* Current screen Y */
    int16_t world_x;            /* World X (for world-relative paths) */
    int16_t world_y;            /* World Y (for world-relative paths) */
    uint16_t path_time;         /* Current time in path */
    uint8_t health;             /* Current health */
    uint8_t fire_timer;         /* Frames until next shot */
    uint8_t death_timer;        /* Death animation countdown (frames remaining) */
    uint8_t anim_frame;         /* Current animation frame (death/exit) */
    uint16_t user_data;         /* Game-specific data */
} retro_enemy_slot_t;

/*============================================================================
 * SPAWN MANAGER - Controls enemy spawning for a level
 *============================================================================*/

/**
 * Callback invoked when an enemy should be spawned.
 * Return the slot index where the enemy was placed, or -1 if spawn failed.
 */
typedef int8_t (*retro_spawn_callback_t)(
    const retro_spawn_def_t *def,  /* Spawn definition */
    int16_t scroll_y,              /* Current scroll position */
    void *user_data                /* User context */
);

/**
 * Callback invoked to update an active enemy each frame.
 * Return 1 to keep enemy active, 0 to deactivate.
 */
typedef uint8_t (*retro_enemy_update_callback_t)(
    retro_enemy_slot_t *enemy,     /* Enemy to update */
    int16_t scroll_y,              /* Current scroll position */
    void *user_data                /* User context */
);

/**
 * Manages enemy spawning for a level.
 */
typedef struct {
    /* Spawn definitions (level data) */
    const retro_spawn_def_t *spawns;  /* Array of spawn definitions */
    uint16_t spawn_count;              /* Total spawns in level */
    uint16_t next_spawn_index;         /* Next spawn to check */
    
    /* Enemy pool */
    retro_enemy_slot_t enemies[RETRO_SPAWN_MAX_ACTIVE];
    uint8_t active_count;              /* Number of active enemies */
    
    /* State */
    int16_t last_scroll_y;             /* Previous frame's scroll */
    uint8_t spawning_enabled;          /* Master enable for spawning */
    uint8_t reverse_scroll;            /* 1 if scroll decreases (upward shmup) */
    
    /* Callbacks */
    retro_spawn_callback_t on_spawn;
    retro_enemy_update_callback_t on_update;
    void *user_data;
} retro_spawn_manager_t;

/*============================================================================
 * SPAWN MANAGER API
 *============================================================================*/

/**
 * Initialize spawn manager with level data.
 * 
 * @param mgr       Manager to initialize
 * @param spawns    Array of spawn definitions (must remain valid)
 * @param count     Number of spawn definitions
 */
void retro_spawn_manager_init(retro_spawn_manager_t *mgr,
                              const retro_spawn_def_t *spawns,
                              uint16_t count);

/**
 * Reset spawn manager to beginning of level.
 * Clears all active enemies and resets spawn index.
 * 
 * @param mgr  Manager to reset
 */
void retro_spawn_manager_reset(retro_spawn_manager_t *mgr);

/**
 * Set spawn callback function.
 * 
 * @param mgr        Manager
 * @param callback   Function called when enemy should spawn
 * @param user_data  Context passed to callback
 */
void retro_spawn_manager_set_spawn_callback(retro_spawn_manager_t *mgr,
                                            retro_spawn_callback_t callback,
                                            void *user_data);

/**
 * Set enemy update callback function.
 * 
 * @param mgr        Manager
 * @param callback   Function called each frame for each active enemy
 */
void retro_spawn_manager_set_update_callback(retro_spawn_manager_t *mgr,
                                             retro_enemy_update_callback_t callback);

/**
 * Enable or disable spawning.
 * 
 * @param mgr      Manager
 * @param enabled  1 to enable, 0 to disable
 */
void retro_spawn_manager_enable(retro_spawn_manager_t *mgr, uint8_t enabled);

/**
 * Set reverse scroll mode for upward-scrolling games.
 * 
 * In normal mode, spawns trigger when scroll_y >= trigger_y (scroll increases).
 * In reverse mode, spawns trigger when scroll_y <= trigger_y (scroll decreases).
 * 
 * For vertical shmups that scroll upward (from max_scroll_y toward 0),
 * set reverse_scroll=1 and use trigger_y values counting down from max_scroll_y.
 * 
 * @param mgr      Manager
 * @param reverse  1 for reverse scroll (upward shmup), 0 for normal
 */
void retro_spawn_manager_set_reverse_scroll(retro_spawn_manager_t *mgr, uint8_t reverse);

/**
 * Update spawn manager. Call once per frame.
 * Checks for new spawns and updates active enemies.
 * 
 * @param mgr       Manager to update
 * @param scroll_y  Current scroll Y position
 */
void retro_spawn_manager_update(retro_spawn_manager_t *mgr, int16_t scroll_y);

/**
 * Get number of currently active enemies.
 * 
 * @param mgr  Manager to query
 * @return     Number of active enemies
 */
uint8_t retro_spawn_manager_active_count(const retro_spawn_manager_t *mgr);

/**
 * Get pointer to enemy slot array.
 * 
 * @param mgr  Manager to query
 * @return     Pointer to enemy slots array
 */
retro_enemy_slot_t *retro_spawn_manager_get_enemies(retro_spawn_manager_t *mgr);

/**
 * Find a free enemy slot.
 * 
 * @param mgr  Manager to search
 * @return     Slot index (0 to RETRO_SPAWN_MAX_ACTIVE-1), or -1 if full
 */
int8_t retro_spawn_manager_find_free_slot(retro_spawn_manager_t *mgr);

/**
 * Activate an enemy in a specific slot.
 * 
 * @param mgr        Manager
 * @param slot       Slot index to activate
 * @param def        Spawn definition to use
 * @param scroll_y   Current scroll position
 */
void retro_spawn_manager_activate_slot(retro_spawn_manager_t *mgr,
                                       uint8_t slot,
                                       const retro_spawn_def_t *def,
                                       int16_t scroll_y);

/**
 * Deactivate an enemy slot.
 * 
 * @param mgr   Manager
 * @param slot  Slot index to deactivate
 */
void retro_spawn_manager_deactivate_slot(retro_spawn_manager_t *mgr, uint8_t slot);

/**
 * Kill an enemy (transition to dying state).
 * Sets death_timer to specified duration for death animation.
 * 
 * @param mgr           Manager
 * @param slot          Slot index of enemy to kill
 */
void retro_spawn_manager_kill_enemy(retro_spawn_manager_t *mgr, uint8_t slot);

/**
 * Kill an enemy with custom death duration.
 * Sets death_timer to specified duration for death animation.
 * 
 * @param mgr           Manager
 * @param slot          Slot index of enemy to kill
 * @param death_frames  Duration of death animation in frames
 */
void retro_spawn_manager_kill_enemy_ex(retro_spawn_manager_t *mgr, 
                                       uint8_t slot, 
                                       uint8_t death_frames);

/**
 * Set enemy to exiting state (leaving screen voluntarily).
 * The enemy will continue updating until it leaves or animation completes.
 * 
 * @param mgr   Manager
 * @param slot  Slot index of enemy to exit
 */
void retro_spawn_manager_set_exiting(retro_spawn_manager_t *mgr, uint8_t slot);

/**
 * Check if enemy death animation is complete.
 * Returns 1 when death_timer reaches 0 and enemy is in DYING state.
 * 
 * @param enemy  Enemy slot to check
 * @return       1 if death animation complete, 0 otherwise
 */
uint8_t retro_enemy_death_complete(const retro_enemy_slot_t *enemy);

/**
 * Check if enemy is off-screen (common exit condition).
 * 
 * @param enemy   Enemy slot to check
 * @param margin  Extra margin beyond screen edges (typically 16-32)
 * @return        1 if off-screen, 0 otherwise
 */
uint8_t retro_enemy_is_offscreen(const retro_enemy_slot_t *enemy, int16_t margin);

/*============================================================================
 * UTILITY FUNCTIONS
 *============================================================================*/

/**
 * Check if a spawn definition is triggered by current scroll.
 * 
 * @param def       Spawn definition to check
 * @param scroll_y  Current scroll position
 * @return          1 if triggered, 0 otherwise
 */
uint8_t retro_spawn_is_triggered(const retro_spawn_def_t *def, int16_t scroll_y);

/**
 * Calculate world position from screen position.
 * 
 * @param screen_x  Screen X coordinate
 * @param screen_y  Screen Y coordinate
 * @param scroll_x  Current scroll X
 * @param scroll_y  Current scroll Y
 * @param world_x   Output: world X
 * @param world_y   Output: world Y
 */
void retro_spawn_screen_to_world(int16_t screen_x, int16_t screen_y,
                                 int16_t scroll_x, int16_t scroll_y,
                                 int16_t *world_x, int16_t *world_y);

/**
 * Calculate screen position from world position.
 * 
 * @param world_x   World X coordinate
 * @param world_y   World Y coordinate
 * @param scroll_x  Current scroll X
 * @param scroll_y  Current scroll Y
 * @param screen_x  Output: screen X
 * @param screen_y  Output: screen Y
 */
void retro_spawn_world_to_screen(int16_t world_x, int16_t world_y,
                                 int16_t scroll_x, int16_t scroll_y,
                                 int16_t *screen_x, int16_t *screen_y);

#endif /* RETRO_SPAWN_H */
