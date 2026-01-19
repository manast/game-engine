/*
 * path.c - Keyframe-based path system implementation
 */

#include "retro/path.h"

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_path_init(retro_path_t *path,
                     const retro_path_keyframe_t *keyframes,
                     uint8_t count,
                     retro_path_mode_t mode)
{
    path->keyframes = keyframes;
    path->keyframe_count = count;
    path->mode = mode;
    path->direction = 1;
    retro_path_reset(path);
}

void retro_path_reset(retro_path_t *path)
{
    path->current_keyframe = 1;  /* Start heading toward keyframe 1 */
    path->current_time = 0;
    path->state = RETRO_PATH_PLAYING;
    path->direction = 1;
    
    /* Set initial position to first keyframe */
    if (path->keyframes && path->keyframe_count > 0) {
        path->current_x = path->keyframes[0].x;
        path->current_y = path->keyframes[0].y;
    }
}

/*============================================================================
 * INTERPOLATION
 *============================================================================*/

/* Linear interpolation between two values */
static int16_t lerp(int16_t a, int16_t b, uint16_t t, uint16_t duration)
{
    int32_t delta;
    
    if (duration == 0) return b;
    
    delta = (int32_t)(b - a) * t / duration;
    return a + (int16_t)delta;
}

/*============================================================================
 * UPDATE
 *============================================================================*/

void retro_path_update(retro_path_t *path)
{
    const retro_path_keyframe_t *from;
    const retro_path_keyframe_t *to;
    uint16_t segment_start, segment_end, segment_duration;
    uint16_t local_time;
    uint16_t total_time;
    
    if (path->state != RETRO_PATH_PLAYING) return;
    if (path->keyframe_count < 2) return;
    
    total_time = path->keyframes[path->keyframe_count - 1].time;
    
    /* Advance time based on direction */
    if (path->direction > 0) {
        path->current_time++;
        
        /* Check if reached end going forward */
        if (path->current_time >= total_time) {
            switch (path->mode) {
                case RETRO_PATH_ONCE:
                    path->current_time = total_time;
                    path->state = RETRO_PATH_FINISHED;
                    path->current_x = path->keyframes[path->keyframe_count - 1].x;
                    path->current_y = path->keyframes[path->keyframe_count - 1].y;
                    return;
                    
                case RETRO_PATH_LOOP:
                    path->current_time = 0;
                    path->current_keyframe = 1;
                    break;
                    
                case RETRO_PATH_PINGPONG:
                    path->direction = -1;
                    path->current_time = total_time;
                    break;
            }
        }
    } else {
        /* Going backwards */
        if (path->current_time > 0) {
            path->current_time--;
        }
        
        /* Check if reached start going backward */
        if (path->current_time == 0) {
            if (path->mode == RETRO_PATH_PINGPONG) {
                path->direction = 1;
                path->current_keyframe = 1;
            }
        }
    }
    
    /* Find the current segment based on time */
    path->current_keyframe = 1;
    while (path->current_keyframe < path->keyframe_count - 1 &&
           path->keyframes[path->current_keyframe].time <= path->current_time) {
        path->current_keyframe++;
    }
    
    /* Get segment keyframes */
    from = &path->keyframes[path->current_keyframe - 1];
    to = &path->keyframes[path->current_keyframe];
    
    segment_start = from->time;
    segment_end = to->time;
    segment_duration = segment_end - segment_start;
    
    /* Calculate local time within segment */
    if (path->current_time <= segment_start) {
        local_time = 0;
    } else if (path->current_time >= segment_end) {
        local_time = segment_duration;
    } else {
        local_time = path->current_time - segment_start;
    }
    
    /* Interpolate position */
    path->current_x = lerp(from->x, to->x, local_time, segment_duration);
    path->current_y = lerp(from->y, to->y, local_time, segment_duration);
}

/*============================================================================
 * QUERIES
 *============================================================================*/

void retro_path_get_position(const retro_path_t *path, int16_t *x, int16_t *y)
{
    if (x) *x = path->current_x;
    if (y) *y = path->current_y;
}

uint8_t retro_path_is_finished(const retro_path_t *path)
{
    return path->state == RETRO_PATH_FINISHED;
}

/*============================================================================
 * CONTROL
 *============================================================================*/

void retro_path_pause(retro_path_t *path)
{
    if (path->state == RETRO_PATH_PLAYING) {
        path->state = RETRO_PATH_PAUSED;
    }
}

void retro_path_resume(retro_path_t *path)
{
    if (path->state == RETRO_PATH_PAUSED) {
        path->state = RETRO_PATH_PLAYING;
    }
}

void retro_path_set_time(retro_path_t *path, uint16_t time)
{
    uint8_t i;
    
    path->current_time = time;
    
    /* Find the correct keyframe segment for this time */
    path->current_keyframe = 1;
    for (i = 1; i < path->keyframe_count; i++) {
        if (path->keyframes[i].time > time) {
            path->current_keyframe = i;
            break;
        }
    }
    
    /* Update position immediately */
    if (path->state != RETRO_PATH_PAUSED) {
        path->state = RETRO_PATH_PLAYING;
    }
}
