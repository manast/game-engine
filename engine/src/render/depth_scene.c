/* Persistent painter ordering for top-down 2.5D scenes. */

#include "retro/depth_scene.h"
#include <string.h>

static int16_t depth_y_for(int16_t world_y, int16_t anchor_y)
{
    int32_t value = (int32_t)world_y + anchor_y;

    if (value < -32768L) return -32768;
    if (value > 32767L) return 32767;
    return (int16_t)value;
}

static int item_before(const retro_depth_item_t *left,
                       const retro_depth_item_t *right)
{
    if (left->plane != right->plane)
        return left->plane < right->plane;
    if (left->depth_y != right->depth_y)
        return left->depth_y < right->depth_y;
    if (left->suborder != right->suborder)
        return left->suborder < right->suborder;
    return left->serial < right->serial;
}

static int valid_handle(const retro_depth_scene_t *scene, uint8_t handle)
{
    return scene && handle < scene->capacity && scene->items[handle].active;
}

void retro_depth_scene_init(retro_depth_scene_t *scene,
                            retro_depth_item_t *items,
                            uint8_t *order,
                            uint8_t *positions,
                            uint8_t capacity)
{
    scene->items = items;
    scene->order = order;
    scene->positions = positions;
    scene->capacity = capacity;
    retro_depth_scene_clear(scene);
}

void retro_depth_scene_clear(retro_depth_scene_t *scene)
{
    uint8_t i;

    scene->count = 0;
    scene->next_serial = 0;
    scene->last_comparisons = 0;
    scene->last_shifts = 0;
    if (scene->capacity == 0) return;

    memset(scene->items, 0,
           (uint16_t)scene->capacity * sizeof(retro_depth_item_t));
    for (i = 0; i < scene->capacity; i++) {
        scene->order[i] = RETRO_DEPTH_INVALID_HANDLE;
        scene->positions[i] = RETRO_DEPTH_INVALID_HANDLE;
    }
}

int retro_depth_scene_reposition(retro_depth_scene_t *scene, uint8_t handle)
{
    uint8_t position;
    uint8_t other_handle;
    retro_depth_item_t *item;

    if (!valid_handle(scene, handle)) return 0;

    scene->last_comparisons = 0;
    scene->last_shifts = 0;
    position = scene->positions[handle];
    if (position >= scene->count) return 0;
    item = &scene->items[handle];

    if (position > 0) {
        other_handle = scene->order[position - 1];
        scene->last_comparisons++;
        if (item_before(item, &scene->items[other_handle])) {
            while (position > 0) {
                other_handle = scene->order[position - 1];
                scene->last_comparisons++;
                if (!item_before(item, &scene->items[other_handle])) break;
                scene->order[position] = other_handle;
                scene->positions[other_handle] = position;
                position--;
                scene->last_shifts++;
            }
            scene->order[position] = handle;
            scene->positions[handle] = position;
            return 1;
        }
    }

    if (position + 1 < scene->count) {
        other_handle = scene->order[position + 1];
        scene->last_comparisons++;
        if (item_before(&scene->items[other_handle], item)) {
            while (position + 1 < scene->count) {
                other_handle = scene->order[position + 1];
                scene->last_comparisons++;
                if (!item_before(&scene->items[other_handle], item)) break;
                scene->order[position] = other_handle;
                scene->positions[other_handle] = position;
                position++;
                scene->last_shifts++;
            }
            scene->order[position] = handle;
            scene->positions[handle] = position;
        }
    }

    return 1;
}

int16_t retro_depth_scene_add(retro_depth_scene_t *scene,
                              const retro_depth_item_def_t *definition)
{
    uint8_t handle;
    retro_depth_item_t *item;

    if (!scene || !definition || scene->count >= scene->capacity) return -1;

    for (handle = 0; handle < scene->capacity; handle++) {
        if (!scene->items[handle].active) break;
    }
    if (handle >= scene->capacity) return -1;

    item = &scene->items[handle];
    item->world_x = definition->world_x;
    item->world_y = definition->world_y;
    item->width = definition->width;
    item->height = definition->height;
    item->anchor_y = definition->anchor_y;
    item->depth_y = depth_y_for(definition->world_y,
                                definition->anchor_y);
    item->serial = scene->next_serial++;
    item->plane = definition->plane;
    item->suborder = definition->suborder;
    item->flags = definition->flags;
    item->active = 1;
    item->user_data = definition->user_data;

    scene->order[scene->count] = handle;
    scene->positions[handle] = scene->count;
    scene->count++;
    retro_depth_scene_reposition(scene, handle);
    return handle;
}

int retro_depth_scene_remove(retro_depth_scene_t *scene, uint8_t handle)
{
    uint8_t position;
    uint8_t next_handle;

    if (!valid_handle(scene, handle)) return 0;

    scene->last_comparisons = 0;
    scene->last_shifts = 0;
    position = scene->positions[handle];
    while (position + 1 < scene->count) {
        next_handle = scene->order[position + 1];
        scene->order[position] = next_handle;
        scene->positions[next_handle] = position;
        position++;
        scene->last_shifts++;
    }

    scene->count--;
    scene->order[scene->count] = RETRO_DEPTH_INVALID_HANDLE;
    scene->positions[handle] = RETRO_DEPTH_INVALID_HANDLE;
    memset(&scene->items[handle], 0, sizeof(retro_depth_item_t));
    return 1;
}

int retro_depth_scene_set_position(retro_depth_scene_t *scene,
                                   uint8_t handle,
                                   int16_t world_x,
                                   int16_t world_y)
{
    retro_depth_item_t *item;
    int16_t old_depth_y;

    if (!valid_handle(scene, handle)) return 0;
    item = &scene->items[handle];
    old_depth_y = item->depth_y;
    item->world_x = world_x;
    item->world_y = world_y;
    item->depth_y = depth_y_for(world_y, item->anchor_y);
    scene->last_comparisons = 0;
    scene->last_shifts = 0;
    if (item->depth_y != old_depth_y)
        return retro_depth_scene_reposition(scene, handle);
    return 1;
}

int retro_depth_scene_set_order(retro_depth_scene_t *scene,
                                uint8_t handle,
                                uint8_t plane,
                                int16_t anchor_y,
                                uint8_t suborder)
{
    retro_depth_item_t *item;

    if (!valid_handle(scene, handle)) return 0;
    item = &scene->items[handle];
    item->plane = plane;
    item->anchor_y = anchor_y;
    item->suborder = suborder;
    item->depth_y = depth_y_for(item->world_y, anchor_y);
    return retro_depth_scene_reposition(scene, handle);
}

int retro_depth_scene_set_bounds(retro_depth_scene_t *scene,
                                 uint8_t handle,
                                 int16_t width,
                                 int16_t height)
{
    if (!valid_handle(scene, handle)) return 0;
    scene->items[handle].width = width;
    scene->items[handle].height = height;
    return 1;
}

int retro_depth_item_is_visible(const retro_depth_item_t *item,
                                int16_t view_x,
                                int16_t view_y,
                                int16_t view_width,
                                int16_t view_height)
{
    int32_t view_right;
    int32_t view_bottom;
    int32_t item_right;
    int32_t item_bottom;

    if (!item || !item->active) return 0;
    if (item->flags & RETRO_DEPTH_FLAG_NO_CULL) return 1;

    view_right = (int32_t)view_x + view_width;
    view_bottom = (int32_t)view_y + view_height;
    item_right = (int32_t)item->world_x + item->width;
    item_bottom = (int32_t)item->world_y + item->height;
    return (int32_t)item->world_x < view_right && item_right > view_x &&
           (int32_t)item->world_y < view_bottom && item_bottom > view_y;
}

void retro_depth_scene_rebuild(retro_depth_scene_t *scene)
{
    uint8_t position;
    uint8_t scan;
    uint8_t handle;
    uint8_t previous;

    if (!scene) return;
    scene->last_comparisons = 0;
    scene->last_shifts = 0;

    for (position = 1; position < scene->count; position++) {
        handle = scene->order[position];
        scan = position;
        while (scan > 0) {
            previous = scene->order[scan - 1];
            scene->last_comparisons++;
            if (!item_before(&scene->items[handle],
                             &scene->items[previous])) break;
            scene->order[scan] = previous;
            scene->positions[previous] = scan;
            scan--;
            scene->last_shifts++;
        }
        scene->order[scan] = handle;
        scene->positions[handle] = scan;
    }
}

const retro_depth_item_t *retro_depth_scene_get(
    const retro_depth_scene_t *scene, uint8_t handle)
{
    if (!valid_handle(scene, handle)) return (const retro_depth_item_t *)0;
    return &scene->items[handle];
}

uint8_t retro_depth_scene_handle_at(const retro_depth_scene_t *scene,
                                    uint8_t position)
{
    if (!scene || position >= scene->count)
        return RETRO_DEPTH_INVALID_HANDLE;
    return scene->order[position];
}

uint8_t retro_depth_scene_position_of(const retro_depth_scene_t *scene,
                                      uint8_t handle)
{
    if (!valid_handle(scene, handle)) return RETRO_DEPTH_INVALID_HANDLE;
    return scene->positions[handle];
}

uint8_t retro_depth_scene_collect_visible(
    const retro_depth_scene_t *scene,
    int16_t view_x,
    int16_t view_y,
    int16_t view_width,
    int16_t view_height,
    uint8_t *visible_handles,
    uint8_t visible_capacity)
{
    uint8_t position;
    uint8_t handle;
    uint8_t count = 0;

    if (!scene || !visible_handles || visible_capacity == 0) return 0;

    for (position = 0; position < scene->count; position++) {
        const retro_depth_item_t *item;

        handle = scene->order[position];
        item = &scene->items[handle];
        if (!retro_depth_item_is_visible(item, view_x, view_y,
                                         view_width, view_height)) continue;

        visible_handles[count++] = handle;
        if (count >= visible_capacity) break;
    }
    return count;
}
