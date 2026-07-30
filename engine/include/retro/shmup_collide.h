/*
 * shmup_collide.h - Shmup collision integration layer
 *
 * Bridges the low-level fast_collide SoA collision primitive with the
 * engine's projectile pool, spawn manager, and composite actor systems.
 *
 * Designed for vertical/horizontal shoot-em-ups with:
 * - Player bullets vs enemies (with callback for hit reactions)
 * - Enemy bodies vs player (with callback for damage)
 * - Enemy bullets vs player (separate enemy bullet pool)
 *
 * Key design:
 * - One-call-per-frame update: syncs positions, pre-computes bounds, tests
 * - Rebuilds SoA arrays each frame from source-of-truth (pool/manager)
 * - Callback-driven: game code decides hit reactions
 * - Zero allocation: all arrays statically sized inside the collider
 *
 * Bullet user_data = pointer to retro_projectile_t (for despawning)
 * Enemy user_data  = pointer to retro_composite_actor_t (for state changes)
 *
 * Usage:
 *   retro_shmup_collider_t col;
 *   retro_shmup_collider_init(&col);
 *   col.bullet_w = 16;  col.bullet_h = 16;
 *   col.enemy_w  = 32;  col.enemy_h  = 32;
 *   col.player_w = 16;  col.player_h = 16;
 *   col.alive_state = ENEMY_STATE_ALIVE;
 *   col.on_bullet_enemy = my_bullet_hit_callback;
 *   col.user_ctx = NULL;  // or game state pointer
 *
 *   // Each frame:
 *   retro_shmup_collider_update(&col, &pool, &mgr, actors, MAX_ENEMIES,
 *                                player_x, player_y, scroll_y);
 */

#ifndef RETRO_SHMUP_COLLIDE_H
#define RETRO_SHMUP_COLLIDE_H

#include <retro/fast_collide.h>
#include <retro/projectile.h>
#include <retro/spawn.h>
#include <retro/composite_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * COLLIDER CONTEXT
 *============================================================================*/

typedef struct {
    /* Internal SoA arrays (rebuilt each frame from pool/manager) */
    retro_bullet_array_t bullets;
    retro_bullet_array_t enemy_bullets;
    retro_enemy_array_t  enemies;
    retro_player_box_t   player;

    /* Hitbox dimensions (configured once at init) */
    uint8_t bullet_w, bullet_h;    /* Player bullet hitbox */
    uint8_t enemy_bullet_w, enemy_bullet_h; /* Enemy bullet hitbox */
    uint8_t enemy_w,  enemy_h;     /* Enemy body hitbox */
    uint8_t player_w, player_h;    /* Player hitbox */

    /*
     * Composite actor anim_state that means "alive and hittable".
     * Enemies whose composite actor has a different anim_state are
     * excluded from collision (e.g., already exploding).
     */
    uint8_t alive_state;

    /*
     * Hit callbacks. Set during initialization.
     *
     * on_bullet_enemy:
     *   bullet_data = (retro_projectile_t *)  - the projectile that hit
     *   enemy_data  = (retro_composite_actor_t *) - the enemy that was hit
     *   Return 1 to consume bullet, 0 for piercing.
     *
     * on_enemy_player:
     *   enemy_data = (retro_composite_actor_t *) - the enemy that hit player
     *   Called once per overlapping enemy.
     */
    retro_bullet_enemy_hit_fn  on_bullet_enemy;
    retro_enemy_player_hit_fn  on_enemy_player;
    retro_enemy_player_hit_fn  on_enemy_bullet_player;
    void *user_ctx;

    /* Results from last update (for debug/HUD display) */
    uint8_t bullet_enemy_hits;
    uint8_t enemy_player_hits;
    uint8_t enemy_bullet_player_hits;
    uint8_t synced_bullets;   /* How many active bullets were synced */
    uint8_t synced_enemy_bullets;
    uint8_t synced_enemies;   /* How many hittable enemies were synced */
} retro_shmup_collider_t;

/*============================================================================
 * API
 *============================================================================*/

/**
 * Initialize collider to zeroes. Must be called once before use.
 * After init, configure the hitbox sizes, alive_state, and callbacks
 * by setting struct fields directly.
 */
void retro_shmup_collider_init(retro_shmup_collider_t *col);

/**
 * Sync + test all collisions for this frame.
 *
 * This single call performs the complete collision pipeline:
 *   1. Rebuilds bullet SoA from active projectiles
 *      - Converts projectile Y from world to screen coords via scroll_y
 *      - Sets bullet user_data = pointer to retro_projectile_t
 *   2. Rebuilds enemy SoA from spawn manager + composite actors
 *      - Only includes ENEMY_STATE_ACTIVE enemies with anim_state == alive_state
 *      - Uses enemy screen_x/screen_y from spawn manager slots
 *      - Sets enemy user_data = pointer to retro_composite_actor_t
 *   3. Sets player hitbox from given screen coordinates
 *   4. Pre-computes right/bottom bounds for all entities
 *   5. Runs bullet-vs-enemy test (calls on_bullet_enemy per hit)
 *   6. Runs enemy-vs-player test (calls on_enemy_player per overlap)
 *
 * Call once per frame, BEFORE composite actor update so state changes
 * (e.g., transitioning to EXPLODING) take effect in the same frame.
 *
 * @param col          Configured collider context
 * @param pool         Player's projectile pool (non-const: callback may despawn)
 * @param mgr          Spawn manager with active enemy slots
 * @param actors       Composite actor array parallel to mgr->enemies[]
 * @param max_enemies  Size of the actors[] array (usually MAX_ENEMIES)
 * @param player_x     Player's screen X position
 * @param player_y     Player's screen Y position
 * @param scroll_y     Current vertical scroll offset (for world→screen conversion)
 */
void retro_shmup_collider_update(
    retro_shmup_collider_t *col,
    retro_projectile_pool_t *pool,
    const retro_spawn_manager_t *mgr,
    retro_composite_actor_t *actors,
    uint8_t max_enemies,
    int16_t player_x, int16_t player_y,
    int16_t scroll_y);

/**
 * Camera-aware variant for projectiles stored in full world coordinates.
 * Enemy and player hitboxes remain screen-space.
 */
void retro_shmup_collider_update_ex(
    retro_shmup_collider_t *col,
    retro_projectile_pool_t *pool,
    const retro_spawn_manager_t *mgr,
    retro_composite_actor_t *actors,
    uint8_t max_enemies,
    int16_t player_x, int16_t player_y,
    int16_t camera_x, int16_t camera_y);

/**
 * Sync and test an enemy projectile pool against the player.
 *
 * Hit projectiles are despawned after on_enemy_bullet_player is called.
 * The callback receives the projectile pointer as its data argument. A hit
 * is still consumed when no callback is installed.
 *
 * @return Number of enemy bullets that hit the player this frame.
 */
uint8_t retro_shmup_collider_update_enemy_bullets(
    retro_shmup_collider_t *col,
    retro_projectile_pool_t *pool,
    int16_t player_x, int16_t player_y,
    int16_t scroll_y);

uint8_t retro_shmup_collider_update_enemy_bullets_ex(
    retro_shmup_collider_t *col,
    retro_projectile_pool_t *pool,
    int16_t player_x, int16_t player_y,
    int16_t camera_x, int16_t camera_y);

/**
 * Sync bullets only (without running collision tests).
 * Useful if you need custom collision logic but still want the sync step.
 */
void retro_shmup_collider_sync_bullets(
    retro_shmup_collider_t *col,
    const retro_projectile_pool_t *pool,
    int16_t scroll_y);

void retro_shmup_collider_sync_bullets_ex(
    retro_shmup_collider_t *col,
    const retro_projectile_pool_t *pool,
    int16_t camera_x, int16_t camera_y);

/**
 * Sync enemies only (without running collision tests).
 * Useful if you need custom collision logic but still want the sync step.
 */
void retro_shmup_collider_sync_enemies(
    retro_shmup_collider_t *col,
    const retro_spawn_manager_t *mgr,
    retro_composite_actor_t *actors,
    uint8_t max_enemies);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_SHMUP_COLLIDE_H */
