/**
 * @file projectile.h
 * @brief Lightweight projectile pool for bullets, missiles, particles
 * 
 * Handles the tricky parts of multi-sprite rendering:
 * - Pool allocation/recycling
 * - Automatic scratch buffer management
 * - Correct 3-phase render order (restore all, save all, draw all)
 * - VRAM position calculation with scroll offset
 * 
 * Usage:
 *   retro_projectile_pool_t pool;
 *   retro_projectile_pool_init(&pool, 16, scratch_base, sprite_cache);
 *   
 *   // Game loop:
 *   retro_projectile_fire(&pool, x, y, vx, vy, type);
 *   retro_projectile_pool_update(&pool);
 *   retro_projectile_pool_render(&pool, &tilemap, camera_x, camera_y);
 */

#ifndef RETRO_PROJECTILE_H
#define RETRO_PROJECTILE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Maximum projectiles per pool (compile-time limit for static allocation) */
#define RETRO_PROJECTILE_MAX 32

/* Projectile flags */
#define PROJ_FLAG_NONE       0x00
#define PROJ_FLAG_FACE_LEFT  0x01   /* Flip sprite horizontally */
#define PROJ_FLAG_HOMING     0x02   /* Reserved for future use */
#define PROJ_FLAG_BOUNCE     0x04   /* Reserved for future use */
#define PROJ_FLAG_GRAVITY    0x08   /* Apply gravity each frame */

/* Need full tilemap definition for VRAM calculation */
#include <retro/modex_tilemap.h>

/**
 * Single projectile state
 */
typedef struct retro_projectile {
    int16_t x;              /* World X position (pixels) */
    int16_t y;              /* World Y position (pixels) */
    int16_t vx;             /* X velocity (pixels per frame, can be negative) */
    int16_t vy;             /* Y velocity (pixels per frame, can be negative) */
    uint16_t vram_addr;     /* Current VRAM draw position */
    uint16_t scratch_addr;  /* Background save slot (auto-assigned) */
    uint8_t active;         /* 1 = alive, 0 = available for reuse */
    uint8_t was_visible;    /* Was on-screen last frame? */
    uint8_t type;           /* Sprite type index (for different projectile graphics) */
    uint8_t flags;          /* PROJ_FLAG_* */
    uint16_t lifetime;      /* Frames remaining (0 = infinite) */
    uint16_t user_data;     /* Game-specific data (damage, owner ID, etc.) */
} retro_projectile_t;

/**
 * Projectile pool configuration
 */
typedef struct retro_projectile_pool_config {
    uint16_t capacity;          /* Max projectiles (up to RETRO_PROJECTILE_MAX) */
    uint16_t scratch_base;      /* VRAM offset for scratch buffers */
    uint16_t sprite_cache;      /* VRAM offset for projectile sprites */
    uint16_t sprite_stride;     /* Bytes between sprite types in cache (320 for 16x16 masked) */
    uint16_t screen_stride;     /* Screen stride (168 for Mode X with mirroring) */
    uint8_t sprite_width;       /* Sprite width in pixels (must be 16 for now) */
    uint8_t sprite_height;      /* Sprite height in pixels (must be 16 for now) */
    int16_t despawn_margin;     /* Pixels off-screen before despawn (default: 32) */
    uint8_t strided_mode;       /* Non-zero to use strided sprite/scratch storage */
    uint16_t src_stride;        /* Source sprite stride (for strided storage) */
} retro_projectile_pool_config_t;

/**
 * Projectile pool state
 */
typedef struct retro_projectile_pool {
    retro_projectile_t projectiles[RETRO_PROJECTILE_MAX];
    uint16_t capacity;          /* Configured max projectiles */
    uint16_t active_count;      /* Current active projectiles */
    uint16_t scratch_base;      /* VRAM scratch buffer start */
    uint16_t scratch_stride;    /* Bytes per scratch slot (64 for 16x16) */
    uint16_t sprite_cache;      /* VRAM sprite cache start */
    uint16_t sprite_stride;     /* Bytes between sprite types */
    uint16_t screen_stride;     /* Screen stride for blitting */
    int16_t despawn_margin;     /* Off-screen despawn distance */
    uint8_t strided_mode;       /* Non-zero to use strided blitters */
    uint16_t src_stride;        /* Source sprite stride (for strided storage) */
} retro_projectile_pool_t;

/**
 * Initialize a projectile pool.
 * 
 * @param pool      Pool to initialize
 * @param config    Configuration parameters
 * @return          0 on success, -1 on invalid config
 */
int retro_projectile_pool_init(retro_projectile_pool_t *pool,
                                const retro_projectile_pool_config_t *config);

/**
 * Fire a new projectile.
 * 
 * @param pool      Projectile pool
 * @param x         World X position
 * @param y         World Y position
 * @param vx        X velocity (pixels/frame, negative = left)
 * @param vy        Y velocity (pixels/frame, negative = up)
 * @param type      Sprite type index (0 = first sprite in cache)
 * @return          Pointer to projectile, or NULL if pool full
 */
retro_projectile_t *retro_projectile_fire(retro_projectile_pool_t *pool,
                                           int16_t x, int16_t y,
                                           int16_t vx, int16_t vy,
                                           uint8_t type);

/**
 * Fire a projectile with extended options.
 * 
 * @param pool      Projectile pool
 * @param x         World X position
 * @param y         World Y position
 * @param vx        X velocity
 * @param vy        Y velocity
 * @param type      Sprite type index
 * @param flags     PROJ_FLAG_* flags
 * @param lifetime  Frames until auto-despawn (0 = infinite)
 * @param user_data Game-specific data
 * @return          Pointer to projectile, or NULL if pool full
 */
retro_projectile_t *retro_projectile_fire_ex(retro_projectile_pool_t *pool,
                                              int16_t x, int16_t y,
                                              int16_t vx, int16_t vy,
                                              uint8_t type, uint8_t flags,
                                              uint16_t lifetime, uint16_t user_data);

/**
 * Manually despawn a projectile.
 * 
 * @param pool      Projectile pool
 * @param proj      Projectile to despawn
 */
void retro_projectile_despawn(retro_projectile_pool_t *pool, retro_projectile_t *proj);

/**
 * Update all projectiles (apply velocity, check lifetime/bounds).
 * Call once per frame BEFORE render.
 * 
 * @param pool      Projectile pool
 * @param cam_x     Camera X position (for off-screen despawn)
 * @param cam_y     Camera Y position
 */
void retro_projectile_pool_update(retro_projectile_pool_t *pool,
                                   int16_t cam_x, int16_t cam_y);

/**
 * Render all projectiles using 3-phase algorithm.
 * Call AFTER vblank wait and tile streaming.
 * 
 * Handles:
 * - Phase 1: Restore all old backgrounds
 * - Phase 2: Save all new backgrounds + calculate VRAM positions
 * - Phase 3: Draw all visible projectiles
 * 
 * @param pool      Projectile pool
 * @param tilemap   Tilemap (for VRAM position calculation with scroll)
 * @param cam_x     Camera X position (for visibility check)
 * @param cam_y     Camera Y position
 */
void retro_projectile_pool_render(retro_projectile_pool_t *pool,
                                   retro_modex_tilemap_t *tilemap,
                                   int16_t cam_x, int16_t cam_y);

/**
 * Render Phase 1: Restore all old backgrounds.
 * Call this FIRST in your render sequence, BEFORE restoring other sprites.
 * Projectiles are drawn last, so restore first (reverse order).
 * 
 * @param pool          Projectile pool
 * @param tiles_streamed  Pass 1 if tiles were streamed this frame (skip restore
 *                        to avoid corrupting freshly streamed tiles)
 */
void retro_projectile_pool_restore(retro_projectile_pool_t *pool,
                                    uint8_t tiles_streamed);

/**
 * Render Phase 2: Save all new backgrounds.
 * Call this AFTER saving other sprites' backgrounds (player, etc.)
 * so projectiles save on top of already-drawn sprites.
 * 
 * @param pool      Projectile pool
 * @param tilemap   Tilemap (for VRAM position calculation)
 * @param cam_x     Camera X position
 * @param cam_y     Camera Y position
 */
void retro_projectile_pool_save(retro_projectile_pool_t *pool,
                                 retro_modex_tilemap_t *tilemap,
                                 int16_t cam_x, int16_t cam_y);

/**
 * Render Phase 3: Draw all visible projectiles.
 * Call this LAST in your render sequence, AFTER drawing other sprites.
 * 
 * @param pool      Projectile pool
 * @param cam_x     Camera X position
 * @param cam_y     Camera Y position
 */
void retro_projectile_pool_draw(retro_projectile_pool_t *pool,
                                 int16_t cam_x, int16_t cam_y);

/**
 * Get count of active projectiles.
 */
static inline uint16_t retro_projectile_pool_count(const retro_projectile_pool_t *pool) {
    return pool->active_count;
}

/**
 * Check if pool has room for more projectiles.
 */
static inline int retro_projectile_pool_has_room(const retro_projectile_pool_t *pool) {
    return pool->active_count < pool->capacity;
}

/**
 * Iterate over active projectiles (for collision detection).
 * 
 * Example:
 *   retro_projectile_t *p;
 *   RETRO_PROJECTILE_FOREACH(pool, p) {
 *       if (check_collision(p->x, p->y, enemy)) {
 *           retro_projectile_despawn(pool, p);
 *       }
 *   }
 */
#define RETRO_PROJECTILE_FOREACH(pool, proj) \
    for (int _pi = 0; _pi < (pool)->capacity && ((proj) = &(pool)->projectiles[_pi], 1); _pi++) \
        if ((proj)->active)

/**
 * Calculate scratch buffer size needed for a pool.
 * Use this when planning VRAM layout.
 * 
 * @param capacity  Number of projectiles
 * @return          Bytes needed for scratch buffers
 */
static inline uint16_t retro_projectile_scratch_size(uint16_t capacity) {
    /* 16x16 sprite = 4 bytes × 16 rows = 64 bytes per projectile */
    return capacity * 64;
}

/*============================================================================
 * BATCH INTEGRATION
 * 
 * These functions integrate the projectile pool with the batch sprite renderer
 * for maximum performance. Instead of rendering projectiles separately, add
 * them to an existing batch alongside player/enemy sprites.
 *============================================================================*/

/* Forward declaration - must include sprite_batch.h before calling these */
typedef struct retro_sprite_batch retro_sprite_batch_t;

/**
 * Add all active projectiles to a sprite batch.
 * 
 * This calculates visibility and VRAM positions for all projectiles,
 * then adds them to the batch with appropriate flags (RESTORE/SAVE/DRAW).
 * 
 * Call this AFTER adding other sprites (player, enemies) to the batch,
 * since projectiles should be drawn on top (added last = drawn last in
 * the draw phase, but restored first in reverse order).
 * 
 * @param pool      Projectile pool
 * @param batch     Sprite batch to add to
 * @param tilemap   Tilemap (for VRAM position calculation)
 * @param cam_x     Camera X position
 * @param cam_y     Camera Y position
 * @return          Number of projectiles added to batch
 */
uint16_t retro_projectile_pool_add_to_batch(retro_projectile_pool_t *pool,
                                             retro_sprite_batch_t *batch,
                                             retro_modex_tilemap_t *tilemap,
                                             int16_t cam_x, int16_t cam_y);

/**
 * Commit projectile visibility state after batch execution.
 * 
 * Call this AFTER retro_sprite_batch_execute() to update the was_visible
 * flag for all projectiles. This is needed for correct RESTORE operations
 * in the next frame.
 * 
 * @param pool      Projectile pool
 */
void retro_projectile_pool_commit(retro_projectile_pool_t *pool);

/*============================================================================
 * SIMPLIFIED INITIALIZATION (auto-allocates scratch from VRAM cache)
 *============================================================================*/

#include <retro/vram_cache.h>

/**
 * Initialize a projectile pool with automatic scratch allocation.
 * Combines pool init + scratch allocation in one call.
 * 
 * @param pool          Pool to initialize
 * @param capacity      Max projectiles
 * @param scratch_cache VRAM cache allocator (will allocate scratch buffers)
 * @param sprite_cache  VRAM offset for projectile sprites
 * @param screen_stride Screen stride for blitting
 * @param despawn_margin Pixels off-screen before despawn
 * @return              0 on success, -1 on error
 */
int retro_projectile_pool_init_with_cache(retro_projectile_pool_t *pool,
                                           uint16_t capacity,
                                           retro_vram_cache_t *scratch_cache,
                                           uint16_t sprite_cache,
                                           uint16_t screen_stride,
                                           int16_t despawn_margin);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_PROJECTILE_H */
