/*
 * modex_tile_animation.c - VRAM-resident tile animation scheduler
 */

#include "retro/modex_tilemap.h"

int16_t retro_modex_tilemap_add_tile_animation_strided(
    retro_modex_tilemap_t *tm,
    uint8_t tile_index,
    uint16_t strip_base,
    uint8_t frame_count,
    uint16_t frame_stride,
    uint8_t ticks_per_frame,
    uint8_t initial_frame,
    int8_t frame_step)
{
    uint8_t slot;
    uint16_t dirty_bit;
    uint32_t last_frame_end;
    retro_modex_tile_animation_t *animation;

    last_frame_end = (uint32_t)strip_base +
        (uint32_t)(frame_count - 1) * frame_stride +
        (uint32_t)(tm->tile_size - 1) * tm->screen_stride +
        (uint16_t)((tm->tile_size + 3) >> 2);

    if (frame_count < 2 || frame_stride == 0 || tm->tile_size == 0 ||
        tm->screen_stride == 0 || last_frame_end > 0x10000UL ||
        tm->tile_animation_count >= RETRO_MODEX_MAX_TILE_ANIMATIONS ||
        tm->tile_animation_lookup[tile_index] != 0) {
        return -1;
    }

    slot = tm->tile_animation_count++;
    animation = &tm->tile_animations[slot];
    animation->strip_base = strip_base;
    animation->frame_stride = frame_stride;
    animation->tile_index = tile_index;
    animation->frame_count = frame_count;
    animation->current_frame = initial_frame % frame_count;
    animation->ticks_per_frame = ticks_per_frame ? ticks_per_frame : 1;
    animation->tick = 0;
    animation->frame_step = (frame_step < 0) ? -1 : 1;
    tm->tile_animation_lookup[tile_index] = slot + 1;

    dirty_bit = (uint16_t)1 << slot;
    tm->animation_dirty_page[0] |= dirty_bit;
    tm->animation_dirty_page[1] |= dirty_bit;
    tm->animation_generation++;

    return slot;
}

int16_t retro_modex_tilemap_add_tile_animation(
    retro_modex_tilemap_t *tm,
    uint8_t tile_index,
    uint16_t strip_base,
    uint8_t frame_count,
    uint8_t ticks_per_frame,
    uint8_t initial_frame,
    int8_t frame_step)
{
    if (frame_count > tm->tile_size) {
        return -1;
    }

    return retro_modex_tilemap_add_tile_animation_strided(
        tm, tile_index, strip_base, frame_count, tm->screen_stride,
        ticks_per_frame, initial_frame, frame_step);
}

uint16_t retro_modex_tilemap_get_tile_animation_source(
    const retro_modex_tilemap_t *tm,
    uint8_t tile_index)
{
    uint8_t lookup = tm->tile_animation_lookup[tile_index];
    const retro_modex_tile_animation_t *animation;

    if (lookup == 0 || lookup > tm->tile_animation_count) {
        return RETRO_MODEX_TILE_SOURCE_INVALID;
    }

    animation = &tm->tile_animations[lookup - 1];
    return animation->strip_base +
        (uint16_t)animation->current_frame * animation->frame_stride;
}

void retro_modex_tilemap_update_animations(retro_modex_tilemap_t *tm)
{
    uint8_t slot;
    uint16_t changed = 0;

    for (slot = 0; slot < tm->tile_animation_count; slot++) {
        retro_modex_tile_animation_t *animation =
            &tm->tile_animations[slot];

        animation->tick++;
        if (animation->tick < animation->ticks_per_frame) {
            continue;
        }
        animation->tick = 0;

        if (animation->frame_step < 0) {
            if (animation->current_frame == 0) {
                animation->current_frame = animation->frame_count - 1;
            } else {
                animation->current_frame--;
            }
        } else {
            animation->current_frame++;
            if (animation->current_frame >= animation->frame_count) {
                animation->current_frame = 0;
            }
        }
        changed |= (uint16_t)1 << slot;
    }

    if (changed != 0) {
        tm->animation_generation++;
        tm->animation_dirty_page[0] |= changed;
        tm->animation_dirty_page[1] |= changed;
    }
}
