/* Page-flipped Mode X adapter for persistent 2.5D painter ordering. */

#include "retro/depth_sprite.h"
#include <string.h>

void retro_depth_sprite_init_vram(retro_depth_sprite_t *sprite,
                                  uint8_t RETRO_FAR *pixels,
                                  uint16_t background_page0,
                                  uint16_t background_page1)
{
    memset(sprite, 0, sizeof(*sprite));
    retro_pageflip_sprite_init_vram(&sprite->page_state,
                                    background_page0, background_page1);
    sprite->pixels = pixels;
    sprite->enabled = 1;
}

void retro_depth_sprite_init_ram(retro_depth_sprite_t *sprite,
                                 uint8_t RETRO_FAR *pixels,
                                 uint8_t RETRO_FAR *background_page0,
                                 uint8_t RETRO_FAR *background_page1)
{
    memset(sprite, 0, sizeof(*sprite));
    retro_pageflip_sprite_init(&sprite->page_state,
                               background_page0, background_page1);
    sprite->pixels = pixels;
    sprite->enabled = 1;
}

void retro_depth_sprite_set_pixels(retro_depth_sprite_t *sprite,
                                   uint8_t RETRO_FAR *pixels)
{
    if (sprite) sprite->pixels = pixels;
}

void retro_depth_sprite_set_enabled(retro_depth_sprite_t *sprite,
                                    uint8_t enabled)
{
    if (sprite) sprite->enabled = enabled ? 1 : 0;
}

void retro_depth_sprite_invalidate(retro_depth_sprite_t *sprite)
{
    if (!sprite) return;
    retro_pageflip_sprite_invalidate(&sprite->page_state, 0);
    retro_pageflip_sprite_invalidate(&sprite->page_state, 1);
}

static int batch_has_room(const retro_sprite_batch_t *batch)
{
    return batch->ram_entries && batch->ram_count < batch->ram_capacity;
}

void retro_depth_scene_build_tilemap_batch(
    const retro_depth_scene_t *scene,
    retro_sprite_batch_t *batch,
    const retro_modex_tilemap_t *tilemap,
    int16_t camera_x,
    int16_t camera_y,
    int16_t view_width,
    int16_t view_height,
    retro_depth_batch_stats_t *stats)
{
    uint8_t position;
    retro_depth_batch_stats_t local_stats;

    memset(&local_stats, 0, sizeof(local_stats));
    if (!scene || !batch || !tilemap) {
        if (stats) *stats = local_stats;
        return;
    }

    for (position = 0; position < scene->count; position++) {
        uint8_t handle = scene->order[position];
        const retro_depth_item_t *item = &scene->items[handle];
        retro_depth_sprite_t *sprite =
            (retro_depth_sprite_t *)item->user_data;
        uint8_t visible;

        if (!sprite) continue;
        visible = sprite->enabled && sprite->pixels &&
            retro_depth_item_is_visible(item, camera_x, camera_y,
                                        view_width, view_height);
        if (!visible) {
            local_stats.culled++;
            if (sprite->page_state.was_visible[0]) {
                if (!batch_has_room(batch)) {
                    local_stats.dropped++;
                    continue;
                }
                retro_pageflip_sprite_restore(&sprite->page_state,
                                               batch, 0);
                local_stats.restored++;
            }
            continue;
        }

        if (!batch_has_room(batch)) {
            local_stats.dropped++;
            continue;
        }

        {
            uint8_t x_offset;
            uint16_t vram = retro_modex_tilemap_calc_sprite_vram(
                tilemap, item->world_x, item->world_y, &x_offset);

            retro_pageflip_sprite_add(&sprite->page_state, batch, 0,
                                      vram, sprite->pixels,
                                      x_offset, 0, 0);
            local_stats.submitted++;
        }
    }

    if (stats) *stats = local_stats;
}

static void build_page_batch(
    const retro_depth_scene_t *scene,
    retro_sprite_batch_t *batch,
    const retro_pageflip_t *pageflip,
    uint8_t page,
    int16_t camera_x,
    int16_t camera_y,
    int16_t buffer_scroll_x,
    int16_t buffer_scroll_y,
    int16_t view_width,
    int16_t view_height,
    retro_depth_batch_stats_t *stats)
{
    uint8_t position;
    retro_depth_batch_stats_t local_stats;

    memset(&local_stats, 0, sizeof(local_stats));
    if (!scene || !batch || !pageflip) {
        if (stats) *stats = local_stats;
        return;
    }

    for (position = 0; position < scene->count; position++) {
        uint8_t handle = scene->order[position];
        const retro_depth_item_t *item = &scene->items[handle];
        retro_depth_sprite_t *sprite =
            (retro_depth_sprite_t *)item->user_data;
        uint8_t visible;

        if (!sprite) continue;
        visible = sprite->enabled && sprite->pixels &&
            retro_depth_item_is_visible(item, camera_x, camera_y,
                                        view_width, view_height);
        if (!visible) {
            local_stats.culled++;
            if (sprite->page_state.was_visible[page]) {
                if (!batch_has_room(batch)) {
                    local_stats.dropped++;
                    continue;
                }
                retro_pageflip_sprite_restore(&sprite->page_state,
                                               batch, page);
                local_stats.restored++;
            }
            continue;
        }

        if (!batch_has_room(batch)) {
            local_stats.dropped++;
            continue;
        }

        {
            int16_t screen_x = item->world_x - camera_x;
            int16_t screen_y = item->world_y - camera_y;
            int16_t draw_y = screen_y;
            uint8_t x_offset;
            uint8_t clip_top = 0;
            uint8_t clip_bottom = 0;
            uint16_t vram = retro_pageflip_calc_sprite_vram_ex(
                pageflip, page, screen_x, screen_y,
                buffer_scroll_x, buffer_scroll_y, &x_offset);

            if (screen_y < 0) {
                clip_top = (uint8_t)(-screen_y);
                draw_y = 0;
            }
            if (screen_y + 16 > view_height)
                clip_bottom = (uint8_t)(screen_y + 16 - view_height);
            if (draw_y != screen_y) {
                vram = retro_pageflip_calc_sprite_vram_ex(
                    pageflip, page, screen_x, draw_y,
                    buffer_scroll_x, buffer_scroll_y, &x_offset);
            }

            retro_pageflip_sprite_add(&sprite->page_state, batch, page,
                                      vram, sprite->pixels,
                                      x_offset, clip_top, clip_bottom);
            local_stats.submitted++;
        }
    }

    if (stats) *stats = local_stats;
}

void retro_depth_scene_build_sprite_batch(
    const retro_depth_scene_t *scene,
    retro_sprite_batch_t *batch,
    const retro_pageflip_t *pageflip,
    uint8_t page,
    int16_t camera_x,
    int16_t camera_y,
    int16_t view_width,
    int16_t view_height,
    retro_depth_batch_stats_t *stats)
{
    build_page_batch(scene, batch, pageflip, page,
                     camera_x, camera_y, camera_x, camera_y,
                     view_width, view_height, stats);
}

void retro_depth_scene_build_page_window_batch(
    const retro_depth_scene_t *scene,
    retro_sprite_batch_t *batch,
    const retro_pageflip_t *pageflip,
    uint8_t page,
    int16_t camera_x,
    int16_t camera_y,
    int16_t buffer_scroll_x,
    int16_t buffer_scroll_y,
    int16_t view_width,
    int16_t view_height,
    retro_depth_batch_stats_t *stats)
{
    build_page_batch(scene, batch, pageflip, page,
                     camera_x, camera_y,
                     buffer_scroll_x, buffer_scroll_y,
                     view_width, view_height, stats);
}
