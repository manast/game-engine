/*
 * shmup_collide.c - Shmup collision integration layer
 *
 * Bridges fast_collide SoA arrays with projectile pool and spawn manager.
 * Rebuilds collision arrays each frame from the source-of-truth systems,
 * then runs the optimized brute-force AABB tests.
 */

#include "retro/shmup_collide.h"

#ifndef NULL
#define NULL ((void *)0)
#endif

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_shmup_collider_init(retro_shmup_collider_t *col)
{
    uint8_t *p = (uint8_t *)col;
    uint16_t i;
    for (i = 0; i < sizeof(*col); i++) {
        p[i] = 0;
    }
}

/*============================================================================
 * SYNC HELPERS
 *============================================================================*/

void retro_shmup_collider_sync_bullets(
    retro_shmup_collider_t *col,
    const retro_projectile_pool_t *pool,
    int16_t scroll_y)
{
    retro_shmup_collider_sync_bullets_ex(col, pool, 0, scroll_y);
}

void retro_shmup_collider_sync_bullets_ex(
    retro_shmup_collider_t *col,
    const retro_projectile_pool_t *pool,
    int16_t camera_x, int16_t camera_y)
{
    uint16_t i;
    uint16_t cap = pool->capacity;

    col->bullets.count = 0;

    for (i = 0; i < cap; i++) {
        /* Cast away const for user_data storage - caller owns the pool */
        retro_projectile_t *proj =
            (retro_projectile_t *)&pool->projectiles[i];

        if (!proj->active) continue;

        retro_fast_collide_add_bullet(&col->bullets,
            proj->x - camera_x,
            proj->y - camera_y,
            col->bullet_w, col->bullet_h,
            (void *)proj);
    }

    col->synced_bullets = col->bullets.count;
}

void retro_shmup_collider_sync_enemies(
    retro_shmup_collider_t *col,
    const retro_spawn_manager_t *mgr,
    retro_composite_actor_t *actors,
    uint8_t max_enemies)
{
    uint8_t i;

    col->enemies.count = 0;

    for (i = 0; i < max_enemies; i++) {
        const retro_enemy_slot_t *enemy = &mgr->enemies[i];

        /* Skip inactive enemies */
        if (enemy->state != ENEMY_STATE_ACTIVE) continue;

        /* Skip enemies not in the "alive" animation state (e.g., exploding) */
        if (actors[i].anim_state != col->alive_state) continue;

        retro_fast_collide_add_enemy(&col->enemies,
            enemy->screen_x, enemy->screen_y,
            col->enemy_w, col->enemy_h,
            (void *)&actors[i]);
    }

    col->synced_enemies = col->enemies.count;
}

/*============================================================================
 * MAIN UPDATE
 *============================================================================*/

void retro_shmup_collider_update(
    retro_shmup_collider_t *col,
    retro_projectile_pool_t *pool,
    const retro_spawn_manager_t *mgr,
    retro_composite_actor_t *actors,
    uint8_t max_enemies,
    int16_t player_x, int16_t player_y,
    int16_t scroll_y)
{
    retro_shmup_collider_update_ex(col, pool, mgr, actors, max_enemies,
                                   player_x, player_y, 0, scroll_y);
}

void retro_shmup_collider_update_ex(
    retro_shmup_collider_t *col,
    retro_projectile_pool_t *pool,
    const retro_spawn_manager_t *mgr,
    retro_composite_actor_t *actors,
    uint8_t max_enemies,
    int16_t player_x, int16_t player_y,
    int16_t camera_x, int16_t camera_y)
{
    /* Step 1: Rebuild bullet SoA from projectile pool */
    retro_shmup_collider_sync_bullets_ex(col, pool, camera_x, camera_y);

    /* Step 2: Rebuild enemy SoA from spawn manager + composite actors */
    retro_shmup_collider_sync_enemies(col, mgr, actors, max_enemies);

    /* Step 3: Set player hitbox */
    retro_fast_collide_set_player(&col->player,
        player_x, player_y,
        col->player_w, col->player_h);

    /* Step 4: Pre-compute right/bottom bounds for all entities */
    retro_fast_collide_prepare_bullets(&col->bullets);
    retro_fast_collide_prepare_enemies(&col->enemies);

    /* Step 5: Bullet-vs-enemy test */
    col->bullet_enemy_hits = 0;
    if (col->on_bullet_enemy &&
        col->bullets.count > 0 && col->enemies.count > 0) {
        col->bullet_enemy_hits = (uint8_t)retro_fast_collide_bullets_vs_enemies(
            &col->bullets, &col->enemies,
            col->on_bullet_enemy, col->user_ctx);
    }

    /* Step 6: Enemy-vs-player test */
    col->enemy_player_hits = 0;
    if (col->on_enemy_player && col->enemies.count > 0) {
        col->enemy_player_hits = (uint8_t)retro_fast_collide_enemies_vs_player(
            &col->enemies, &col->player,
            col->on_enemy_player, col->user_ctx);
    }
}

typedef struct {
    retro_shmup_collider_t *collider;
    retro_projectile_pool_t *pool;
} enemy_bullet_hit_context_t;

static void handle_enemy_bullet_hit(uint8_t bullet_idx,
                                    void *bullet_data,
                                    void *user)
{
    enemy_bullet_hit_context_t *context =
        (enemy_bullet_hit_context_t *)user;
    retro_projectile_t *projectile = (retro_projectile_t *)bullet_data;

    if (context->collider->on_enemy_bullet_player) {
        context->collider->on_enemy_bullet_player(
            bullet_idx, bullet_data, context->collider->user_ctx);
    }
    retro_projectile_despawn(context->pool, projectile);
}

uint8_t retro_shmup_collider_update_enemy_bullets(
    retro_shmup_collider_t *col,
    retro_projectile_pool_t *pool,
    int16_t player_x, int16_t player_y,
    int16_t scroll_y)
{
    return retro_shmup_collider_update_enemy_bullets_ex(
        col, pool, player_x, player_y, 0, scroll_y);
}

uint8_t retro_shmup_collider_update_enemy_bullets_ex(
    retro_shmup_collider_t *col,
    retro_projectile_pool_t *pool,
    int16_t player_x, int16_t player_y,
    int16_t camera_x, int16_t camera_y)
{
    enemy_bullet_hit_context_t context;
    uint16_t i;

    if (!col || !pool) return 0;

    col->enemy_bullets.count = 0;
    for (i = 0; i < pool->capacity; i++) {
        retro_projectile_t *projectile = &pool->projectiles[i];
        if (!projectile->active) continue;

        retro_fast_collide_add_bullet(&col->enemy_bullets,
            projectile->x - camera_x, projectile->y - camera_y,
            col->enemy_bullet_w, col->enemy_bullet_h,
            (void *)projectile);
    }
    col->synced_enemy_bullets = col->enemy_bullets.count;

    retro_fast_collide_set_player(&col->player,
        player_x, player_y, col->player_w, col->player_h);
    retro_fast_collide_prepare_bullets(&col->enemy_bullets);

    context.collider = col;
    context.pool = pool;
    col->enemy_bullet_player_hits =
        (uint8_t)retro_fast_collide_bullets_vs_player(
            &col->enemy_bullets, &col->player,
            handle_enemy_bullet_hit, &context);

    return col->enemy_bullet_player_hits;
}
