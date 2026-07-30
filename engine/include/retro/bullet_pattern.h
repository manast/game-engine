/**
 * @file bullet_pattern.h
 * @brief Data-driven bullet pattern system for shmups
 *
 * Two-tier API:
 *   1. Immediate fire functions - stateless, fire all bullets in one call
 *   2. Pattern emitters - stateful, fire over multiple frames (spiral, stream)
 *
 * Integrates with the existing projectile pool (retro_projectile_fire_ex).
 * All math is integer-only (no floats), suitable for 286/386 DOS targets.
 *
 * Angle convention (0-255 = full circle):
 *   0   = right  (+X)
 *   64  = down   (+Y)
 *   128 = left   (-X)
 *   192 = up     (-Y)
 *
 * Usage (immediate):
 *   // Fire 12 bullets in a circle
 *   retro_pattern_fire_radial(&pool, x, y, 12, 3, 0, 0);
 *
 *   // Fire aimed shot at player
 *   uint8_t angle = retro_pattern_angle_to(enemy_x, enemy_y, player_x, player_y);
 *   retro_pattern_fire_spread(&pool, x, y, angle, 20, 3, 4, 0);
 *
 * Usage (emitter):
 *   static const retro_bullet_pattern_def_t spiral = {
 *       .type = PATTERN_SPIRAL, .bullet_count = 1, .speed = 3,
 *       .burst_count = 24, .burst_interval = 3, .angle_step = 15
 *   };
 *   retro_pattern_emitter_t em;
 *   retro_pattern_emitter_start(&em, &spiral, enemy_x, enemy_y);
 *   // each frame:
 *   retro_pattern_emitter_update(&em, &pool);
 */

#ifndef RETRO_BULLET_PATTERN_H
#define RETRO_BULLET_PATTERN_H

#include <stdint.h>
#include <retro/projectile.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * ANGLE UTILITIES
 *============================================================================*/

/**
 * Compute the angle (0-255) from (x1,y1) toward (x2,y2).
 * Uses fast integer atan2 approximation (no division on critical path).
 *
 * @return Angle byte: 0=right, 64=down, 128=left, 192=up
 */
uint8_t retro_pattern_angle_to(int16_t x1, int16_t y1,
                                int16_t x2, int16_t y2);

/**
 * Convert angle + speed into vx/vy velocity components.
 * Uses a 256-entry sine lookup table (integer only).
 *
 * @param angle   Direction (0-255)
 * @param speed   Pixels per frame (1-15 typical)
 * @param vx      Output: horizontal velocity
 * @param vy      Output: vertical velocity
 */
void retro_pattern_angle_to_velocity(uint8_t angle, uint8_t speed,
                                      int16_t *vx, int16_t *vy);

/**
 * Access the sine table directly (for custom math).
 * Returns sin(angle) scaled to -127..+127.
 */
int8_t retro_pattern_sin(uint8_t angle);

/**
 * Access the cosine table directly (for custom math).
 * Returns cos(angle) scaled to -127..+127.
 */
int8_t retro_pattern_cos(uint8_t angle);

/*============================================================================
 * IMMEDIATE FIRE FUNCTIONS (stateless)
 *============================================================================*/

/**
 * Fire N bullets evenly spaced in a full circle.
 *
 * @param pool         Projectile pool to fire into
 * @param x            World X origin
 * @param y            World Y origin
 * @param count        Number of bullets (2-32 typical)
 * @param speed        Bullet speed in pixels/frame
 * @param start_angle  Angle of first bullet (0-255)
 * @param bullet_type  Sprite type index for projectiles
 * @return             Number of bullets actually fired (may be < count if pool full)
 */
uint8_t retro_pattern_fire_radial(retro_projectile_pool_t *pool,
                                   int16_t x, int16_t y,
                                   uint8_t count, uint8_t speed,
                                   uint8_t start_angle, uint8_t bullet_type);

/**
 * Fire a single bullet aimed at a target position.
 *
 * @param pool         Projectile pool
 * @param x            World X origin (shooter)
 * @param y            World Y origin (shooter)
 * @param target_x     World X target (player)
 * @param target_y     World Y target (player)
 * @param speed        Bullet speed
 * @param bullet_type  Sprite type index
 * @return             Pointer to projectile, or NULL if pool full
 */
retro_projectile_t *retro_pattern_fire_aimed(
    retro_projectile_pool_t *pool,
    int16_t x, int16_t y,
    int16_t target_x, int16_t target_y,
    uint8_t speed, uint8_t bullet_type);

/**
 * Fire N bullets in a fan/spread pattern centered on an angle.
 *
 * Example: center=192(up), spread=40, count=5
 *   Fires at angles: 172, 182, 192, 202, 212
 *
 * @param pool          Projectile pool
 * @param x             World X origin
 * @param y             World Y origin
 * @param center_angle  Center direction of the fan (0-255)
 * @param spread_angle  Total arc width (e.g., 40 = ~56 degrees)
 * @param count         Number of bullets in the fan (must be >= 1)
 * @param speed         Bullet speed
 * @param bullet_type   Sprite type index
 * @return              Number of bullets actually fired
 */
uint8_t retro_pattern_fire_spread(retro_projectile_pool_t *pool,
                                   int16_t x, int16_t y,
                                   uint8_t center_angle, uint8_t spread_angle,
                                   uint8_t count, uint8_t speed,
                                   uint8_t bullet_type);

/**
 * Fire N bullets in a fan aimed at a target.
 * Convenience: computes center_angle from positions, then calls fire_spread.
 *
 * @param pool          Projectile pool
 * @param x             World X origin (shooter)
 * @param y             World Y origin (shooter)
 * @param target_x      World X target (player)
 * @param target_y      World Y target (player)
 * @param spread_angle  Total arc width
 * @param count         Number of bullets
 * @param speed         Bullet speed
 * @param bullet_type   Sprite type index
 * @return              Number of bullets actually fired
 */
uint8_t retro_pattern_fire_aimed_spread(retro_projectile_pool_t *pool,
                                         int16_t x, int16_t y,
                                         int16_t target_x, int16_t target_y,
                                         uint8_t spread_angle, uint8_t count,
                                         uint8_t speed, uint8_t bullet_type);

/*============================================================================
 * PATTERN EMITTER (stateful, multi-frame)
 *============================================================================*/

/**
 * Pattern types for emitters.
 */
typedef enum {
    PATTERN_RADIAL,     /**< Burst of N bullets in a circle each interval */
    PATTERN_SPREAD,     /**< Burst of N bullets in a fan each interval */
    PATTERN_SPIRAL,     /**< Single bullet rotating each interval */
    PATTERN_STREAM,     /**< Repeated single shots at fixed angle */
    PATTERN_AIMED,      /**< Repeated aimed shots at emitter's target */
    PATTERN_AIMED_SPREAD /**< Repeated aimed fan shots */
} retro_pattern_type_t;

/**
 * Pattern definition (static data, ROM-friendly).
 * Describes what the emitter fires and how it evolves.
 */
typedef struct {
    uint8_t type;            /**< retro_pattern_type_t */
    uint8_t bullet_count;    /**< Bullets per burst (radial/spread) */
    uint8_t speed;           /**< Bullet speed (pixels/frame) */
    uint8_t bullet_type;     /**< Sprite type index */
    uint8_t base_angle;      /**< Starting angle (ignored for AIMED types) */
    uint8_t spread_angle;    /**< Fan width (for SPREAD/AIMED_SPREAD) */
    uint8_t burst_count;     /**< Total bursts (0 = infinite) */
    uint8_t burst_interval;  /**< Frames between bursts (1 = every frame) */
    int8_t  angle_step;      /**< Angle rotation per burst (for SPIRAL/RADIAL) */
    uint8_t flags;           /**< PROJ_FLAG_* passed to each bullet */
    uint16_t bullet_lifetime; /**< Per-bullet lifetime (0 = infinite) */
} retro_bullet_pattern_def_t;

/**
 * Maximum concurrent emitters (for pool-based allocation).
 */
#define RETRO_EMITTER_MAX 16

/**
 * Pattern emitter runtime state.
 * Tracks timing and angle evolution across frames.
 */
typedef struct {
    const retro_bullet_pattern_def_t *def; /**< Active pattern (NULL = inactive) */
    int16_t origin_x;       /**< Fire origin X (world coords, updated by caller) */
    int16_t origin_y;       /**< Fire origin Y (world coords, updated by caller) */
    int16_t target_x;       /**< Aim target X (for AIMED types) */
    int16_t target_y;       /**< Aim target Y (for AIMED types) */
    uint8_t current_angle;  /**< Current angle (evolves by angle_step) */
    uint8_t bursts_fired;   /**< Bursts completed so far */
    uint8_t timer;          /**< Countdown to next burst */
    uint8_t active;         /**< 1 = running, 0 = stopped/finished */
} retro_pattern_emitter_t;

/**
 * Start an emitter with a pattern definition.
 *
 * @param em   Emitter to initialize
 * @param def  Pattern definition (must remain valid while emitter is active)
 * @param x    Initial fire origin X (world coords)
 * @param y    Initial fire origin Y (world coords)
 */
void retro_pattern_emitter_start(retro_pattern_emitter_t *em,
                                  const retro_bullet_pattern_def_t *def,
                                  int16_t x, int16_t y);

/**
 * Update emitter's aim target (for AIMED pattern types).
 *
 * @param em        Emitter
 * @param target_x  Player/target world X
 * @param target_y  Player/target world Y
 */
void retro_pattern_emitter_set_target(retro_pattern_emitter_t *em,
                                       int16_t target_x, int16_t target_y);

/**
 * Update emitter's fire origin (call when enemy moves).
 *
 * @param em  Emitter
 * @param x   New origin X
 * @param y   New origin Y
 */
void retro_pattern_emitter_set_origin(retro_pattern_emitter_t *em,
                                       int16_t x, int16_t y);

/**
 * Tick the emitter. Call once per frame.
 * Fires bullets when the timer reaches zero, advances angle, etc.
 *
 * @param em    Emitter
 * @param pool  Projectile pool to fire into
 * @return      Number of bullets fired this frame (0 if waiting/finished)
 */
uint8_t retro_pattern_emitter_update(retro_pattern_emitter_t *em,
                                      retro_projectile_pool_t *pool);

/**
 * Stop an emitter immediately. Does not despawn existing bullets.
 */
void retro_pattern_emitter_stop(retro_pattern_emitter_t *em);

/**
 * Check if emitter is still active (has bursts remaining or infinite).
 */
static inline uint8_t retro_pattern_emitter_is_active(
    const retro_pattern_emitter_t *em)
{
    return em->active;
}

#ifdef __cplusplus
}
#endif

#endif /* RETRO_BULLET_PATTERN_H */
