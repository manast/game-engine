/* Fixed-memory world graph for room-based games. */

#include "retro/world.h"
#include <string.h>

static uint8_t level_index_for(const retro_world_t *world, uint8_t level_id)
{
    uint8_t i;

    if (!world || !world->levels) return RETRO_WORLD_NO_LEVEL;
    for (i = 0; i < world->level_count; i++) {
        if (world->levels[i].id == level_id) return i;
    }
    return RETRO_WORLD_NO_LEVEL;
}

const retro_world_level_t *retro_world_find_level(
    const retro_world_t *world, uint8_t level_id)
{
    uint8_t index = level_index_for(world, level_id);

    if (index == RETRO_WORLD_NO_LEVEL)
        return (const retro_world_level_t *)0;
    return &world->levels[index];
}

const retro_world_entrance_t *retro_world_find_entrance(
    const retro_world_t *world,
    uint8_t level_id,
    uint8_t room_id,
    uint8_t entrance_id)
{
    const retro_world_level_t *world_level;
    uint8_t i;

    if (entrance_id == RETRO_WORLD_NO_ENTRANCE)
        return (const retro_world_entrance_t *)0;
    world_level = retro_world_find_level(world, level_id);
    if (!world_level || !world_level->entrances)
        return (const retro_world_entrance_t *)0;
    for (i = 0; i < world_level->entrance_count; i++) {
        const retro_world_entrance_t *entrance =
            &world_level->entrances[i];
        if (entrance->room_id == room_id && entrance->id == entrance_id)
            return entrance;
    }
    return (const retro_world_entrance_t *)0;
}

static int world_definition_valid(const retro_world_t *world)
{
    uint8_t level_index;

    for (level_index = 0; level_index < world->level_count; level_index++) {
        const retro_world_level_t *world_level =
            &world->levels[level_index];
        uint8_t i;
        uint8_t other;

        if (!world_level->level || world_level->level->id != world_level->id)
            return 0;
        for (other = 0; other < level_index; other++) {
            if (world->levels[other].id == world_level->id) return 0;
        }
        if (world_level->entrance_count && !world_level->entrances) return 0;
        if (world_level->exit_count && !world_level->exits) return 0;

        for (i = 0; i < world_level->entrance_count; i++) {
            if (!retro_level_find_room(world_level->level,
                                       world_level->entrances[i].room_id))
                return 0;
        }
        for (i = 0; i < world_level->exit_count; i++) {
            const retro_world_exit_t *exit_def = &world_level->exits[i];
            const retro_world_level_t *target;

            if (exit_def->width <= 0 || exit_def->height <= 0) return 0;
            if (!retro_level_find_room(world_level->level, exit_def->room_id))
                return 0;
            if (exit_def->required_flag != RETRO_WORLD_FLAG_NONE &&
                exit_def->required_flag >= world->flag_count) return 0;
            target = retro_world_find_level(world,
                                            exit_def->target_level_id);
            if (!target ||
                !retro_level_find_room(target->level,
                                       exit_def->target_room_id)) return 0;
            if (exit_def->target_entrance_id != RETRO_WORLD_NO_ENTRANCE &&
                !retro_world_find_entrance(world,
                    exit_def->target_level_id,
                    exit_def->target_room_id,
                    exit_def->target_entrance_id)) return 0;
        }
    }
    return 1;
}

int retro_world_init(retro_world_t *world,
                     const retro_world_level_t *levels,
                     uint8_t level_count,
                     uint8_t *flags,
                     uint16_t flag_count)
{
    if (!world || (level_count && !levels) || (flag_count && !flags)) return 0;

    memset(world, 0, sizeof(*world));
    world->levels = levels;
    world->level_count = level_count;
    world->current_level_index = RETRO_WORLD_NO_LEVEL;
    world->current_room_id = RETRO_WORLD_NO_ROOM;
    world->current_entrance_id = RETRO_WORLD_NO_ENTRANCE;
    world->flags = flags;
    world->flag_count = flag_count;
    if (!world_definition_valid(world)) {
        memset(world, 0, sizeof(*world));
        world->current_level_index = RETRO_WORLD_NO_LEVEL;
        world->current_room_id = RETRO_WORLD_NO_ROOM;
        world->current_entrance_id = RETRO_WORLD_NO_ENTRANCE;
        return 0;
    }
    retro_world_clear_flags(world);
    return 1;
}

const retro_world_level_t *retro_world_get_current_level(
    const retro_world_t *world)
{
    if (!world || world->current_level_index >= world->level_count)
        return (const retro_world_level_t *)0;
    return &world->levels[world->current_level_index];
}

const retro_level_room_t *retro_world_get_current_room(
    const retro_world_t *world)
{
    const retro_world_level_t *world_level =
        retro_world_get_current_level(world);

    if (!world_level) return (const retro_level_room_t *)0;
    return retro_level_find_room(world_level->level, world->current_room_id);
}

const retro_world_entrance_t *retro_world_get_current_entrance(
    const retro_world_t *world)
{
    const retro_world_level_t *world_level =
        retro_world_get_current_level(world);

    if (!world_level) return (const retro_world_entrance_t *)0;
    return retro_world_find_entrance(world, world_level->id,
                                     world->current_room_id,
                                     world->current_entrance_id);
}

uint8_t retro_world_get_current_level_id(const retro_world_t *world)
{
    const retro_world_level_t *world_level =
        retro_world_get_current_level(world);

    return world_level ? world_level->id : RETRO_WORLD_NO_LEVEL;
}

uint8_t retro_world_get_current_room_id(const retro_world_t *world)
{
    return retro_world_get_current_room(world)
        ? world->current_room_id : RETRO_WORLD_NO_ROOM;
}

int retro_world_is_transitioning(const retro_world_t *world)
{
    return world && world->transitioning;
}

int retro_world_get_flag(const retro_world_t *world, uint16_t flag_id)
{
    uint8_t mask;

    if (!world || !world->flags || flag_id >= world->flag_count) return 0;
    mask = (uint8_t)(1u << (flag_id & 7u));
    return (world->flags[flag_id >> 3] & mask) != 0;
}

int retro_world_set_flag(retro_world_t *world,
                         uint16_t flag_id,
                         uint8_t value)
{
    uint8_t mask;

    if (!world || !world->flags || flag_id >= world->flag_count) return 0;
    mask = (uint8_t)(1u << (flag_id & 7u));
    if (value)
        world->flags[flag_id >> 3] |= mask;
    else
        world->flags[flag_id >> 3] &= (uint8_t)~mask;
    return 1;
}

void retro_world_clear_flags(retro_world_t *world)
{
    uint16_t bytes;

    if (!world || !world->flags) return;
    bytes = (uint16_t)((world->flag_count + 7u) >> 3);
    if (bytes) memset(world->flags, 0, bytes);
}

int retro_world_exit_is_enabled(const retro_world_t *world,
                                const retro_world_exit_t *exit_def)
{
    if (!world || !exit_def) return 0;
    return exit_def->required_flag == RETRO_WORLD_FLAG_NONE ||
           retro_world_get_flag(world, exit_def->required_flag);
}

static int rectangles_overlap(int16_t ax, int16_t ay,
                              int16_t aw, int16_t ah,
                              int16_t bx, int16_t by,
                              int16_t bw, int16_t bh)
{
    int32_t ar = (int32_t)ax + aw;
    int32_t ab = (int32_t)ay + ah;
    int32_t br = (int32_t)bx + bw;
    int32_t bb = (int32_t)by + bh;

    return (int32_t)ax < br && ar > bx &&
           (int32_t)ay < bb && ab > by;
}

const retro_world_exit_t *retro_world_find_exit_at(
    const retro_world_t *world,
    int16_t x, int16_t y,
    int16_t width, int16_t height)
{
    const retro_world_level_t *world_level =
        retro_world_get_current_level(world);
    uint8_t i;

    if (!world_level || width <= 0 || height <= 0) return 0;
    for (i = 0; i < world_level->exit_count; i++) {
        const retro_world_exit_t *exit_def = &world_level->exits[i];
        if (exit_def->room_id != world->current_room_id ||
            !retro_world_exit_is_enabled(world, exit_def)) continue;
        if (rectangles_overlap(x, y, width, height,
                               exit_def->x, exit_def->y,
                               exit_def->width, exit_def->height))
            return exit_def;
    }
    return (const retro_world_exit_t *)0;
}

static void clear_current_location(retro_world_t *world)
{
    world->current_level_index = RETRO_WORLD_NO_LEVEL;
    world->current_room_id = RETRO_WORLD_NO_ROOM;
    world->current_entrance_id = RETRO_WORLD_NO_ENTRANCE;
}

int retro_world_enter(retro_world_t *world,
                      uint8_t level_id,
                      uint8_t room_id,
                      uint8_t entrance_id)
{
    const retro_world_level_t *target_level;
    const retro_world_entrance_t *target_entrance;
    uint8_t target_index;
    uint8_t old_level_index;
    uint8_t old_room_id;
    uint8_t old_entrance_id;

    if (!world || world->transitioning) return 0;
    target_index = level_index_for(world, level_id);
    if (target_index == RETRO_WORLD_NO_LEVEL) return 0;
    target_level = &world->levels[target_index];
    if (!retro_level_find_room(target_level->level, room_id)) return 0;
    target_entrance = retro_world_find_entrance(world, level_id, room_id,
                                                 entrance_id);
    if (entrance_id != RETRO_WORLD_NO_ENTRANCE && !target_entrance) return 0;

    old_level_index = world->current_level_index;
    old_room_id = world->current_room_id;
    old_entrance_id = world->current_entrance_id;
    if (old_level_index == target_index && old_room_id == room_id) {
        world->current_entrance_id = entrance_id;
        return 1;
    }

    world->transitioning = 1;
    world->current_level_index = target_index;
    world->current_room_id = room_id;
    world->current_entrance_id = entrance_id;

    if (old_level_index != RETRO_WORLD_NO_LEVEL &&
        old_level_index != target_index) {
        retro_level_leave_room(world->levels[old_level_index].level);
    }
    if (old_level_index != target_index &&
        retro_level_get_current_room(target_level->level)) {
        retro_level_leave_room(target_level->level);
    }

    if (retro_level_enter_room(target_level->level, room_id)) {
        world->transitioning = 0;
        return 1;
    }

    if (old_level_index < world->level_count) {
        world->current_level_index = old_level_index;
        world->current_room_id = old_room_id;
        world->current_entrance_id = old_entrance_id;
        if (!retro_level_enter_room(world->levels[old_level_index].level,
                                    old_room_id))
            clear_current_location(world);
    } else {
        clear_current_location(world);
    }
    world->transitioning = 0;
    return 0;
}

int retro_world_follow_exit(retro_world_t *world,
                            const retro_world_exit_t *exit_def)
{
    if (!world || !exit_def ||
        exit_def->room_id != retro_world_get_current_room_id(world) ||
        !retro_world_exit_is_enabled(world, exit_def)) return 0;
    return retro_world_enter(world,
                             exit_def->target_level_id,
                             exit_def->target_room_id,
                             exit_def->target_entrance_id);
}
