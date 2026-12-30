/*
 * world.h - Fixed-memory world graph for room-based games
 *
 * A world binds mutable level instances to immutable entrance and exit data.
 * Persistent flags live in caller-owned storage so games can serialize them
 * without copying pointers or renderer state.
 */

#ifndef RETRO_WORLD_H
#define RETRO_WORLD_H

#include <stdint.h>
#include "retro/level.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RETRO_WORLD_NO_LEVEL     0xFFu
#define RETRO_WORLD_NO_ROOM      0xFFu
#define RETRO_WORLD_NO_ENTRANCE  0xFFu
#define RETRO_WORLD_FLAG_NONE    0xFFFFu

typedef enum {
    RETRO_FACING_SOUTH = 0,
    RETRO_FACING_WEST,
    RETRO_FACING_EAST,
    RETRO_FACING_NORTH
} retro_world_facing_t;

typedef struct {
    uint8_t id;
    uint8_t room_id;
    int16_t x;
    int16_t y;
    uint8_t facing;
} retro_world_entrance_t;

typedef struct {
    uint8_t id;
    uint8_t room_id;
    int16_t x;
    int16_t y;
    int16_t width;
    int16_t height;
    uint8_t target_level_id;
    uint8_t target_room_id;
    uint8_t target_entrance_id;
    uint16_t required_flag;
} retro_world_exit_t;

typedef struct {
    uint8_t id;
    retro_level_t *level;
    const retro_world_entrance_t *entrances;
    uint8_t entrance_count;
    const retro_world_exit_t *exits;
    uint8_t exit_count;
} retro_world_level_t;

typedef struct {
    const retro_world_level_t *levels;
    uint8_t level_count;
    uint8_t current_level_index;
    uint8_t current_room_id;
    uint8_t current_entrance_id;
    uint8_t transitioning;
    uint8_t *flags;
    uint16_t flag_count;
} retro_world_t;

/* Initializes and clears the caller-owned persistent flag bitset. */
int retro_world_init(retro_world_t *world,
                     const retro_world_level_t *levels,
                     uint8_t level_count,
                     uint8_t *flags,
                     uint16_t flag_count);

const retro_world_level_t *retro_world_find_level(
    const retro_world_t *world, uint8_t level_id);

const retro_world_entrance_t *retro_world_find_entrance(
    const retro_world_t *world,
    uint8_t level_id,
    uint8_t room_id,
    uint8_t entrance_id);

const retro_world_exit_t *retro_world_find_exit_at(
    const retro_world_t *world,
    int16_t x, int16_t y,
    int16_t width, int16_t height);

int retro_world_exit_is_enabled(const retro_world_t *world,
                                const retro_world_exit_t *exit_def);

/*
 * Enters a validated destination. During level room callbacks the world
 * exposes the destination IDs and reports transitioning. If loading fails,
 * the previous destination is re-entered when possible.
 */
int retro_world_enter(retro_world_t *world,
                      uint8_t level_id,
                      uint8_t room_id,
                      uint8_t entrance_id);

int retro_world_follow_exit(retro_world_t *world,
                            const retro_world_exit_t *exit_def);

const retro_world_level_t *retro_world_get_current_level(
    const retro_world_t *world);

const retro_level_room_t *retro_world_get_current_room(
    const retro_world_t *world);

const retro_world_entrance_t *retro_world_get_current_entrance(
    const retro_world_t *world);

uint8_t retro_world_get_current_level_id(const retro_world_t *world);
uint8_t retro_world_get_current_room_id(const retro_world_t *world);
int retro_world_is_transitioning(const retro_world_t *world);

int retro_world_get_flag(const retro_world_t *world, uint16_t flag_id);
int retro_world_set_flag(retro_world_t *world,
                         uint16_t flag_id,
                         uint8_t value);
void retro_world_clear_flags(retro_world_t *world);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_WORLD_H */
