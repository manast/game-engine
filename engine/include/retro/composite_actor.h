/**
 * @file composite_actor.h
 * @brief Composite Actor System API
 * 
 * Provides multi-part sprite composition with:
 * - Independent per-part animation
 * - Runtime horizontal/vertical mirroring
 * - Animation state machine
 * - Automatic Y-sorted rendering
 * - Palette cycling support
 * 
 * @example Basic Usage
 * @code
 * // Define parts (ROM data)
 * static const retro_part_def_t ship_parts[] = {
 *     { .offset_x = 0, .offset_y = 0, .size = VRAM_SIZE_16x16, .frame_count = 2 },
 *     { .offset_x = 0, .offset_y = 12, .size = VRAM_SIZE_16x16, .frame_count = 2,
 *       .anim_speed = 4, .flags = PART_FLAG_ANIM_LOOP },
 * };
 * 
 * static const retro_composite_def_t ship_def = {
 *     .name = "ship", .parts = ship_parts, .part_count = 2,
 *     .bounding_width = 16, .bounding_height = 28
 * };
 * 
 * // Runtime
 * retro_composite_actor_t player;
 * retro_composite_init(&player, &ship_def, NULL);
 * retro_composite_set_part_cache(&player, 0, body_vram, body_scratch);
 * retro_composite_set_part_cache(&player, 1, exhaust_vram, exhaust_scratch);
 * 
 * // Game loop
 * retro_composite_update(&player, &viewport, &tilemap);
 * retro_composite_restore(&player);
 * retro_composite_render(&player, &tilemap);
 * @endcode
 */

#ifndef RETRO_COMPOSITE_ACTOR_H
#define RETRO_COMPOSITE_ACTOR_H

#include "composite_types.h"
#include "modex_tilemap.h"
#include "actor.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/**
 * Initialize a composite actor from a definition.
 * 
 * @param actor     Actor instance to initialize
 * @param def       Static composite definition (must remain valid)
 * @param anims     Animation set (NULL for no state machine)
 * @return          0 on success, -1 on error
 */
int retro_composite_init(retro_composite_actor_t *actor,
                         const retro_composite_def_t *def,
                         const retro_anim_set_t *anims);

/**
 * Set VRAM cache addresses for a specific part.
 * Call after loading sprite sheets to VRAM.
 *
 * @param actor         Actor instance
 * @param part_index    Which part (0 to part_count-1)
 * @param sprite_cache  VRAM offset for sprite frames
 * @param scratch_addr  VRAM offset for background save
 */
void retro_composite_set_part_cache(retro_composite_actor_t *actor,
                                     uint8_t part_index,
                                     uint16_t sprite_cache,
                                     uint16_t scratch_addr);

/**
 * Set VRAM mirror cache address for a part (for horizontal flip).
 * Only needed for parts that use mirroring.
 *
 * @param actor         Actor instance
 * @param part_index    Which part
 * @param mirror_cache  VRAM offset for mirrored sprite frames
 */
void retro_composite_set_part_mirror(retro_composite_actor_t *actor,
                                      uint8_t part_index,
                                      uint16_t mirror_cache);

/**
 * Set screen stride for rendering.
 * 
 * @param actor     Actor instance
 * @param stride    Screen stride in bytes (e.g., 256 for wide stride mode)
 */
void retro_composite_set_stride(retro_composite_actor_t *actor,
                                 uint16_t stride);

/*============================================================================
 * POSITION AND MOVEMENT
 *============================================================================*/

/**
 * Set actor world position.
 */
void retro_composite_set_position(retro_composite_actor_t *actor,
                                   int16_t world_x, int16_t world_y);

/**
 * Move actor by delta.
 */
void retro_composite_move(retro_composite_actor_t *actor,
                           int16_t dx, int16_t dy);

/**
 * Set actor velocity.
 */
void retro_composite_set_velocity(retro_composite_actor_t *actor,
                                   int16_t vel_x, int16_t vel_y);

/**
 * Apply velocity to position.
 */
void retro_composite_apply_velocity(retro_composite_actor_t *actor);

/*============================================================================
 * MIRRORING AND FLIP
 *============================================================================*/

/**
 * Set actor-wide flip state.
 * Affects all parts and their offsets.
 *
 * @param actor     Actor instance
 * @param flip_h    Non-zero to flip horizontally
 * @param flip_v    Non-zero to flip vertically
 */
void retro_composite_set_flip(retro_composite_actor_t *actor,
                               uint8_t flip_h, uint8_t flip_v);

/**
 * Set a specific part's flip flags.
 * Combines with actor-wide flip.
 *
 * @param actor         Actor instance
 * @param part_index    Which part
 * @param flip_flags    PART_FLAG_FLIP_H, PART_FLAG_FLIP_V
 */
void retro_composite_set_part_flip(retro_composite_actor_t *actor,
                                    uint8_t part_index,
                                    uint8_t flip_flags);

/*============================================================================
 * ANIMATION CONTROL
 *============================================================================*/

/**
 * Set animation state (triggers transition).
 *
 * @param actor         Actor instance
 * @param state_index   State index in animation set
 */
void retro_composite_set_state(retro_composite_actor_t *actor,
                                uint8_t state_index);

/**
 * Get current animation state.
 */
uint8_t retro_composite_get_state(const retro_composite_actor_t *actor);

/**
 * Manually set a specific part's frame.
 * Overrides animation state for that part.
 *
 * @param actor         Actor instance
 * @param part_index    Which part
 * @param frame         Frame index
 */
void retro_composite_set_part_frame(retro_composite_actor_t *actor,
                                     uint8_t part_index,
                                     uint8_t frame);

/**
 * Enable/disable a part (for destructible parts).
 *
 * @param actor         Actor instance
 * @param part_index    Which part
 * @param enabled       Non-zero to enable, 0 to disable
 */
void retro_composite_set_part_enabled(retro_composite_actor_t *actor,
                                       uint8_t part_index,
                                       uint8_t enabled);

/**
 * Check if a part is enabled.
 */
uint8_t retro_composite_is_part_enabled(const retro_composite_actor_t *actor,
                                         uint8_t part_index);

/*============================================================================
 * UPDATE AND RENDER
 *============================================================================*/

/**
 * Update actor visibility, animation, and VRAM addresses.
 * Call once per frame before rendering.
 *
 * @param actor     Actor to update
 * @param viewport  Current viewport for culling
 * @param tilemap   Tilemap for VRAM address calculation
 * @return          Bitmask of parts needing render
 */
uint8_t retro_composite_update(retro_composite_actor_t *actor,
                                const retro_viewport_t *viewport,
                                const retro_modex_tilemap_t *tilemap);

/**
 * Restore all part backgrounds.
 * Call during VBLANK before saving new backgrounds.
 *
 * @param actor     Actor instance
 */
void retro_composite_restore(retro_composite_actor_t *actor);

/**
 * Save backgrounds and draw all visible parts.
 * Call during VBLANK after restore.
 *
 * @param actor     Actor to render
 * @param tilemap   Tilemap for VRAM address calculation (can be NULL if pre-calculated)
 */
void retro_composite_render(retro_composite_actor_t *actor,
                             const retro_modex_tilemap_t *tilemap);

/**
 * Commit frame state after rendering.
 * Updates previous VRAM addresses for next frame.
 *
 * @param actor     Actor instance
 */
void retro_composite_commit(retro_composite_actor_t *actor);

/*============================================================================
 * PALETTE ANIMATION
 *============================================================================*/

/**
 * Configure palette cycling for the actor.
 *
 * @param actor         Actor instance
 * @param palette_base  First palette index
 * @param palette_len   Number of colors to cycle
 * @param speed         Ticks per cycle step (0 = disabled)
 */
void retro_composite_set_palette_cycle(retro_composite_actor_t *actor,
                                        uint8_t palette_base,
                                        uint8_t palette_len,
                                        uint8_t speed);

/**
 * Update palette animation.
 * Actually modifies VGA palette registers.
 *
 * @param actor         Actor instance
 * @param base_palette  Original palette data (3 bytes per color: RGB)
 */
void retro_composite_update_palette(retro_composite_actor_t *actor,
                                     const uint8_t *base_palette);

/*============================================================================
 * UTILITY FUNCTIONS
 *============================================================================*/

/**
 * Check if actor bounding box is visible in viewport.
 */
uint8_t retro_composite_is_visible(const retro_composite_actor_t *actor,
                                    const retro_viewport_t *viewport);

/**
 * Get screen-space bounding box for collision or debug.
 *
 * @param actor     Actor instance
 * @param cam_x     Camera X position
 * @param cam_y     Camera Y position
 * @param out_x     Output: screen X
 * @param out_y     Output: screen Y
 * @param out_w     Output: width
 * @param out_h     Output: height
 */
void retro_composite_get_screen_bounds(const retro_composite_actor_t *actor,
                                        int16_t cam_x, int16_t cam_y,
                                        int16_t *out_x, int16_t *out_y,
                                        int16_t *out_w, int16_t *out_h);

/**
 * Get part size in pixels.
 */
uint8_t retro_composite_part_size_pixels(uint8_t size_enum);

/**
 * Calculate sprite frame VRAM offset.
 * Handles mirroring selection.
 *
 * @param actor         Actor instance
 * @param part_index    Which part
 * @param frame         Frame index
 * @param use_mirror    Non-zero if mirrored version needed
 * @return              VRAM offset for the sprite frame
 */
uint16_t retro_composite_get_frame_vram(const retro_composite_actor_t *actor,
                                         uint8_t part_index,
                                         uint8_t frame,
                                         uint8_t use_mirror);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_COMPOSITE_ACTOR_H */
