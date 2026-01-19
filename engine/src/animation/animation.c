/*
 * animation.c - Sprite Animation System Implementation
 */

#include "retro/animation.h"
#include <string.h>

/*============================================================================
 * Animation Definition Helpers
 *============================================================================*/

void retro_anim_def_init(retro_anim_def_t *def,
                         const uint16_t *frames,
                         uint8_t frame_count,
                         uint8_t ticks_per_frame,
                         retro_anim_mode_t mode)
{
    uint8_t i;
    
    if (!def || !frames || frame_count == 0) {
        return;
    }
    
    /* Clamp to max frames */
    if (frame_count > RETRO_ANIM_MAX_FRAMES) {
        frame_count = RETRO_ANIM_MAX_FRAMES;
    }
    
    /* Copy frame indices */
    for (i = 0; i < frame_count; i++) {
        def->frames[i] = frames[i];
    }
    
    def->frame_count = frame_count;
    def->ticks_per_frame = ticks_per_frame;
    def->mode = mode;
    def->frame_ticks = (const uint8_t *)0;  /* No per-frame timing */
    def->mirror_flags = 0;  /* No mirroring by default */
}

void retro_anim_def_init_variable(retro_anim_def_t *def,
                                  const uint16_t *frames,
                                  const uint8_t *frame_ticks,
                                  uint8_t frame_count,
                                  retro_anim_mode_t mode)
{
    uint8_t i;
    
    if (!def || !frames || !frame_ticks || frame_count == 0) {
        return;
    }
    
    /* Clamp to max frames */
    if (frame_count > RETRO_ANIM_MAX_FRAMES) {
        frame_count = RETRO_ANIM_MAX_FRAMES;
    }
    
    /* Copy frame indices */
    for (i = 0; i < frame_count; i++) {
        def->frames[i] = frames[i];
    }
    
    def->frame_count = frame_count;
    def->ticks_per_frame = frame_ticks[0];  /* Default to first frame's timing */
    def->mode = mode;
    def->frame_ticks = frame_ticks;
    def->mirror_flags = 0;  /* No mirroring by default */
}

/*============================================================================
 * Animation Player Implementation
 *============================================================================*/

void retro_anim_player_init(retro_anim_player_t *player,
                            const retro_anim_def_t *def)
{
    if (!player) {
        return;
    }
    
    player->def = def;
    player->current_frame = 0;
    player->tick_counter = 0;
    player->direction = 1;
    player->playing = 0;
    player->finished = 0;
    player->frame_changed = 0;
    player->speed = 1;
    
    /* Initialize tick counter from definition */
    if (def) {
        if (def->frame_ticks) {
            player->tick_counter = def->frame_ticks[0];
        } else {
            player->tick_counter = def->ticks_per_frame;
        }
    }
}

void retro_anim_player_set(retro_anim_player_t *player,
                           const retro_anim_def_t *def)
{
    if (!player) {
        return;
    }
    
    /* Only reset if definition changed */
    if (player->def != def) {
        player->def = def;
        player->current_frame = 0;
        player->direction = 1;
        player->finished = 0;
        player->frame_changed = 1;
        
        /* Initialize tick counter from new definition */
        if (def) {
            if (def->frame_ticks) {
                player->tick_counter = def->frame_ticks[0];
            } else {
                player->tick_counter = def->ticks_per_frame;
            }
        } else {
            player->tick_counter = 0;
        }
    }
}

void retro_anim_player_play(retro_anim_player_t *player)
{
    if (!player || !player->def) {
        return;
    }
    
    player->playing = 1;
    player->finished = 0;
    player->current_frame = 0;
    player->direction = 1;
    player->frame_changed = 1;
    
    /* Reset tick counter */
    if (player->def->frame_ticks) {
        player->tick_counter = player->def->frame_ticks[0];
    } else {
        player->tick_counter = player->def->ticks_per_frame;
    }
}

void retro_anim_player_play_from(retro_anim_player_t *player, uint8_t frame)
{
    if (!player || !player->def) {
        return;
    }
    
    /* Clamp frame to valid range */
    if (frame >= player->def->frame_count) {
        frame = player->def->frame_count - 1;
    }
    
    player->playing = 1;
    player->finished = 0;
    player->current_frame = frame;
    player->direction = 1;
    player->frame_changed = 1;
    
    /* Reset tick counter for current frame */
    if (player->def->frame_ticks) {
        player->tick_counter = player->def->frame_ticks[frame];
    } else {
        player->tick_counter = player->def->ticks_per_frame;
    }
}

void retro_anim_player_stop(retro_anim_player_t *player)
{
    if (!player) {
        return;
    }
    
    player->playing = 0;
}

void retro_anim_player_reset(retro_anim_player_t *player)
{
    if (!player) {
        return;
    }
    
    player->current_frame = 0;
    player->direction = 1;
    player->finished = 0;
    player->frame_changed = 1;
    
    if (player->def) {
        if (player->def->frame_ticks) {
            player->tick_counter = player->def->frame_ticks[0];
        } else {
            player->tick_counter = player->def->ticks_per_frame;
        }
    }
}

void retro_anim_player_update(retro_anim_player_t *player)
{
    uint8_t next_frame;
    uint8_t ticks_to_sub;
    
    if (!player || !player->def) {
        return;
    }
    
    /* Clear frame changed flag */
    player->frame_changed = 0;
    
    /* Not playing or already finished? */
    if (!player->playing || player->finished) {
        return;
    }
    
    /* Speed 0 = paused */
    if (player->speed == 0) {
        return;
    }
    
    /* Subtract ticks based on speed */
    ticks_to_sub = player->speed;
    
    /* Check if we've reached end of frame duration */
    if (player->tick_counter <= ticks_to_sub) {
        /* Advance to next frame */
        
        switch (player->def->mode) {
            case ANIM_MODE_LOOP:
                /* Loop: wrap around */
                next_frame = player->current_frame + 1;
                if (next_frame >= player->def->frame_count) {
                    next_frame = 0;
                }
                /* Only set frame_changed if frame actually changed */
                if (next_frame != player->current_frame) {
                    player->frame_changed = 1;
                }
                player->current_frame = next_frame;
                break;
                
            case ANIM_MODE_ONCE:
                /* Once: stop at last frame */
                next_frame = player->current_frame + 1;
                if (next_frame >= player->def->frame_count) {
                    /* Stay on last frame, mark finished */
                    player->finished = 1;
                    player->playing = 0;
                } else {
                    player->frame_changed = 1;
                    player->current_frame = next_frame;
                }
                break;
                
            case ANIM_MODE_PINGPONG:
                /* Ping-pong: bounce at ends */
                if (player->direction > 0) {
                    /* Moving forward */
                    next_frame = player->current_frame + 1;
                    if (next_frame >= player->def->frame_count) {
                        /* Bounce back */
                        player->direction = -1;
                        next_frame = player->def->frame_count - 2;
                        if (player->def->frame_count <= 1) {
                            next_frame = 0;
                        }
                    }
                } else {
                    /* Moving backward */
                    if (player->current_frame == 0) {
                        /* Bounce forward */
                        player->direction = 1;
                        next_frame = 1;
                        if (player->def->frame_count <= 1) {
                            next_frame = 0;
                        }
                    } else {
                        next_frame = player->current_frame - 1;
                    }
                }
                if (next_frame != player->current_frame) {
                    player->frame_changed = 1;
                }
                player->current_frame = next_frame;
                break;
                
            case ANIM_MODE_REVERSE:
                /* Reverse loop */
                if (player->current_frame == 0) {
                    next_frame = player->def->frame_count - 1;
                } else {
                    next_frame = player->current_frame - 1;
                }
                if (next_frame != player->current_frame) {
                    player->frame_changed = 1;
                }
                player->current_frame = next_frame;
                break;
                break;
        }
        
        /* Reset tick counter for new frame */
        if (player->def->frame_ticks) {
            player->tick_counter = player->def->frame_ticks[player->current_frame];
        } else {
            player->tick_counter = player->def->ticks_per_frame;
        }
    } else {
        /* Count down */
        player->tick_counter -= ticks_to_sub;
    }
}

void retro_anim_player_set_speed(retro_anim_player_t *player, uint8_t speed)
{
    if (!player) {
        return;
    }
    
    player->speed = speed;
}

/*============================================================================
 * Query Functions
 *============================================================================*/

uint16_t retro_anim_player_get_frame(const retro_anim_player_t *player)
{
    if (!player || !player->def) {
        return 0;
    }
    
    return player->def->frames[player->current_frame];
}

int retro_anim_player_frame_changed(const retro_anim_player_t *player)
{
    if (!player) {
        return 0;
    }
    
    return player->frame_changed ? 1 : 0;
}

int retro_anim_player_is_playing(const retro_anim_player_t *player)
{
    if (!player) {
        return 0;
    }
    
    return player->playing ? 1 : 0;
}

int retro_anim_player_is_finished(const retro_anim_player_t *player)
{
    if (!player) {
        return 0;
    }
    
    return player->finished ? 1 : 0;
}

int retro_anim_player_is_mirrored(const retro_anim_player_t *player)
{
    if (!player || !player->def) {
        return 0;
    }
    
    /* Check if current frame's bit is set in mirror_flags */
    return (player->def->mirror_flags & (1u << player->current_frame)) ? 1 : 0;
}

uint8_t retro_anim_player_get_frame_index(const retro_anim_player_t *player)
{
    if (!player) {
        return 0;
    }
    
    return player->current_frame;
}

uint8_t retro_anim_player_get_frame_count(const retro_anim_player_t *player)
{
    if (!player || !player->def) {
        return 0;
    }
    
    return player->def->frame_count;
}
