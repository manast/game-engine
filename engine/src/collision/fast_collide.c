/*
 * fast_collide.c - Ultra-fast SoA collision detection for shmups
 *
 * All hot paths are tight loops over contiguous int16_t arrays.
 * No function calls, no pointer chasing, no division.
 */

#include "retro/fast_collide.h"

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_fast_collide_init_bullets(retro_bullet_array_t *arr)
{
    arr->count = 0;
}

void retro_fast_collide_init_enemies(retro_enemy_array_t *arr)
{
    arr->count = 0;
}

/*============================================================================
 * ENTITY MANAGEMENT
 *============================================================================*/

uint8_t retro_fast_collide_add_bullet(retro_bullet_array_t *arr,
                                       int16_t x, int16_t y,
                                       uint8_t w, uint8_t h,
                                       void *user_data)
{
    uint8_t i;

    if (arr->count >= FAST_COLLIDE_MAX_BULLETS) return 0xFF;

    i = arr->count++;
    arr->x[i] = x;
    arr->y[i] = y;
    arr->w[i] = w;
    arr->h[i] = h;
    arr->user_data[i] = user_data;
    return i;
}

void retro_fast_collide_remove_bullet(retro_bullet_array_t *arr,
                                       uint8_t idx)
{
    uint8_t last;

    if (idx >= arr->count) return;

    last = --arr->count;
    if (idx != last) {
        arr->x[idx]         = arr->x[last];
        arr->y[idx]         = arr->y[last];
        arr->right[idx]     = arr->right[last];
        arr->bottom[idx]    = arr->bottom[last];
        arr->w[idx]         = arr->w[last];
        arr->h[idx]         = arr->h[last];
        arr->user_data[idx] = arr->user_data[last];
    }
}

void retro_fast_collide_move_bullet(retro_bullet_array_t *arr,
                                     uint8_t idx,
                                     int16_t x, int16_t y)
{
    arr->x[idx] = x;
    arr->y[idx] = y;
}

uint8_t retro_fast_collide_add_enemy(retro_enemy_array_t *arr,
                                      int16_t x, int16_t y,
                                      uint8_t w, uint8_t h,
                                      void *user_data)
{
    uint8_t i;

    if (arr->count >= FAST_COLLIDE_MAX_ENEMIES) return 0xFF;

    i = arr->count++;
    arr->x[i] = x;
    arr->y[i] = y;
    arr->w[i] = w;
    arr->h[i] = h;
    arr->user_data[i] = user_data;
    return i;
}

void retro_fast_collide_remove_enemy(retro_enemy_array_t *arr,
                                      uint8_t idx)
{
    uint8_t last;

    if (idx >= arr->count) return;

    last = --arr->count;
    if (idx != last) {
        arr->x[idx]         = arr->x[last];
        arr->y[idx]         = arr->y[last];
        arr->right[idx]     = arr->right[last];
        arr->bottom[idx]    = arr->bottom[last];
        arr->w[idx]         = arr->w[last];
        arr->h[idx]         = arr->h[last];
        arr->user_data[idx] = arr->user_data[last];
    }
}

void retro_fast_collide_move_enemy(retro_enemy_array_t *arr,
                                    uint8_t idx,
                                    int16_t x, int16_t y)
{
    arr->x[idx] = x;
    arr->y[idx] = y;
}

/*============================================================================
 * PRE-COMPUTATION
 *============================================================================*/

void retro_fast_collide_prepare_bullets(retro_bullet_array_t *arr)
{
    uint8_t i;
    uint8_t n = arr->count;

    for (i = 0; i < n; i++) {
        arr->right[i]  = arr->x[i] + arr->w[i];
        arr->bottom[i] = arr->y[i] + arr->h[i];
    }
}

void retro_fast_collide_prepare_enemies(retro_enemy_array_t *arr)
{
    uint8_t i;
    uint8_t n = arr->count;

    for (i = 0; i < n; i++) {
        arr->right[i]  = arr->x[i] + arr->w[i];
        arr->bottom[i] = arr->y[i] + arr->h[i];
    }
}

void retro_fast_collide_set_player(retro_player_box_t *box,
                                    int16_t x, int16_t y,
                                    uint8_t w, uint8_t h)
{
    box->x      = x;
    box->y      = y;
    box->right  = x + w;
    box->bottom = y + h;
}

/*============================================================================
 * COLLISION TESTS
 *============================================================================*/

int retro_fast_collide_bullets_vs_enemies(
    retro_bullet_array_t *bullets,
    retro_enemy_array_t *enemies,
    retro_bullet_enemy_hit_fn hit_fn,
    void *user)
{
    int hits = 0;
    int b;

    /* Iterate bullets in reverse so swap-with-last removal is safe */
    for (b = (int)bullets->count - 1; b >= 0; b--) {
        int16_t bx = bullets->x[b];
        int16_t by = bullets->y[b];
        int16_t br = bullets->right[b];
        int16_t bb = bullets->bottom[b];
        uint8_t e;
        uint8_t en = enemies->count;

        for (e = 0; e < en; e++) {
            if (bx < enemies->right[e] &&
                br > enemies->x[e] &&
                by < enemies->bottom[e] &&
                bb > enemies->y[e]) {
                /* Hit! */
                hits++;
                if (hit_fn) {
                    int consumed = hit_fn((uint8_t)b, e,
                                          bullets->user_data[b],
                                          enemies->user_data[e],
                                          user);
                    if (consumed) {
                        retro_fast_collide_remove_bullet(bullets, (uint8_t)b);
                        break;  /* This bullet is gone, next bullet */
                    }
                }
            }
        }
    }

    return hits;
}

int retro_fast_collide_enemies_vs_player(
    const retro_enemy_array_t *enemies,
    const retro_player_box_t *player,
    retro_enemy_player_hit_fn hit_fn,
    void *user)
{
    int hits = 0;
    uint8_t e;
    uint8_t en = enemies->count;
    int16_t px = player->x;
    int16_t py = player->y;
    int16_t pr = player->right;
    int16_t pb = player->bottom;

    for (e = 0; e < en; e++) {
        if (enemies->x[e] < pr &&
            enemies->right[e] > px &&
            enemies->y[e] < pb &&
            enemies->bottom[e] > py) {
            hits++;
            if (hit_fn) {
                hit_fn(e, enemies->user_data[e], user);
            }
        }
    }

    return hits;
}

int retro_fast_collide_bullets_vs_player(
    retro_bullet_array_t *bullets,
    const retro_player_box_t *player,
    retro_enemy_player_hit_fn hit_fn,
    void *user)
{
    int hits = 0;
    int b;
    int16_t px = player->x;
    int16_t py = player->y;
    int16_t pr = player->right;
    int16_t pb = player->bottom;

    for (b = (int)bullets->count - 1; b >= 0; b--) {
        if (bullets->x[b] < pr &&
            bullets->right[b] > px &&
            bullets->y[b] < pb &&
            bullets->bottom[b] > py) {
            hits++;
            if (hit_fn) {
                hit_fn((uint8_t)b, bullets->user_data[b], user);
            }
        }
    }

    return hits;
}
