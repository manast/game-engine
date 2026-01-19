/*
 * animation.h - Sprite Animation System
 * 
 * A modular animation system that separates:
 * - Animation definitions (static data: frames, timing, loop mode)
 * - Animation players (runtime state: current frame, timer)
 * 
 * Design goals:
 * - Memory efficient (definitions can be const/ROM)
 * - Multiple animations per actor
 * - Flexible timing (per-frame or uniform)
 * - Loop, once, ping-pong modes
 */

#ifndef RETRO_ANIMATION_H
#define RETRO_ANIMATION_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Maximum frames per animation (can be overridden)
 */
#ifndef RETRO_ANIM_MAX_FRAMES
#define RETRO_ANIM_MAX_FRAMES 16
#endif

/*
 * Animation playback modes
 */
typedef enum {
    ANIM_MODE_LOOP = 0,      /* Loop forever: 0,1,2,3,0,1,2,3,... */
    ANIM_MODE_ONCE = 1,      /* Play once and stop on last frame */
    ANIM_MODE_PINGPONG = 2,  /* Bounce: 0,1,2,3,2,1,0,1,2,3,... */
    ANIM_MODE_REVERSE = 3    /* Loop in reverse: 3,2,1,0,3,2,1,0,... */
} retro_anim_mode_t;

/*
 * Animation definition (static, can be const)
 * 
 * Defines what frames make up an animation and their timing.
 * This is the "template" - multiple actors can share the same definition.
 */
typedef struct {
    /* Frame indices (sprite indices in VRAM cache) */
    uint16_t frames[RETRO_ANIM_MAX_FRAMES];
    
    /* Number of frames in this animation */
    uint8_t frame_count;
    
    /* Default ticks per frame (can be overridden per-frame) */
    uint8_t ticks_per_frame;
    
    /* Playback mode */
    retro_anim_mode_t mode;
    
    /* Optional: per-frame tick overrides (NULL = use default) */
    /* If non-NULL, points to array of frame_count tick values */
    const uint8_t *frame_ticks;
    
    /* Optional: per-frame horizontal mirror flags (bitmask)
     * Bit N = 1 means frame N should be horizontally mirrored.
     * This allows sharing sprite data between left/right facing sprites.
     * For example, if frames 0-3 are right-facing walk and you need left-facing,
     * create a new animation with mirror_flags = 0x0F to mirror all frames.
     * Maximum 16 frames per animation, so uint16_t covers all. */
    uint16_t mirror_flags;
} retro_anim_def_t;

/*
 * Animation player state (runtime, per-actor)
 * 
 * Tracks playback state for one animation instance.
 * Each actor that animates needs its own player.
 */
typedef struct {
    /* Pointer to animation definition */
    const retro_anim_def_t *def;
    
    /* Current frame index (0 to frame_count-1) */
    uint8_t current_frame;
    
    /* Tick counter (counts down each update) */
    uint8_t tick_counter;
    
    /* Direction for ping-pong mode: 1 = forward, -1 = backward */
    int8_t direction;
    
    /* Playback state flags */
    uint8_t playing : 1;     /* Currently playing? */
    uint8_t finished : 1;    /* Reached end (for ONCE mode)? */
    uint8_t frame_changed : 1; /* Frame changed this update? */
    uint8_t reserved : 5;
    
    /* Speed multiplier (0 = paused, 1 = normal, 2 = 2x, etc.) */
    uint8_t speed;
} retro_anim_player_t;

/*============================================================================
 * Animation Definition Helpers
 *============================================================================*/

/**
 * Initialize an animation definition with uniform timing
 * 
 * @param def           Animation definition to initialize
 * @param frames        Array of frame indices
 * @param frame_count   Number of frames
 * @param ticks_per_frame  Ticks to display each frame
 * @param mode          Playback mode
 */
void retro_anim_def_init(retro_anim_def_t *def,
                         const uint16_t *frames,
                         uint8_t frame_count,
                         uint8_t ticks_per_frame,
                         retro_anim_mode_t mode);

/**
 * Initialize an animation definition with per-frame timing
 * 
 * @param def           Animation definition to initialize
 * @param frames        Array of frame indices
 * @param frame_ticks   Array of per-frame tick counts
 * @param frame_count   Number of frames
 * @param mode          Playback mode
 */
void retro_anim_def_init_variable(retro_anim_def_t *def,
                                  const uint16_t *frames,
                                  const uint8_t *frame_ticks,
                                  uint8_t frame_count,
                                  retro_anim_mode_t mode);

/*============================================================================
 * Animation Player API
 *============================================================================*/

/**
 * Initialize an animation player
 * 
 * @param player    Player state to initialize
 * @param def       Animation definition to use (can be NULL initially)
 */
void retro_anim_player_init(retro_anim_player_t *player,
                            const retro_anim_def_t *def);

/**
 * Set the animation to play (resets to frame 0)
 * 
 * @param player    Player state
 * @param def       New animation definition
 */
void retro_anim_player_set(retro_anim_player_t *player,
                           const retro_anim_def_t *def);

/**
 * Start playing the animation from the beginning
 * 
 * @param player    Player state
 */
void retro_anim_player_play(retro_anim_player_t *player);

/**
 * Start playing from a specific frame
 * 
 * @param player    Player state
 * @param frame     Frame index to start from
 */
void retro_anim_player_play_from(retro_anim_player_t *player, uint8_t frame);

/**
 * Stop playing (pause)
 * 
 * @param player    Player state
 */
void retro_anim_player_stop(retro_anim_player_t *player);

/**
 * Reset to first frame
 * 
 * @param player    Player state
 */
void retro_anim_player_reset(retro_anim_player_t *player);

/**
 * Update animation state (call once per game tick)
 * 
 * Advances the animation by one tick. Check frame_changed flag
 * after calling to see if the sprite needs to be redrawn.
 * 
 * @param player    Player state
 */
void retro_anim_player_update(retro_anim_player_t *player);

/**
 * Set playback speed
 * 
 * @param player    Player state
 * @param speed     Speed multiplier (0=paused, 1=normal, 2=2x speed, etc.)
 */
void retro_anim_player_set_speed(retro_anim_player_t *player, uint8_t speed);

/*============================================================================
 * Query Functions
 *============================================================================*/

/**
 * Get the current sprite frame index (for rendering)
 * 
 * @param player    Player state
 * @return          Current sprite index from the animation definition
 */
uint16_t retro_anim_player_get_frame(const retro_anim_player_t *player);

/**
 * Check if the frame changed during the last update
 * 
 * @param player    Player state
 * @return          1 if frame changed, 0 otherwise
 */
int retro_anim_player_frame_changed(const retro_anim_player_t *player);

/**
 * Check if animation is currently playing
 * 
 * @param player    Player state
 * @return          1 if playing, 0 if stopped
 */
int retro_anim_player_is_playing(const retro_anim_player_t *player);

/**
 * Check if animation finished (ONCE mode only)
 * 
 * @param player    Player state
 * @return          1 if finished, 0 otherwise
 */
int retro_anim_player_is_finished(const retro_anim_player_t *player);

/**
 * Check if current frame should be horizontally mirrored
 * 
 * @param player    Player state
 * @return          1 if current frame should be mirrored, 0 otherwise
 */
int retro_anim_player_is_mirrored(const retro_anim_player_t *player);

/**
 * Get current frame index (0 to frame_count-1)
 * 
 * @param player    Player state
 * @return          Current frame index
 */
uint8_t retro_anim_player_get_frame_index(const retro_anim_player_t *player);

/**
 * Get total frame count
 * 
 * @param player    Player state
 * @return          Number of frames in the animation
 */
uint8_t retro_anim_player_get_frame_count(const retro_anim_player_t *player);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_ANIMATION_H */
