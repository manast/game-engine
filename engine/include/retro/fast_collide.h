/*
 * fast_collide.h - Ultra-fast fixed-capacity collision detection for shmups
 *
 * Optimized for small entity counts (< 64 bullets, < 32 enemies, 1 player)
 * using Structure-of-Arrays (SoA) layout with packed-active arrays.
 *
 * Key design decisions:
 * - SoA layout: contiguous coordinate arrays for sequential memory access
 * - Packed-active: active entities packed to front, no skip-inactive branches
 * - Pre-computed bounds: right/bottom edges computed once per frame
 * - Zero allocation: all arrays statically sized
 * - Callback-based hit notification: caller handles game logic
 *
 * Usage:
 *   retro_bullet_array_t bullets;
 *   retro_enemy_array_t enemies;
 *   retro_fast_collide_init_bullets(&bullets);
 *   retro_fast_collide_init_enemies(&enemies);
 *
 *   // Add entities
 *   uint8_t id = retro_fast_collide_add_bullet(&bullets, x, y, 8, 16);
 *
 *   // Each frame: pre-compute bounds, then test
 *   retro_fast_collide_prepare_bullets(&bullets);
 *   retro_fast_collide_prepare_enemies(&enemies);
 *   retro_fast_collide_bullets_vs_enemies(&bullets, &enemies, on_hit, user);
 *   retro_fast_collide_enemies_vs_player(&enemies, &player_box, on_player_hit, user);
 */

#ifndef RETRO_FAST_COLLIDE_H
#define RETRO_FAST_COLLIDE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * CONFIGURATION
 *============================================================================*/

#define FAST_COLLIDE_MAX_BULLETS  64
#define FAST_COLLIDE_MAX_ENEMIES  32

/*============================================================================
 * DATA STRUCTURES (SoA layout)
 *============================================================================*/

/*
 * Bullet array - Structure of Arrays for cache-friendly iteration.
 * Active bullets are packed to indices [0..count-1], no gaps.
 */
typedef struct {
    int16_t x[FAST_COLLIDE_MAX_BULLETS];
    int16_t y[FAST_COLLIDE_MAX_BULLETS];
    int16_t right[FAST_COLLIDE_MAX_BULLETS];    /* Pre-computed: x + width */
    int16_t bottom[FAST_COLLIDE_MAX_BULLETS];   /* Pre-computed: y + height */
    uint8_t w[FAST_COLLIDE_MAX_BULLETS];        /* Width per bullet type */
    uint8_t h[FAST_COLLIDE_MAX_BULLETS];        /* Height per bullet type */
    void   *user_data[FAST_COLLIDE_MAX_BULLETS]; /* Back-pointer (projectile, etc.) */
    uint8_t count;                               /* Active count */
} retro_bullet_array_t;

/*
 * Enemy array - Structure of Arrays, same principle.
 */
typedef struct {
    int16_t x[FAST_COLLIDE_MAX_ENEMIES];
    int16_t y[FAST_COLLIDE_MAX_ENEMIES];
    int16_t right[FAST_COLLIDE_MAX_ENEMIES];
    int16_t bottom[FAST_COLLIDE_MAX_ENEMIES];
    uint8_t w[FAST_COLLIDE_MAX_ENEMIES];
    uint8_t h[FAST_COLLIDE_MAX_ENEMIES];
    void   *user_data[FAST_COLLIDE_MAX_ENEMIES];
    uint8_t count;
} retro_enemy_array_t;

/*
 * Simple AABB for the player (single entity, no array needed)
 */
typedef struct {
    int16_t x, y;
    int16_t right, bottom;  /* Pre-computed */
} retro_player_box_t;

/*============================================================================
 * HIT CALLBACKS
 *============================================================================*/

/*
 * Called when a bullet hits an enemy.
 *
 * @param bullet_idx   Index into bullet array (valid until next remove)
 * @param enemy_idx    Index into enemy array (valid until next remove)
 * @param bullet_data  user_data from bullet
 * @param enemy_data   user_data from enemy
 * @param user         User context passed to the test function
 *
 * Return 1 to remove the bullet (consumed), 0 to keep it alive
 * (piercing bullets).
 */
typedef int (*retro_bullet_enemy_hit_fn)(uint8_t bullet_idx,
                                         uint8_t enemy_idx,
                                         void *bullet_data,
                                         void *enemy_data,
                                         void *user);

/*
 * Called when an enemy hits the player.
 *
 * @param enemy_idx   Index into enemy array
 * @param enemy_data  user_data from enemy
 * @param user        User context
 */
typedef void (*retro_enemy_player_hit_fn)(uint8_t enemy_idx,
                                          void *enemy_data,
                                          void *user);

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/* Initialize arrays (set count to 0) */
void retro_fast_collide_init_bullets(retro_bullet_array_t *arr);
void retro_fast_collide_init_enemies(retro_enemy_array_t *arr);

/*============================================================================
 * ENTITY MANAGEMENT (packed-active, swap-with-last)
 *============================================================================*/

/*
 * Add a bullet. Returns index, or 0xFF if full.
 */
uint8_t retro_fast_collide_add_bullet(retro_bullet_array_t *arr,
                                       int16_t x, int16_t y,
                                       uint8_t w, uint8_t h,
                                       void *user_data);

/*
 * Remove a bullet by index (swap-with-last, O(1)).
 * WARNING: invalidates the last element's old index.
 */
void retro_fast_collide_remove_bullet(retro_bullet_array_t *arr,
                                       uint8_t idx);

/*
 * Update a bullet's position.
 */
void retro_fast_collide_move_bullet(retro_bullet_array_t *arr,
                                     uint8_t idx,
                                     int16_t x, int16_t y);

/* Same for enemies */
uint8_t retro_fast_collide_add_enemy(retro_enemy_array_t *arr,
                                      int16_t x, int16_t y,
                                      uint8_t w, uint8_t h,
                                      void *user_data);

void retro_fast_collide_remove_enemy(retro_enemy_array_t *arr,
                                      uint8_t idx);

void retro_fast_collide_move_enemy(retro_enemy_array_t *arr,
                                    uint8_t idx,
                                    int16_t x, int16_t y);

/*============================================================================
 * PRE-COMPUTATION (call once per frame before collision tests)
 *============================================================================*/

/*
 * Pre-compute right[] and bottom[] from x[]+w[] and y[]+h[].
 * Must be called after all position updates, before collision tests.
 */
void retro_fast_collide_prepare_bullets(retro_bullet_array_t *arr);
void retro_fast_collide_prepare_enemies(retro_enemy_array_t *arr);

/*
 * Set player box and pre-compute right/bottom.
 */
void retro_fast_collide_set_player(retro_player_box_t *box,
                                    int16_t x, int16_t y,
                                    uint8_t w, uint8_t h);

/*============================================================================
 * COLLISION TESTS
 *============================================================================*/

/*
 * Test all bullets against all enemies. O(B*E).
 * Calls hit_fn for each collision found.
 *
 * If hit_fn returns 1 (bullet consumed), that bullet is removed and
 * the scan continues with the next bullet.
 *
 * Bullets are iterated in reverse to safely handle removals during iteration.
 *
 * @return Total number of hits detected.
 */
int retro_fast_collide_bullets_vs_enemies(
    retro_bullet_array_t *bullets,
    retro_enemy_array_t *enemies,
    retro_bullet_enemy_hit_fn hit_fn,
    void *user);

/*
 * Test all enemies against the player box.
 *
 * @return Total number of hits detected.
 */
int retro_fast_collide_enemies_vs_player(
    const retro_enemy_array_t *enemies,
    const retro_player_box_t *player,
    retro_enemy_player_hit_fn hit_fn,
    void *user);

/*
 * Test all bullets against the player box (enemy bullets hitting player).
 *
 * @return Total number of hits detected.
 */
int retro_fast_collide_bullets_vs_player(
    retro_bullet_array_t *bullets,
    const retro_player_box_t *player,
    retro_enemy_player_hit_fn hit_fn,
    void *user);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_FAST_COLLIDE_H */
