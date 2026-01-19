/*
 * path.h - Keyframe-based path system for smooth actor movement
 * 
 * Paths are defined as a series of keyframes with (x, y, time).
 * Actors interpolate smoothly between keyframes as time advances.
 * 
 * Usage:
 *   1. Define keyframes: retro_path_keyframe_t frames[] = { {0, -32, 0}, {160, 100, 60}, ... };
 *   2. Create path: retro_path_t path; retro_path_init(&path, frames, count, RETRO_PATH_ONCE);
 *   3. Each frame: retro_path_update(&path); retro_path_get_position(&path, &x, &y);
 */

#ifndef RETRO_PATH_H
#define RETRO_PATH_H

#include <stdint.h>

/*============================================================================
 * PATH CONSTANTS
 *============================================================================*/
#define RETRO_PATH_MAX_KEYFRAMES 16  /* Maximum keyframes per path */

/*============================================================================
 * PATH MODES
 *============================================================================*/
typedef enum {
    RETRO_PATH_ONCE,       /* Play once, stop at last keyframe */
    RETRO_PATH_LOOP,       /* Loop back to start when finished */
    RETRO_PATH_PINGPONG    /* Reverse direction at ends */
} retro_path_mode_t;

/*============================================================================
 * PATH STATE
 *============================================================================*/
typedef enum {
    RETRO_PATH_PLAYING,    /* Currently interpolating */
    RETRO_PATH_FINISHED,   /* Reached end (ONCE mode) */
    RETRO_PATH_PAUSED      /* Manually paused */
} retro_path_state_t;

/*============================================================================
 * KEYFRAME - A point in the path with timing
 *============================================================================*/
typedef struct {
    int16_t x;             /* X position (world coordinates) */
    int16_t y;             /* Y position (world coordinates) */
    uint16_t time;         /* Frame number when this keyframe should be reached */
} retro_path_keyframe_t;

/*============================================================================
 * PATH - Collection of keyframes with interpolation state
 *============================================================================*/
typedef struct {
    const retro_path_keyframe_t *keyframes;  /* Pointer to keyframe array */
    uint8_t keyframe_count;                   /* Number of keyframes */
    uint8_t current_keyframe;                 /* Index of current target keyframe */
    retro_path_mode_t mode;                   /* Playback mode */
    retro_path_state_t state;                 /* Current state */
    uint16_t current_time;                    /* Current time in frames */
    int16_t current_x;                        /* Interpolated X position */
    int16_t current_y;                        /* Interpolated Y position */
    int8_t direction;                         /* 1 = forward, -1 = reverse (for pingpong) */
} retro_path_t;

/*============================================================================
 * PATH API
 *============================================================================*/

/**
 * Initialize a path with keyframes.
 * 
 * @param path       Path to initialize
 * @param keyframes  Array of keyframes (must remain valid for path lifetime)
 * @param count      Number of keyframes (2 to RETRO_PATH_MAX_KEYFRAMES)
 * @param mode       Playback mode (ONCE, LOOP, PINGPONG)
 */
void retro_path_init(retro_path_t *path,
                     const retro_path_keyframe_t *keyframes,
                     uint8_t count,
                     retro_path_mode_t mode);

/**
 * Reset path to beginning.
 * 
 * @param path  Path to reset
 */
void retro_path_reset(retro_path_t *path);

/**
 * Advance path by one frame, updating interpolated position.
 * 
 * @param path  Path to update
 */
void retro_path_update(retro_path_t *path);

/**
 * Get current interpolated position.
 * 
 * @param path  Path to query
 * @param x     Output: current X position
 * @param y     Output: current Y position
 */
void retro_path_get_position(const retro_path_t *path, int16_t *x, int16_t *y);

/**
 * Check if path has finished (only meaningful for ONCE mode).
 * 
 * @param path  Path to check
 * @return      1 if finished, 0 if still playing
 */
uint8_t retro_path_is_finished(const retro_path_t *path);

/**
 * Pause path playback.
 * 
 * @param path  Path to pause
 */
void retro_path_pause(retro_path_t *path);

/**
 * Resume path playback.
 * 
 * @param path  Path to resume
 */
void retro_path_resume(retro_path_t *path);

/**
 * Set path time directly (useful for syncing with external events).
 * 
 * @param path  Path to modify
 * @param time  New time in frames
 */
void retro_path_set_time(retro_path_t *path, uint16_t time);

#endif /* RETRO_PATH_H */
