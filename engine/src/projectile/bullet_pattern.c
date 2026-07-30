/**
 * @file bullet_pattern.c
 * @brief Bullet pattern system implementation
 *
 * Integer-only math for 286/386 DOS targets.
 * Sin/cos table with 256 entries (1.4° resolution).
 */

#include <retro/bullet_pattern.h>
#include <retro/projectile.h>

/*============================================================================
 * SINE TABLE (256 entries, values -127 to +127)
 *
 * sin_table[i] = round(sin(i * 2*PI / 256) * 127)
 *
 * Angle convention:
 *   0   = right  (sin=0,   cos=+127)
 *   64  = down   (sin=+127, cos=0)
 *   128 = left   (sin=0,   cos=-127)
 *   192 = up     (sin=-127, cos=0)
 *============================================================================*/
static const int8_t sin_table[256] = {
    /* 0-15 */
       0,    3,    6,    9,   12,   16,   19,   22,
      25,   28,   31,   34,   37,   40,   43,   46,
    /* 16-31 */
      49,   51,   54,   57,   60,   62,   65,   67,
      70,   72,   75,   77,   79,   81,   84,   86,
    /* 32-47 */
      88,   90,   92,   94,   96,   97,   99,  101,
     102,  104,  105,  107,  108,  109,  111,  112,
    /* 48-63 */
     113,  114,  115,  116,  117,  118,  119,  119,
     120,  121,  121,  122,  122,  123,  123,  123,
    /* 64-79 */
     124,  123,  123,  123,  122,  122,  121,  121,
     120,  119,  119,  118,  117,  116,  115,  114,
    /* 80-95 */
     113,  112,  111,  109,  108,  107,  105,  104,
     102,  101,   99,   97,   96,   94,   92,   90,
    /* 96-111 */
      88,   86,   84,   81,   79,   77,   75,   72,
      70,   67,   65,   62,   60,   57,   54,   51,
    /* 112-127 */
      49,   46,   43,   40,   37,   34,   31,   28,
      25,   22,   19,   16,   12,    9,    6,    3,
    /* 128-143 */
       0,   -3,   -6,   -9,  -12,  -16,  -19,  -22,
     -25,  -28,  -31,  -34,  -37,  -40,  -43,  -46,
    /* 144-159 */
     -49,  -51,  -54,  -57,  -60,  -62,  -65,  -67,
     -70,  -72,  -75,  -77,  -79,  -81,  -84,  -86,
    /* 160-175 */
     -88,  -90,  -92,  -94,  -96,  -97,  -99, -101,
    -102, -104, -105, -107, -108, -109, -111, -112,
    /* 176-191 */
    -113, -114, -115, -116, -117, -118, -119, -119,
    -120, -121, -121, -122, -122, -123, -123, -123,
    /* 192-207 */
    -124, -123, -123, -123, -122, -122, -121, -121,
    -120, -119, -119, -118, -117, -116, -115, -114,
    /* 208-223 */
    -113, -112, -111, -109, -108, -107, -105, -104,
    -102, -101,  -99,  -97,  -96,  -94,  -92,  -90,
    /* 224-239 */
     -88,  -86,  -84,  -81,  -79,  -77,  -75,  -72,
     -70,  -67,  -65,  -62,  -60,  -57,  -54,  -51,
    /* 240-255 */
     -49,  -46,  -43,  -40,  -37,  -34,  -31,  -28,
     -25,  -22,  -19,  -16,  -12,   -9,   -6,   -3
};

/*============================================================================
 * ANGLE UTILITIES
 *============================================================================*/

int8_t retro_pattern_sin(uint8_t angle)
{
    return sin_table[angle];
}

int8_t retro_pattern_cos(uint8_t angle)
{
    return sin_table[(angle + 64) & 0xFF];
}

void retro_pattern_angle_to_velocity(uint8_t angle, uint8_t speed,
                                      int16_t *vx, int16_t *vy)
{
    /* vx = speed * cos(angle) / 124
     * vy = speed * sin(angle) / 124
     * Using 124 (not 127) so max-component shots at cardinal directions
     * round to exactly 'speed'. 124 is close enough to not distort diagonals.
     * +62 for rounding to nearest integer. */
    int16_t sv = sin_table[angle];
    int16_t cv = sin_table[(angle + 64) & 0xFF];

    *vx = (int16_t)(((int16_t)speed * cv + 62) / 124);
    *vy = (int16_t)(((int16_t)speed * sv + 62) / 124);
}

uint8_t retro_pattern_angle_to(int16_t x1, int16_t y1,
                                int16_t x2, int16_t y2)
{
    int16_t dx = x2 - x1;
    int16_t dy = y2 - y1;
    uint16_t adx, ady;
    uint8_t angle;

    /* Handle zero-length vector */
    if (dx == 0 && dy == 0) return 0;

    adx = (uint16_t)(dx < 0 ? -dx : dx);
    ady = (uint16_t)(dy < 0 ? -dy : dy);

    /* Compute angle in first octant (0-32) using 16-bit math.
     * ady << 5 = ady * 32.  Max screen distance ~400, so max product = 12800.
     * Fits uint16_t.  Result is 0-32. */
    if (adx >= ady) {
        if (adx == 0) return 0;
        angle = (uint8_t)(((uint16_t)(ady << 5)) / adx);
    } else {
        angle = 64 - (uint8_t)(((uint16_t)(adx << 5)) / ady);
    }

    /* Map to correct quadrant:
     *   dx>=0, dy>=0 → angle        (0-63, right-down)
     *   dx<0,  dy>=0 → 128-angle    (65-128, left-down)
     *   dx<0,  dy<0  → 128+angle    (129-192, left-up)
     *   dx>=0, dy<0  → 256-angle    (193-255, right-up) → wraps via uint8_t */
    if (dx >= 0) {
        if (dy >= 0) {
            return angle;
        } else {
            return (uint8_t)(0 - angle);  /* 256 - angle */
        }
    } else {
        if (dy >= 0) {
            return 128 - angle;
        } else {
            return 128 + angle;
        }
    }
}

/*============================================================================
 * IMMEDIATE FIRE FUNCTIONS
 *============================================================================*/

uint8_t retro_pattern_fire_radial(retro_projectile_pool_t *pool,
                                   int16_t x, int16_t y,
                                   uint8_t count, uint8_t speed,
                                   uint8_t start_angle, uint8_t bullet_type)
{
    uint8_t fired = 0;
    uint8_t i;
    uint8_t angle_step;
    uint8_t angle;
    int16_t vx, vy;

    if (!pool || count == 0) return 0;

    /* 256 / count = degrees between bullets */
    angle_step = 256 / count;
    angle = start_angle;

    for (i = 0; i < count; i++) {
        retro_pattern_angle_to_velocity(angle, speed, &vx, &vy);
        if (retro_projectile_fire(pool, x, y, vx, vy, bullet_type)) {
            fired++;
        }
        angle += angle_step;
    }

    return fired;
}

retro_projectile_t *retro_pattern_fire_aimed(
    retro_projectile_pool_t *pool,
    int16_t x, int16_t y,
    int16_t target_x, int16_t target_y,
    uint8_t speed, uint8_t bullet_type)
{
    uint8_t angle;
    int16_t vx, vy;

    if (!pool) return (retro_projectile_t *)0;

    angle = retro_pattern_angle_to(x, y, target_x, target_y);
    retro_pattern_angle_to_velocity(angle, speed, &vx, &vy);

    return retro_projectile_fire(pool, x, y, vx, vy, bullet_type);
}

uint8_t retro_pattern_fire_spread(retro_projectile_pool_t *pool,
                                   int16_t x, int16_t y,
                                   uint8_t center_angle, uint8_t spread_angle,
                                   uint8_t count, uint8_t speed,
                                   uint8_t bullet_type)
{
    uint8_t fired = 0;
    uint8_t i;
    uint8_t angle;
    uint8_t step;
    int16_t vx, vy;

    if (!pool || count == 0) return 0;

    if (count == 1) {
        /* Single bullet at center angle */
        retro_pattern_angle_to_velocity(center_angle, speed, &vx, &vy);
        if (retro_projectile_fire(pool, x, y, vx, vy, bullet_type)) {
            return 1;
        }
        return 0;
    }

    /* Fan: evenly space 'count' bullets across 'spread_angle' arc.
     * First bullet at center - spread/2, last at center + spread/2. */
    step = spread_angle / (count - 1);
    angle = center_angle - (spread_angle / 2);

    for (i = 0; i < count; i++) {
        retro_pattern_angle_to_velocity(angle, speed, &vx, &vy);
        if (retro_projectile_fire(pool, x, y, vx, vy, bullet_type)) {
            fired++;
        }
        angle += step;
    }

    return fired;
}

uint8_t retro_pattern_fire_aimed_spread(retro_projectile_pool_t *pool,
                                         int16_t x, int16_t y,
                                         int16_t target_x, int16_t target_y,
                                         uint8_t spread_angle, uint8_t count,
                                         uint8_t speed, uint8_t bullet_type)
{
    uint8_t center = retro_pattern_angle_to(x, y, target_x, target_y);
    return retro_pattern_fire_spread(pool, x, y, center, spread_angle,
                                     count, speed, bullet_type);
}

/*============================================================================
 * PATTERN EMITTER
 *============================================================================*/

void retro_pattern_emitter_start(retro_pattern_emitter_t *em,
                                  const retro_bullet_pattern_def_t *def,
                                  int16_t x, int16_t y)
{
    if (!em || !def) return;

    em->def = def;
    em->origin_x = x;
    em->origin_y = y;
    em->target_x = x;
    em->target_y = y + 100;    /* Default: aim downward */
    em->current_angle = def->base_angle;
    em->bursts_fired = 0;
    em->timer = 0;             /* Fire immediately on first update */
    em->active = 1;
}

void retro_pattern_emitter_set_target(retro_pattern_emitter_t *em,
                                       int16_t target_x, int16_t target_y)
{
    if (!em) return;
    em->target_x = target_x;
    em->target_y = target_y;
}

void retro_pattern_emitter_set_origin(retro_pattern_emitter_t *em,
                                       int16_t x, int16_t y)
{
    if (!em) return;
    em->origin_x = x;
    em->origin_y = y;
}

void retro_pattern_emitter_stop(retro_pattern_emitter_t *em)
{
    if (!em) return;
    em->active = 0;
    em->def = (const retro_bullet_pattern_def_t *)0;
}

uint8_t retro_pattern_emitter_update(retro_pattern_emitter_t *em,
                                      retro_projectile_pool_t *pool)
{
    const retro_bullet_pattern_def_t *def;
    uint8_t fired = 0;
    uint8_t aim_angle;

    if (!em || !em->active || !em->def || !pool) return 0;

    def = em->def;

    /* Wait for timer */
    if (em->timer > 0) {
        em->timer--;
        return 0;
    }

    /* Fire based on pattern type */
    switch (def->type) {
    case PATTERN_RADIAL:
        fired = retro_pattern_fire_radial(pool,
            em->origin_x, em->origin_y,
            def->bullet_count, def->speed,
            em->current_angle, def->bullet_type);
        em->current_angle += def->angle_step;
        break;

    case PATTERN_SPREAD:
        fired = retro_pattern_fire_spread(pool,
            em->origin_x, em->origin_y,
            em->current_angle, def->spread_angle,
            def->bullet_count, def->speed, def->bullet_type);
        em->current_angle += def->angle_step;
        break;

    case PATTERN_SPIRAL:
        /* Fire a single bullet at current angle, then rotate */
        {
            int16_t vx, vy;
            retro_pattern_angle_to_velocity(em->current_angle, def->speed,
                                             &vx, &vy);
            if (retro_projectile_fire_ex(pool,
                    em->origin_x, em->origin_y,
                    vx, vy, def->bullet_type, def->flags,
                    def->bullet_lifetime, 0)) {
                fired = 1;
            }
            em->current_angle += def->angle_step;
        }
        break;

    case PATTERN_STREAM:
        /* Fire a single bullet at fixed angle */
        {
            int16_t vx, vy;
            retro_pattern_angle_to_velocity(def->base_angle, def->speed,
                                             &vx, &vy);
            if (retro_projectile_fire_ex(pool,
                    em->origin_x, em->origin_y,
                    vx, vy, def->bullet_type, def->flags,
                    def->bullet_lifetime, 0)) {
                fired = 1;
            }
        }
        break;

    case PATTERN_AIMED:
        /* Fire a single bullet aimed at current target */
        if (retro_pattern_fire_aimed(pool,
                em->origin_x, em->origin_y,
                em->target_x, em->target_y,
                def->speed, def->bullet_type)) {
            fired = 1;
        }
        break;

    case PATTERN_AIMED_SPREAD:
        aim_angle = retro_pattern_angle_to(
            em->origin_x, em->origin_y,
            em->target_x, em->target_y);
        fired = retro_pattern_fire_spread(pool,
            em->origin_x, em->origin_y,
            aim_angle, def->spread_angle,
            def->bullet_count, def->speed, def->bullet_type);
        break;
    }

    /* Advance burst counter */
    em->bursts_fired++;

    /* Check if pattern is complete */
    if (def->burst_count > 0 && em->bursts_fired >= def->burst_count) {
        em->active = 0;
        return fired;
    }

    /* Reset timer for next burst */
    em->timer = def->burst_interval;

    return fired;
}
