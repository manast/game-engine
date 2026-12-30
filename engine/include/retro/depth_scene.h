/*
 * depth_scene.h - Persistent painter ordering for top-down 2.5D worlds
 *
 * Items sort by render plane, world-space ground anchor Y, suborder, then
 * insertion serial. The scene stores byte-sized handles in caller-owned
 * arrays and repairs only the item whose depth changed during gameplay.
 */

#ifndef RETRO_DEPTH_SCENE_H
#define RETRO_DEPTH_SCENE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


#define RETRO_DEPTH_INVALID_HANDLE 0xFFu

#define RETRO_DEPTH_FLAG_STATIC    0x01u
#define RETRO_DEPTH_FLAG_NO_CULL   0x02u

typedef enum {
    RETRO_DEPTH_PLANE_LOWER = 0,
    RETRO_DEPTH_PLANE_WORLD = 1,
    RETRO_DEPTH_PLANE_UPPER = 2,
    RETRO_DEPTH_PLANE_FOREGROUND = 3
} retro_depth_plane_t;

typedef struct {
    int16_t world_x;
    int16_t world_y;
    int16_t width;
    int16_t height;
    int16_t anchor_y;
    uint8_t plane;
    uint8_t suborder;
    uint8_t flags;
    void *user_data;
} retro_depth_item_def_t;

typedef struct {
    int16_t world_x;
    int16_t world_y;
    int16_t width;
    int16_t height;
    int16_t anchor_y;
    int16_t depth_y;
    uint16_t serial;
    uint8_t plane;
    uint8_t suborder;
    uint8_t flags;
    uint8_t active;
    void *user_data;
} retro_depth_item_t;

typedef struct {
    retro_depth_item_t *items;
    uint8_t *order;
    uint8_t *positions;
    uint8_t capacity;
    uint8_t count;
    uint16_t next_serial;
    uint16_t last_comparisons;
    uint16_t last_shifts;
} retro_depth_scene_t;

void retro_depth_scene_init(retro_depth_scene_t *scene,
                            retro_depth_item_t *items,
                            uint8_t *order,
                            uint8_t *positions,
                            uint8_t capacity);

void retro_depth_scene_clear(retro_depth_scene_t *scene);

int16_t retro_depth_scene_add(retro_depth_scene_t *scene,
                              const retro_depth_item_def_t *definition);

int retro_depth_scene_remove(retro_depth_scene_t *scene, uint8_t handle);

int retro_depth_scene_set_position(retro_depth_scene_t *scene,
                                   uint8_t handle,
                                   int16_t world_x,
                                   int16_t world_y);

int retro_depth_scene_set_order(retro_depth_scene_t *scene,
                                uint8_t handle,
                                uint8_t plane,
                                int16_t anchor_y,
                                uint8_t suborder);

int retro_depth_scene_set_bounds(retro_depth_scene_t *scene,
                                 uint8_t handle,
                                 int16_t width,
                                 int16_t height);

int retro_depth_item_is_visible(const retro_depth_item_t *item,
                                int16_t view_x,
                                int16_t view_y,
                                int16_t view_width,
                                int16_t view_height);

int retro_depth_scene_reposition(retro_depth_scene_t *scene,
                                 uint8_t handle);

void retro_depth_scene_rebuild(retro_depth_scene_t *scene);

const retro_depth_item_t *retro_depth_scene_get(
    const retro_depth_scene_t *scene, uint8_t handle);

uint8_t retro_depth_scene_handle_at(const retro_depth_scene_t *scene,
                                    uint8_t position);

uint8_t retro_depth_scene_position_of(const retro_depth_scene_t *scene,
                                      uint8_t handle);

uint8_t retro_depth_scene_collect_visible(
    const retro_depth_scene_t *scene,
    int16_t view_x,
    int16_t view_y,
    int16_t view_width,
    int16_t view_height,
    uint8_t *visible_handles,
    uint8_t visible_capacity);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_DEPTH_SCENE_H */
