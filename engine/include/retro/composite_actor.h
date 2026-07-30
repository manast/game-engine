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
#include "vram_cache.h"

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
 * Page-flip aware: scratch_addr0 and scratch_addr1 are separate scratch
 * buffers for page 0 and page 1 respectively. Each page needs its own
 * scratch buffer because background save/restore happens on different pages.
 *
 * @param actor         Actor instance
 * @param part_index    Which part (0 to part_count-1)
 * @param sprite_cache  VRAM offset for sprite frames (shared between pages)
 * @param scratch_addr0 VRAM offset for background save on page 0
 * @param scratch_addr1 VRAM offset for background save on page 1
 */
void retro_composite_set_part_cache(retro_composite_actor_t *actor,
                                     uint8_t part_index,
                                     uint16_t sprite_cache,
                                     uint16_t scratch_addr0,
                                     uint16_t scratch_addr1);

/**
 * Set RAM sprite pointer for a part (for RAM→VRAM blitting).
 * Use with PART_FLAG_RAM_SPRITE in part definition.
 * 
 * Sprite pixels and per-page backgrounds remain separate from VRAM tile
 * caches. The background buffers use plane-major 5 x 16 x 4 layout.
 *
 * @param actor         Actor instance
 * @param part_index    Which part (0 to part_count-1)
 * @param sprite_ram    Far pointer to sprite data in RAM (strided format)
 * @param background_page0 320-byte RAM background buffer for page 0
 * @param background_page1 320-byte RAM background buffer for page 1
 */
void retro_composite_set_part_ram(retro_composite_actor_t *actor,
                                   uint8_t part_index,
                                   uint8_t RETRO_FAR *sprite_ram,
                                   uint8_t RETRO_FAR *background_page0,
                                   uint8_t RETRO_FAR *background_page1);

/** Set RAM sprite pixels with per-page strided VRAM background slots. */
void retro_composite_set_part_ram_vram_bg(retro_composite_actor_t *actor,
                                           uint8_t part_index,
                                           uint8_t RETRO_FAR *sprite_ram,
                                           uint16_t background_page0,
                                           uint16_t background_page1);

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

/** Set actor position in its configured coordinate space. */
void retro_composite_set_position(retro_composite_actor_t *actor,
                                   int16_t x, int16_t y);

/**
 * Select whether the stored position is world-relative or screen-relative.
 * Composite actors default to ACTOR_COORD_WORLD for compatibility.
 */
void retro_composite_set_coord_mode(retro_composite_actor_t *actor,
                                     retro_actor_coord_mode_t mode);

/**
 * Resolve the actor origin into screen coordinates.
 * Screen-space actors ignore camera movement; world-space actors subtract it.
 * Definition origin offsets are applied separately during part placement.
 */
void retro_composite_get_screen_position(
    const retro_composite_actor_t *actor,
    int16_t cam_x, int16_t cam_y,
    int16_t *out_x, int16_t *out_y);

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

/**
 * Get per-part sub-pixel X offset (0-3) for unaligned blitters.
 */
uint8_t retro_composite_get_part_x_offset(const retro_composite_actor_t *actor,
                                           uint8_t part_index);

/*============================================================================
 * UPDATE AND RENDER (Page-Flip Aware)
 * 
 * All render functions take a 'page' parameter (0 or 1) indicating which
 * page is being rendered to. Each page tracks its own VRAM addresses and
 * background save state independently.
 *============================================================================*/

/**
 * Update actor visibility, animation, and calculate VRAM addresses for a page.
 * Call once per frame before rendering.
 *
 * @param actor     Actor to update
 * @param page      Which page to calculate VRAM addresses for (0 or 1)
 * @param viewport  Current viewport for culling
 * @param tilemap   Tilemap for VRAM address calculation
 * @return          Bitmask of parts needing render
 */
uint8_t retro_composite_update(retro_composite_actor_t *actor,
                                uint8_t page,
                                const retro_viewport_t *viewport,
                                const retro_modex_tilemap_t *tilemap);

/**
 * Restore all part backgrounds on the specified page.
 * Call during VBLANK before saving new backgrounds.
 *
 * @param actor     Actor instance
 * @param page      Which page to restore backgrounds on (0 or 1)
 */
void retro_composite_restore(retro_composite_actor_t *actor, uint8_t page);

/**
 * Invalidate all saved backgrounds on a specific page.
 * Call when tilemap streams new tiles to that page.
 *
 * @param actor     Actor instance
 * @param page      Which page to invalidate (0 or 1)
 */
void retro_composite_invalidate_backgrounds(retro_composite_actor_t *actor, uint8_t page);

/**
 * Save backgrounds and draw all visible parts on the specified page.
 * Call during VBLANK after restore.
 *
 * @param actor     Actor to render
 * @param page      Which page to render to (0 or 1)
 * @param tilemap   Tilemap for VRAM address calculation (can be NULL if pre-calculated)
 */
void retro_composite_render(retro_composite_actor_t *actor,
                             uint8_t page,
                             const retro_modex_tilemap_t *tilemap);

/**
 * Save backgrounds for all visible parts on the specified page.
 * Use this instead of render() when multiple actors may overlap.
 * Call for ALL actors before calling draw() for any actor.
 *
 * Overlap-safe rendering order:
 *   1. restore(page) all actors
 *   2. save_backgrounds(page) all actors  <-- screen is clean, no sprites
 *   3. draw(page) all actors
 *   4. commit(page) all actors
 *
 * @param actor     Actor instance
 * @param page      Which page to save backgrounds on (0 or 1)
 */
void retro_composite_save_backgrounds(retro_composite_actor_t *actor, uint8_t page);

/**
 * Draw all visible parts on the specified page (without saving backgrounds).
 * Use this instead of render() when multiple actors may overlap.
 * Call after save_backgrounds() has been called for ALL actors.
 *
 * @param actor     Actor instance
 * @param page      Which page to draw on (0 or 1)
 */
void retro_composite_draw(retro_composite_actor_t *actor, uint8_t page);

/**
 * Draw only COLOR0 parts for a specific plane on the specified page.
 * Use for global plane-batched rendering of many COLOR0 actors.
 * Caller must set the VGA plane via modex_set_plane_read_write(plane).
 *
 * @param actor     Actor instance
 * @param page      Which page to draw on (0 or 1)
 * @param plane     Plane index (0-3)
 */
void retro_composite_draw_color0_plane(retro_composite_actor_t *actor,
                                        uint8_t page,
                                        uint8_t plane);

/**
 * Commit frame state after rendering on the specified page.
 * Call after rendering is complete for this page.
 *
 * @param actor     Actor instance
 * @param page      Which page was just rendered (0 or 1)
 */
void retro_composite_commit(retro_composite_actor_t *actor, uint8_t page);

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

/*============================================================================
 * VRAM RESOURCE BINDING (Simplified Setup)
 *============================================================================*/

#include "vram_assets.h"

/**
 * Bind a part's VRAM resources with automatic scratch allocation.
 * Combines sprite cache lookup + scratch allocation in one call.
 *
 * @param actor         Actor instance
 * @param part_index    Which part to bind
 * @param sprite_cache  VRAM offset for sprite frames
 * @param scratch_cache Cache allocator for scratch buffers (allocates 2 slots for page flip)
 * @param sprite_width  Sprite width in pixels (for scratch size calculation)
 * @param sprite_height Sprite height in pixels
 * @return              0 on success, -1 on error
 */
int retro_composite_bind_part(retro_composite_actor_t *actor,
                               uint8_t part_index,
                               uint16_t sprite_cache,
                               retro_vram_cache_t *scratch_cache,
                               uint8_t sprite_width,
                               uint8_t sprite_height);

/**
 * Bind a part's VRAM resources from a loaded sprite sheet.
 * Combines sheet lookup + scratch allocation in one call.
 *
 * @param actor         Actor instance
 * @param part_index    Which part to bind
 * @param assets        VRAM asset manager (sheet must already be loaded)
 * @param sheet         Sheet containing this part's sprites
 * @param frame_index   Which frame in the sheet (usually 0)
 * @param scratch_cache Cache allocator for scratch buffers
 * @return              0 on success, -1 on error
 */
int retro_composite_bind_part_sheet(retro_composite_actor_t *actor,
                                     uint8_t part_index,
                                     vram_assets_t *assets,
                                     const vram_sheet_def_t *sheet,
                                     uint8_t frame_index,
                                     retro_vram_cache_t *scratch_cache);

/**
 * Initialize composite and bind all parts with automatic scratch allocation.
 * One-call setup combining init + stride + bind all parts.
 *
 * @param actor         Actor to initialize
 * @param def           Composite definition
 * @param stride        Screen stride
 * @param sprite_caches Array of VRAM offsets, one per part (NULL entries = skip)
 * @param scratch_cache Cache allocator for scratch
 * @param sprite_width  Width of all parts in pixels (assumes uniform size)
 * @param sprite_height Height of all parts in pixels
 * @return              0 on success, -1 on error
 */
int retro_composite_init_with_cache(retro_composite_actor_t *actor,
                                     const retro_composite_def_t *def,
                                     uint16_t stride,
                                     const uint16_t *sprite_caches,
                                     retro_vram_cache_t *scratch_cache,
                                     uint8_t sprite_width,
                                     uint8_t sprite_height);

/*============================================================================
 * BATCH RENDERER INTEGRATION
 *============================================================================*/

/* Forward declaration */
struct retro_sprite_batch;

/**
 * Add all visible composite parts to a sprite batch for the specified page.
 * 
 * This integrates the composite actor with the optimized batch renderer,
 * which processes all sprites in 3 phases (restore ALL, save ALL, draw ALL)
 * to minimize VGA register switches.
 * 
 * Use this instead of retro_composite_restore() + retro_composite_render()
 * when other sprites are also using the batch system.
 * 
 * @param actor     Composite actor instance
 * @param page      Which page to add sprites for (0 or 1)
 * @param batch     Sprite batch to add parts to
 * @return          Number of parts added to batch
 */
uint8_t retro_composite_add_to_batch(retro_composite_actor_t *actor,
                                      uint8_t page,
                                      struct retro_sprite_batch *batch);

/**
 * Add a single composite part to a sprite batch with old/new VRAM tracking.
 *
 * Unlike retro_composite_add_to_batch() which uses the same VRAM address
 * for both restore and draw, this function takes a separately-calculated
 * new_vram address. This is essential for page-flipped scrolling where the
 * old VRAM (from 2 frames ago) differs from the new VRAM (current frame).
 *
 * Handles:
 * - Automatic flag calculation (RESTORE if bg_saved[page])
 * - Clip-split detection (restore with old clip, save/draw with new clip)
 * - State update (vram_addr, bg_saved, clip_top, clip_bottom)
 *
 * @param actor         Composite actor instance
 * @param part_index    Which part (0 to part_count-1)
 * @param batch         Sprite batch to add to
 * @param page          Current render page (0 or 1)
 * @param new_vram      New VRAM address (from calc_sprite_vram_ex)
 * @param x_offset      Sub-pixel X offset (0-3)
 * @param clip_top      Rows to skip at top (0 = no top clipping)
 * @param clip_bottom   Rows to skip at bottom (0 = no bottom clipping)
 */
void retro_composite_part_add_to_batch(retro_composite_actor_t *actor,
                                        uint8_t part_index,
                                        struct retro_sprite_batch *batch,
                                        uint8_t page,
                                        uint16_t new_vram,
                                        uint8_t x_offset,
                                        uint8_t clip_top,
                                        uint8_t clip_bottom);

/**
 * Restore a single composite part's background (part becoming invisible).
 *
 * Use when a part goes off-screen, the enemy dies, or becomes inactive.
 * Adds a BATCH_RESTORE entry if bg_saved[page], using the correct clip
 * values from when the background was saved. Clears bg_saved after restore.
 *
 * Safe to call even if part had no saved background (no-op).
 *
 * @param actor         Composite actor instance
 * @param part_index    Which part (0 to part_count-1)
 * @param batch         Sprite batch to add to
 * @param page          Current render page (0 or 1)
 */
void retro_composite_part_restore(retro_composite_actor_t *actor,
                                   uint8_t part_index,
                                   struct retro_sprite_batch *batch,
                                   uint8_t page);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_COMPOSITE_ACTOR_H */
