/*
 * camera.c - Modern camera system implementation
 *
 * All math is integer-based for DOS compatibility.
 * Uses 8.8 fixed point where sub-pixel precision is needed.
 */

#include "retro/camera.h"

/*============================================================================
 * INTERNAL HELPERS
 *============================================================================*/

/* Simple 16-bit LCG random number generator */
static uint16_t camera_rand(retro_camera_t *cam)
{
    cam->rng_state = cam->rng_state * 25173 + 13849;
    return cam->rng_state;
}

/* Random value in range [-range, +range] */
static int16_t camera_rand_range(retro_camera_t *cam, int16_t range)
{
    uint16_t r;
    if (range == 0) return 0;
    r = camera_rand(cam);
    /* Scale to 0..2*range, then subtract range */
    return (int16_t)((r % (range * 2 + 1)) - range);
}

/* Integer lerp: a + (b - a) * t / 16, where t is 1-16 */
static int16_t lerp_i16(int16_t a, int16_t b, uint8_t t)
{
    if (t >= 16) return b;
    if (t == 0) return a;
    return a + (((int32_t)(b - a) * t) >> 4);
}

/* Clamp value to range */
static int16_t clamp_i16(int16_t val, int16_t min, int16_t max)
{
    if (val < min) return min;
    if (val > max) return max;
    return val;
}

/* Absolute value */
static int16_t abs_i16(int16_t val)
{
    return val < 0 ? -val : val;
}

/* Sign of value (-1, 0, +1) */
static int8_t sign_i16(int16_t val)
{
    if (val > 0) return 1;
    if (val < 0) return -1;
    return 0;
}

/* Extract integer part from 8.8 fixed point (handles negatives correctly) */
static int16_t fixed88_to_int(int16_t fp)
{
    /* For positive: simply >> 8 */
    /* For negative: floor division (round toward -infinity) */
    if (fp >= 0) {
        return fp >> 8;
    } else {
        /* Convert to positive magnitude to avoid truncation errors */
        int32_t mag = -(int32_t)fp;  /* e.g. fp=-256 -> mag=256 */
        /* Floor: (-1.0) -> -1, (-1.1) -> -2. Adding 255 keeps fractions in range */
        return (int16_t)(-((mag + 255) >> 8));
    }
}

/* Extract fractional part from 8.8 fixed point (always 0-255) */
static int16_t fixed88_frac(int16_t fp)
{
    if (fp >= 0) {
        return fp & 0xFF;
    } else {
        /* For negative: wrap fractional part to positive */
        int16_t frac = fp & 0xFF;
        return frac ? (256 - frac) : 0;
    }
}

/* Simple sine approximation for shake (returns -256 to +256) */
/* Uses a 256-entry quarter-wave lookup, linearly approximated */
static int16_t sine_approx(uint16_t angle)
{
    /* angle is 0-1023 for full cycle */
    uint16_t quadrant = (angle >> 8) & 3;
    uint16_t phase = angle & 0xFF;
    
    /* Linear approximation in each quadrant */
    int16_t value;
    if (phase < 128) {
        value = (int16_t)(phase * 2);  /* 0 to 256 */
    } else {
        value = (int16_t)(512 - phase * 2);  /* 256 to 0 */
    }
    
    switch (quadrant) {
        case 0: return value;           /* 0 to 256 */
        case 1: return 256 - (value - 256) * -1;  /* 256 to 0... simplified */
        case 2: return -value;          /* 0 to -256 */
        case 3: return -(256 - value);  /* -256 to 0 */
    }
    
    /* Simple quadrant handling */
    switch (quadrant) {
        case 0: return value;
        case 1: return 256 - (phase < 128 ? (256 - value) : (value - 256));
        case 2: return -value;
        case 3: return -(256 - value);
    }
    return 0;
}

/* Simplified sine: input 0-255 for quarter wave, returns 0-256 */
static int16_t fast_sine(uint16_t angle)
{
    /* Full period = 1024 units */
    /* 0-255: rising, 256-511: falling, 512-767: rising negative, 768-1023: falling negative */
    uint16_t phase = angle & 0x3FF;  /* Wrap to 0-1023 */
    uint16_t segment = phase >> 8;   /* 0-3 */
    uint16_t offset = phase & 0xFF;  /* 0-255 */
    
    int16_t val;
    switch (segment) {
        case 0: val = offset; break;           /* 0 to 255 */
        case 1: val = 255 - offset; break;     /* 255 to 0 */
        case 2: val = -offset; break;          /* 0 to -255 */
        case 3: val = -(255 - offset); break;  /* -255 to 0 */
        default: val = 0; break;
    }
    return val;
}

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_camera_init(retro_camera_t *cam, uint16_t width, uint16_t height)
{
    /* Zero everything */
    uint8_t *ptr = (uint8_t *)cam;
    uint16_t i;
    for (i = 0; i < sizeof(retro_camera_t); i++) {
        ptr[i] = 0;
    }
    
    cam->width = width;
    cam->height = height;
    cam->mode = CAMERA_MODE_INSTANT;
    cam->smooth_speed = 8;  /* Default medium speed */
    cam->rng_state = 12345; /* Seed RNG */
    cam->initialized = 1;
    
    /* Default dead zone (center third of screen) */
    cam->deadzone.left = width / 3;
    cam->deadzone.right = width / 3;
    cam->deadzone.top = height / 3;
    cam->deadzone.bottom = height / 3;
    
    /* Default look-ahead */
    cam->lookahead.distance_x = width / 4;
    cam->lookahead.distance_y = height / 6;
    cam->lookahead.speed = 4;
}

void retro_camera_reset(retro_camera_t *cam)
{
    cam->x = 0;
    cam->y = 0;
    cam->target_cam_x = 0;
    cam->target_cam_y = 0;
    cam->lookahead_x = 0;
    cam->lookahead_y = 0;
    cam->auto_accum_x = 0;
    cam->auto_accum_y = 0;
    cam->shake.duration = 0;
    cam->shake_offset_x = 0;
    cam->shake_offset_y = 0;
    cam->shake_timer = 0;
    
    /* Reset sway */
    cam->sway_phase = 0;
    cam->sway_offset_x = 0;
    cam->sway_offset_y = 0;
    
    if (cam->target_x) cam->prev_target_x = *cam->target_x;
    if (cam->target_y) cam->prev_target_y = *cam->target_y;
}

/*============================================================================
 * TARGET TRACKING
 *============================================================================*/

void retro_camera_set_target(retro_camera_t *cam,
                             const int16_t *target_x,
                             const int16_t *target_y)
{
    cam->target_x = target_x;
    cam->target_y = target_y;
    
    /* Initialize previous position for look-ahead */
    if (target_x) cam->prev_target_x = *target_x;
    if (target_y) cam->prev_target_y = *target_y;
}

void retro_camera_set_offset(retro_camera_t *cam, int16_t offset_x, int16_t offset_y)
{
    cam->offset_x = offset_x;
    cam->offset_y = offset_y;
}

/*============================================================================
 * CAMERA MODE
 *============================================================================*/

void retro_camera_set_mode(retro_camera_t *cam, retro_camera_mode_t mode)
{
    cam->mode = mode;
}

void retro_camera_set_smooth_speed(retro_camera_t *cam, uint8_t speed)
{
    if (speed < 1) speed = 1;
    if (speed > 16) speed = 16;
    cam->smooth_speed = speed;
}

void retro_camera_set_deadzone(retro_camera_t *cam,
                               int16_t left, int16_t right,
                               int16_t top, int16_t bottom)
{
    cam->deadzone.left = left;
    cam->deadzone.right = right;
    cam->deadzone.top = top;
    cam->deadzone.bottom = bottom;
}

void retro_camera_set_lookahead(retro_camera_t *cam,
                                int16_t distance_x, int16_t distance_y,
                                uint8_t speed)
{
    cam->lookahead.distance_x = distance_x;
    cam->lookahead.distance_y = distance_y;
    cam->lookahead.speed = speed < 1 ? 1 : (speed > 16 ? 16 : speed);
}

void retro_camera_set_autoscroll(retro_camera_t *cam, int16_t vx, int16_t vy)
{
    cam->auto_vx = vx;
    cam->auto_vy = vy;
}

/*============================================================================
 * PLATFORMER MODE
 *============================================================================*/

void retro_camera_set_grounded(retro_camera_t *cam, uint8_t grounded)
{
    uint8_t was_grounded = cam->is_grounded;
    cam->is_grounded = grounded;
    
    /* When player lands, update the ground Y reference */
    if (grounded && !was_grounded && cam->target_y) {
        cam->ground_y = *cam->target_y;
    }
}

/*============================================================================
 * SHMUP MODE
 *============================================================================*/

void retro_camera_set_shmup(retro_camera_t *cam,
                            int16_t scroll_speed,
                            int16_t horizontal_slack,
                            int16_t vertical_slack,
                            uint8_t follow_speed,
                            uint8_t scroll_vertical)
{
    cam->shmup.scroll_speed = scroll_speed;
    cam->shmup.horizontal_slack = horizontal_slack;
    cam->shmup.vertical_slack = vertical_slack;
    cam->shmup.follow_speed = follow_speed < 1 ? 1 : (follow_speed > 16 ? 16 : follow_speed);
    cam->shmup.scroll_vertical = scroll_vertical;
    
    /* Initialize base position from current camera */
    cam->shmup_base_x = cam->target_cam_x + (cam->width >> 1);
    cam->shmup_base_y = cam->target_cam_y + (cam->height >> 1);
}

void retro_camera_get_shmup_scroll_fixed(const retro_camera_t *cam,
                                         int32_t *out_x_fp,
                                         int32_t *out_y_fp)
{
    int32_t x_fp = ((int32_t)cam->x) << 8;
    int32_t y_fp = ((int32_t)cam->y) << 8;

    if (cam->mode == CAMERA_MODE_SHMUP) {
        if (cam->shmup.scroll_vertical) {
            y_fp = ((int32_t)cam->shmup_base_y << 8)
                + (int32_t)cam->auto_accum_y
                - ((int32_t)(cam->height >> 1) << 8);
        } else {
            x_fp = ((int32_t)cam->shmup_base_x << 8)
                + (int32_t)cam->auto_accum_x
                - ((int32_t)(cam->width >> 1) << 8);
        }
    }

    if (out_x_fp) {
        *out_x_fp = x_fp;
    }
    if (out_y_fp) {
        *out_y_fp = y_fp;
    }
}

void retro_camera_calc_shmup_start(const retro_camera_t *cam,
                                   int16_t max_scroll_x,
                                   int16_t max_scroll_y,
                                   int16_t sprite_width,
                                   int16_t sprite_height,
                                   int16_t *out_camera_x,
                                   int16_t *out_camera_y,
                                   int16_t *out_player_x,
                                   int16_t *out_player_y)
{
    int16_t half_screen_w = cam->width >> 1;
    int16_t half_screen_h = cam->height >> 1;
    int16_t half_sprite_w = sprite_width >> 1;
    int16_t half_sprite_h = sprite_height >> 1;
    
    if (cam->shmup.scroll_vertical) {
        /*
         * VERTICAL SHMUP: Y auto-scrolls, X follows player
         * 
         * For horizontal centering:
         *   camera_x = max_scroll_x / 2  (center of scroll range)
         *   shmup_base_x = camera_x + screen_width/2 = world center
         *   Player sprite CENTER at screen center = screen_width/2
         *   Player left edge = screen_width/2 - sprite_width/2
         *
         * For vertical starting position:
         *   Start at bottom (max_scroll_y) for upward scroll
         *   Start at 0 for downward scroll
         *   Player near bottom of screen for upward scroll
         */
        *out_camera_x = max_scroll_x >> 1;
        *out_player_x = half_screen_w - half_sprite_w;
        
        /* Vertical: start at bottom for upward scroll, top for downward */
        if (cam->shmup.scroll_speed < 0) {
            /* Scrolling upward (negative speed) - start at bottom */
            *out_camera_y = max_scroll_y;
            *out_player_y = cam->height - sprite_height - 16;  /* Near bottom */
        } else {
            /* Scrolling downward (positive speed) - start at top */
            *out_camera_y = 0;
            *out_player_y = 16;  /* Near top */
        }
    } else {
        /*
         * HORIZONTAL SHMUP: X auto-scrolls, Y follows player
         *
         * For vertical centering:
         *   camera_y = max_scroll_y / 2  (center of scroll range)
         *   Player sprite CENTER at screen center
         *
         * For horizontal starting position:
         *   Start at 0 for rightward scroll
         *   Start at max_scroll_x for leftward scroll
         */
        *out_camera_y = max_scroll_y >> 1;
        *out_player_y = half_screen_h - half_sprite_h;
        
        /* Horizontal: start at left for rightward scroll, right for leftward */
        if (cam->shmup.scroll_speed > 0) {
            /* Scrolling rightward (positive speed) - start at left */
            *out_camera_x = 0;
            *out_player_x = 16;  /* Near left */
        } else {
            /* Scrolling leftward (negative speed) - start at right */
            *out_camera_x = max_scroll_x;
            *out_player_x = cam->width - sprite_width - 16;  /* Near right */
        }
    }
}

/*============================================================================
 * SWAY (Permanent Oscillation)
 *============================================================================*/

void retro_camera_set_sway(retro_camera_t *cam,
                           int16_t amplitude_x,
                           int16_t amplitude_y,
                           uint16_t period)
{
    cam->sway.amplitude_x = amplitude_x;
    cam->sway.amplitude_y = amplitude_y;
    cam->sway.period = period > 0 ? period : 256;
    cam->sway_phase = 0;
}

void retro_camera_clear_sway(retro_camera_t *cam)
{
    cam->sway.amplitude_x = 0;
    cam->sway.amplitude_y = 0;
    cam->sway_offset_x = 0;
    cam->sway_offset_y = 0;
}

/*
 * Update sway oscillation - called internally by retro_camera_update()
 * Uses triangle wave approximation for efficiency (no trig functions).
 */
static void update_sway(retro_camera_t *cam)
{
    int16_t phase_quarter;
    int16_t offset;
    
    if (cam->sway.amplitude_x == 0 && cam->sway.amplitude_y == 0) {
        return;
    }
    
    /* Advance phase */
    cam->sway_phase++;
    if (cam->sway_phase >= cam->sway.period) {
        cam->sway_phase = 0;
    }
    
    /* Calculate position in cycle (0 to period-1) */
    /* Triangle wave: rises first quarter, falls second quarter, etc. */
    phase_quarter = cam->sway.period >> 2;  /* 1/4 of period */
    
    if (phase_quarter > 0) {
        uint16_t phase = cam->sway_phase;
        uint16_t half = cam->sway.period >> 1;
        
        /* Horizontal sway */
        if (cam->sway.amplitude_x != 0) {
            if (phase < phase_quarter) {
                /* 0 to peak */
                offset = (int16_t)((int32_t)phase * cam->sway.amplitude_x / phase_quarter);
            } else if (phase < half) {
                /* peak to 0 */
                offset = (int16_t)((int32_t)(half - phase) * cam->sway.amplitude_x / phase_quarter);
            } else if (phase < half + phase_quarter) {
                /* 0 to -peak */
                offset = -(int16_t)((int32_t)(phase - half) * cam->sway.amplitude_x / phase_quarter);
            } else {
                /* -peak to 0 */
                offset = -(int16_t)((int32_t)(cam->sway.period - phase) * cam->sway.amplitude_x / phase_quarter);
            }
            cam->sway_offset_x = offset;
        }
        
        /* Vertical sway (same logic) */
        if (cam->sway.amplitude_y != 0) {
            if (phase < phase_quarter) {
                offset = (int16_t)((int32_t)phase * cam->sway.amplitude_y / phase_quarter);
            } else if (phase < half) {
                offset = (int16_t)((int32_t)(half - phase) * cam->sway.amplitude_y / phase_quarter);
            } else if (phase < half + phase_quarter) {
                offset = -(int16_t)((int32_t)(phase - half) * cam->sway.amplitude_y / phase_quarter);
            } else {
                offset = -(int16_t)((int32_t)(cam->sway.period - phase) * cam->sway.amplitude_y / phase_quarter);
            }
            cam->sway_offset_y = offset;
        }
    }
}

/*============================================================================
 * WORLD BOUNDS
 *============================================================================*/

void retro_camera_set_bounds(retro_camera_t *cam,
                             int16_t min_x, int16_t min_y,
                             int16_t max_x, int16_t max_y)
{
    cam->bounds_min_x = min_x;
    cam->bounds_min_y = min_y;
    cam->bounds_max_x = max_x;
    cam->bounds_max_y = max_y;
    cam->use_bounds = 1;
}

void retro_camera_clear_bounds(retro_camera_t *cam)
{
    cam->use_bounds = 0;
}

/*============================================================================
 * SCREEN SHAKE
 *============================================================================*/

void retro_camera_shake(retro_camera_t *cam,
                        int16_t intensity,
                        uint16_t duration,
                        retro_shake_type_t type)
{
    cam->shake.intensity = intensity;
    cam->shake.duration = duration;
    cam->shake.type = type;
    cam->shake.shake_x = 1;
    cam->shake.shake_y = 1;
    cam->shake.frequency = 64;  /* Default oscillation speed */
    cam->shake_timer = 0;
}

void retro_camera_shake_ex(retro_camera_t *cam,
                           int16_t intensity_x, int16_t intensity_y,
                           uint16_t duration,
                           retro_shake_type_t type)
{
    /* Use max of x/y as base intensity, track which axes are active */
    int16_t max_int = intensity_x > intensity_y ? intensity_x : intensity_y;
    cam->shake.intensity = max_int;
    cam->shake.duration = duration;
    cam->shake.type = type;
    cam->shake.shake_x = intensity_x > 0 ? 1 : 0;
    cam->shake.shake_y = intensity_y > 0 ? 1 : 0;
    cam->shake.frequency = 64;
    cam->shake_timer = 0;
}

void retro_camera_shake_stop(retro_camera_t *cam)
{
    cam->shake.duration = 0;
    cam->shake_offset_x = 0;
    cam->shake_offset_y = 0;
}

int retro_camera_is_shaking(const retro_camera_t *cam)
{
    return cam->shake.duration > 0;
}

/*============================================================================
 * MANUAL CONTROL
 *============================================================================*/

void retro_camera_set_position(retro_camera_t *cam, int16_t x, int16_t y)
{
    cam->target_cam_x = x;
    cam->target_cam_y = y;
    cam->x = x;
    cam->y = y;
    
    /* Update SHMUP base position so auto-scroll starts from here */
    cam->shmup_base_x = x + (cam->width >> 1);
    cam->shmup_base_y = y + (cam->height >> 1);
}

void retro_camera_move(retro_camera_t *cam, int16_t dx, int16_t dy)
{
    cam->target_cam_x += dx;
    cam->target_cam_y += dy;
}

void retro_camera_snap_to_target(retro_camera_t *cam)
{
    if (cam->target_x && cam->target_y) {
        int16_t target_world_x = *cam->target_x + cam->offset_x;
        int16_t target_world_y = *cam->target_y + cam->offset_y;
        
        /* Center target on screen */
        cam->x = target_world_x - (cam->width >> 1);
        cam->y = target_world_y - (cam->height >> 1);
        cam->target_cam_x = cam->x;
        cam->target_cam_y = cam->y;
        
        /* Clear look-ahead */
        cam->lookahead_x = 0;
        cam->lookahead_y = 0;
    }
}

/*============================================================================
 * UPDATE - SHAKE PROCESSING
 *============================================================================*/

static void update_shake(retro_camera_t *cam)
{
    int16_t intensity;
    
    if (cam->shake.duration == 0) {
        cam->shake_offset_x = 0;
        cam->shake_offset_y = 0;
        return;
    }
    
    intensity = cam->shake.intensity;
    
    /* Apply decay if type is DECAY */
    if (cam->shake.type == SHAKE_TYPE_DECAY) {
        /* Linear decay based on remaining duration */
        /* intensity = base_intensity * remaining / total */
        /* We don't store total, so just decay by reducing intensity */
        intensity = (intensity * cam->shake.duration) / (cam->shake.duration + 16);
    }
    
    switch (cam->shake.type) {
        case SHAKE_TYPE_RANDOM:
            cam->shake_offset_x = cam->shake.shake_x ? 
                camera_rand_range(cam, intensity) : 0;
            cam->shake_offset_y = cam->shake.shake_y ? 
                camera_rand_range(cam, intensity) : 0;
            break;
            
        case SHAKE_TYPE_SINE:
        case SHAKE_TYPE_DECAY:
            /* Sinusoidal shake */
            {
                int16_t sine_val = fast_sine(cam->shake_timer);
                cam->shake_offset_x = cam->shake.shake_x ? 
                    (intensity * sine_val) >> 8 : 0;
                cam->shake_offset_y = cam->shake.shake_y ? 
                    (intensity * sine_val) >> 8 : 0;
                cam->shake_timer += cam->shake.frequency;
            }
            break;
    }
    
    cam->shake.duration--;
}

/*============================================================================
 * UPDATE - MAIN
 *============================================================================*/

void retro_camera_update(retro_camera_t *cam)
{
    int16_t desired_x, desired_y;
    int16_t target_world_x = 0, target_world_y = 0;
    
    /* Get target position if set */
    if (cam->target_x && cam->target_y) {
        target_world_x = *cam->target_x + cam->offset_x;
        target_world_y = *cam->target_y + cam->offset_y;
    }
    
    switch (cam->mode) {
        case CAMERA_MODE_MANUAL:
            /* Use target_cam directly, no tracking */
            desired_x = cam->target_cam_x;
            desired_y = cam->target_cam_y;
            break;
            
        case CAMERA_MODE_INSTANT:
            if (cam->target_x && cam->target_y) {
                /* Center target on screen */
                desired_x = target_world_x - (cam->width >> 1);
                desired_y = target_world_y - (cam->height >> 1);
            } else {
                desired_x = cam->target_cam_x;
                desired_y = cam->target_cam_y;
            }
            break;
            
        case CAMERA_MODE_SMOOTH:
            if (cam->target_x && cam->target_y) {
                /* Target position = center target on screen */
                int16_t goal_x = target_world_x - (cam->width >> 1);
                int16_t goal_y = target_world_y - (cam->height >> 1);
                
                /* Lerp toward goal */
                desired_x = lerp_i16(cam->target_cam_x, goal_x, cam->smooth_speed);
                desired_y = lerp_i16(cam->target_cam_y, goal_y, cam->smooth_speed);
            } else {
                desired_x = cam->target_cam_x;
                desired_y = cam->target_cam_y;
            }
            break;
            
        case CAMERA_MODE_DEADZONE:
            if (cam->target_x && cam->target_y) {
                /* Calculate target's screen position relative to current camera */
                int16_t screen_x = target_world_x - cam->target_cam_x;
                int16_t screen_y = target_world_y - cam->target_cam_y;
                
                /* Check if target is outside dead zone */
                int16_t dz_left = cam->deadzone.left;
                int16_t dz_right = cam->width - cam->deadzone.right;
                int16_t dz_top = cam->deadzone.top;
                int16_t dz_bottom = cam->height - cam->deadzone.bottom;
                
                desired_x = cam->target_cam_x;
                desired_y = cam->target_cam_y;
                
                /* Push camera to keep target in dead zone */
                if (screen_x < dz_left) {
                    desired_x = target_world_x - dz_left;
                } else if (screen_x > dz_right) {
                    desired_x = target_world_x - dz_right;
                }
                
                if (screen_y < dz_top) {
                    desired_y = target_world_y - dz_top;
                } else if (screen_y > dz_bottom) {
                    desired_y = target_world_y - dz_bottom;
                }
                
                /* Apply smooth interpolation */
                desired_x = lerp_i16(cam->target_cam_x, desired_x, cam->smooth_speed);
                desired_y = lerp_i16(cam->target_cam_y, desired_y, cam->smooth_speed);
            } else {
                desired_x = cam->target_cam_x;
                desired_y = cam->target_cam_y;
            }
            break;
            
        case CAMERA_MODE_LOOKAHEAD:
            if (cam->target_x && cam->target_y) {
                /* Detect movement direction */
                int16_t dx = *cam->target_x - cam->prev_target_x;
                int16_t dy = *cam->target_y - cam->prev_target_y;
                int16_t goal_x, goal_y;
                
                /* Calculate desired look-ahead based on movement */
                int16_t desired_la_x = 0, desired_la_y = 0;
                
                if (dx != 0) {
                    desired_la_x = sign_i16(dx) * cam->lookahead.distance_x;
                }
                if (dy != 0) {
                    desired_la_y = sign_i16(dy) * cam->lookahead.distance_y;
                }
                
                /* Smoothly interpolate look-ahead */
                cam->lookahead_x = lerp_i16(cam->lookahead_x, desired_la_x, 
                                            cam->lookahead.speed);
                cam->lookahead_y = lerp_i16(cam->lookahead_y, desired_la_y,
                                            cam->lookahead.speed);
                
                /* Center target + look-ahead */
                goal_x = target_world_x - (cam->width >> 1) + cam->lookahead_x;
                goal_y = target_world_y - (cam->height >> 1) + cam->lookahead_y;
                
                /* Smooth follow to goal */
                desired_x = lerp_i16(cam->target_cam_x, goal_x, cam->smooth_speed);
                desired_y = lerp_i16(cam->target_cam_y, goal_y, cam->smooth_speed);
                
                /* Update previous target position */
                cam->prev_target_x = *cam->target_x;
                cam->prev_target_y = *cam->target_y;
            } else {
                desired_x = cam->target_cam_x;
                desired_y = cam->target_cam_y;
            }
            break;
            
        case CAMERA_MODE_AUTOSCROLL:
            /* Add velocity (8.8 fixed point) */
            cam->auto_accum_x += cam->auto_vx;
            cam->auto_accum_y += cam->auto_vy;
            
            /* Extract integer part and update position (handles negatives) */
            {
                int16_t dx = fixed88_to_int(cam->auto_accum_x);
                int16_t dy = fixed88_to_int(cam->auto_accum_y);
                
                desired_x = cam->target_cam_x + dx;
                desired_y = cam->target_cam_y + dy;
                
                /* Keep only fractional part in accumulator */
                cam->auto_accum_x -= dx << 8;
                cam->auto_accum_y -= dy << 8;
            }
            
            /* Update base position for next frame */
            cam->target_cam_x = desired_x;
            cam->target_cam_y = desired_y;
            break;
            
        case CAMERA_MODE_PLATFORMER:
            /* Smooth X follow, Y only updates when grounded */
            if (cam->target_x && cam->target_y) {
                int16_t goal_x = target_world_x - (cam->width >> 1);
                int16_t goal_y;
                
                /* X: always smooth follow */
                desired_x = lerp_i16(cam->target_cam_x, goal_x, cam->smooth_speed);
                
                /* Y: only follow when grounded, otherwise use last ground position */
                if (cam->is_grounded) {
                    goal_y = target_world_y - (cam->height >> 1);
                    cam->ground_y = *cam->target_y;  /* Remember ground position */
                } else {
                    /* Use stored ground position */
                    goal_y = cam->ground_y + cam->offset_y - (cam->height >> 1);
                }
                desired_y = lerp_i16(cam->target_cam_y, goal_y, cam->smooth_speed);
            } else {
                desired_x = cam->target_cam_x;
                desired_y = cam->target_cam_y;
            }
            break;
            
        case CAMERA_MODE_SHMUP:
            /* Primary axis: auto-scroll. Secondary axis: constrained follow */
            if (cam->shmup.scroll_vertical) {
                /* Vertical shmup: Y auto-scrolls, X follows within slack */
                int16_t center_x;
                int16_t target_offset_x;
                int16_t clamped_offset_x;
                int16_t dy;
                
                /* Y: auto-scroll (handles negative speed for upward scroll) */
                cam->auto_accum_y += cam->shmup.scroll_speed;
                dy = fixed88_to_int(cam->auto_accum_y);
                cam->shmup_base_y += dy;
                cam->auto_accum_y -= dy << 8;  /* Keep fractional part */
                desired_y = cam->shmup_base_y - (cam->height >> 1);
                
                /* X: follow target within horizontal_slack of center */
                if (cam->target_x) {
                    center_x = cam->shmup_base_x;
                    target_offset_x = *cam->target_x + cam->offset_x - center_x;
                    
                    /* Clamp to slack range */
                    clamped_offset_x = clamp_i16(target_offset_x,
                        -cam->shmup.horizontal_slack, 
                        cam->shmup.horizontal_slack);
                    
                    /* Smooth follow to clamped position */
                    desired_x = lerp_i16(cam->target_cam_x,
                        center_x + clamped_offset_x - (cam->width >> 1),
                        cam->shmup.follow_speed);
                } else {
                    desired_x = cam->shmup_base_x - (cam->width >> 1);
                }
            } else {
                /* Horizontal shmup: X auto-scrolls, Y follows within slack */
                int16_t center_y;
                int16_t target_offset_y;
                int16_t clamped_offset_y;
                int16_t dx;
                
                /* X: auto-scroll (handles negative speed for leftward scroll) */
                cam->auto_accum_x += cam->shmup.scroll_speed;
                dx = fixed88_to_int(cam->auto_accum_x);
                cam->shmup_base_x += dx;
                cam->auto_accum_x -= dx << 8;  /* Keep fractional part */
                desired_x = cam->shmup_base_x - (cam->width >> 1);
                
                /* Y: follow target within vertical_slack of center */
                if (cam->target_y) {
                    center_y = cam->shmup_base_y;
                    target_offset_y = *cam->target_y + cam->offset_y - center_y;
                    
                    /* Clamp to slack range */
                    clamped_offset_y = clamp_i16(target_offset_y,
                        -cam->shmup.vertical_slack,
                        cam->shmup.vertical_slack);
                    
                    /* Smooth follow to clamped position */
                    desired_y = lerp_i16(cam->target_cam_y,
                        center_y + clamped_offset_y - (cam->height >> 1),
                        cam->shmup.follow_speed);
                } else {
                    desired_y = cam->shmup_base_y - (cam->height >> 1);
                }
            }
            break;
            
        default:
            desired_x = cam->target_cam_x;
            desired_y = cam->target_cam_y;
            break;
    }
    
    /* Store pre-shake position */
    cam->target_cam_x = desired_x;
    cam->target_cam_y = desired_y;
    
    /* Apply bounds clamping */
    if (cam->use_bounds) {
        int16_t max_x = cam->bounds_max_x - cam->width;
        int16_t max_y = cam->bounds_max_y - cam->height;
        
        if (max_x < cam->bounds_min_x) max_x = cam->bounds_min_x;
        if (max_y < cam->bounds_min_y) max_y = cam->bounds_min_y;
        
        desired_x = clamp_i16(desired_x, cam->bounds_min_x, max_x);
        desired_y = clamp_i16(desired_y, cam->bounds_min_y, max_y);
        
        /* Update target_cam to clamped values */
        cam->target_cam_x = desired_x;
        cam->target_cam_y = desired_y;
    }
    
    /* Process sway (permanent oscillation) */
    update_sway(cam);
    
    /* Process screen shake (temporary effect) */
    update_shake(cam);
    
    /* Final position = desired + sway + shake */
    cam->x = desired_x + cam->sway_offset_x + cam->shake_offset_x;
    cam->y = desired_y + cam->sway_offset_y + cam->shake_offset_y;
}

/*============================================================================
 * UTILITIES
 *============================================================================*/

void retro_camera_world_to_screen(const retro_camera_t *cam,
                                  int16_t world_x, int16_t world_y,
                                  int16_t *screen_x, int16_t *screen_y)
{
    *screen_x = world_x - cam->x;
    *screen_y = world_y - cam->y;
}

int retro_camera_rect_visible(const retro_camera_t *cam,
                              int16_t x, int16_t y,
                              uint16_t width, uint16_t height)
{
    /* AABB intersection test */
    if (x + (int16_t)width <= cam->x) return 0;
    if (x >= cam->x + (int16_t)cam->width) return 0;
    if (y + (int16_t)height <= cam->y) return 0;
    if (y >= cam->y + (int16_t)cam->height) return 0;
    return 1;
}

void retro_camera_get_center(const retro_camera_t *cam,
                             int16_t *center_x, int16_t *center_y)
{
    *center_x = cam->x + (cam->width >> 1);
    *center_y = cam->y + (cam->height >> 1);
}
