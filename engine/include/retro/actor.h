/*
 * actor.h - Actor abstraction for sprites/entities
 * 
 * An actor is a game entity with:
 * - World position
 * - Visual representation (sprite)
 * - Visibility state relative to viewport
 */

#ifndef RETRO_ACTOR_H
#define RETRO_ACTOR_H

#include <stdint.h>
#include "viewport.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Actor visibility states
 */
typedef enum {
    ACTOR_HIDDEN = 0,       /* Not visible in viewport */
    ACTOR_VISIBLE = 1,      /* Currently visible in viewport */
    ACTOR_ENTERING = 2,     /* Just entered viewport this frame */
    ACTOR_EXITING = 3       /* Just exited viewport this frame */
} retro_actor_state_t;

/*
 * Actor coordinate mode
 * 
 * ACTOR_COORD_WORLD: Position is in world coordinates. 
 *   - Actor scrolls with the camera (like ground objects, tiles)
 *   - Screen position = world_position - camera_position
 *   - Used for: environmental objects, power-ups on ground, decorations
 *
 * ACTOR_COORD_SCREEN: Position is in screen coordinates.
 *   - Actor stays fixed on screen when camera scrolls
 *   - World position = screen_position + camera_position (calculated for VRAM)
 *   - Used for: player ship, enemies, bullets, pickups (standard shmup behavior)
 */
typedef enum {
    ACTOR_COORD_WORLD = 0,   /* Position is world coords, scrolls with camera */
    ACTOR_COORD_SCREEN = 1   /* Position is screen coords, fixed on screen */
} retro_actor_coord_mode_t;

/*
 * Actor structure
 */
typedef struct {
    /* Position (interpretation depends on coord_mode) */
    int16_t world_x;    /* World coords if COORD_WORLD, screen coords if COORD_SCREEN */
    int16_t world_y;
    
    /* Previous frame position (for movement detection) */
    int16_t prev_world_x;
    int16_t prev_world_y;
    
    /* Previous viewport scroll (for camera movement detection) */
    int16_t prev_viewport_x;
    int16_t prev_viewport_y;
    
    /* Sprite dimensions */
    uint8_t width;
    uint8_t height;
    
    /* Coordinate mode: ACTOR_COORD_WORLD or ACTOR_COORD_SCREEN */
    uint8_t coord_mode;
    
    /* Visibility state */
    retro_actor_state_t state;
    
    /* Previous visibility (was it visible last frame?) */
    uint8_t was_visible;
    
    /* Rendering info (VRAM address, etc) */
    uint16_t vram_addr;
    uint8_t x_offset;       /* Sub-byte offset for precise positioning */
    
    /* Sprite source index in cache */
    uint16_t sprite_index;
    
    /* Horizontal flip flag - when set, sprite is drawn mirrored.
     * Use for left/right facing sprites from a single source sprite.
     * The sprite_manager/blitter will automatically use the mirror blitter. */
    uint8_t flip_h;
    
    /* Is this actor active? */
    uint8_t active;
} retro_actor_t;

/*
 * Result of actor visibility update
 */
typedef enum {
    ACTOR_UPDATE_NONE = 0,          /* No action needed */
    ACTOR_UPDATE_DRAW = 1,          /* Save bg + draw (entering) */
    ACTOR_UPDATE_MOVE = 2,          /* Restore old + save new + draw (moved) */
    ACTOR_UPDATE_RESTORE = 3        /* Restore bg only (exiting) */
} retro_actor_update_t;

/*
 * Initialize an actor
 */
void retro_actor_init(retro_actor_t *actor,
                      int16_t x, int16_t y,
                      uint8_t width, uint8_t height,
                      uint16_t sprite_index);

/*
 * Set actor position
 */
void retro_actor_set_position(retro_actor_t *actor, int16_t x, int16_t y);

/*
 * Move actor by delta
 */
void retro_actor_move(retro_actor_t *actor, int16_t dx, int16_t dy);

/*
 * Get actor bounding rect
 */
void retro_actor_get_rect(const retro_actor_t *actor, retro_rect_t *rect);

/*
 * Update actor visibility state based on viewport.
 * Call this once per frame per actor.
 * 
 * Returns what rendering action is needed (if any).
 * 
 * State transitions:
 *   HIDDEN + in viewport  -> ENTERING (need DRAW)
 *   VISIBLE + in viewport + moved -> VISIBLE (need MOVE)
 *   VISIBLE + in viewport + !moved -> VISIBLE (need NONE)
 *   VISIBLE + !in viewport -> EXITING (need RESTORE)
 *   HIDDEN + !in viewport -> HIDDEN (need NONE)
 */
retro_actor_update_t retro_actor_update_visibility(retro_actor_t *actor,
                                                    const retro_viewport_t *viewport);

/*
 * Extended visibility update that also detects camera scroll.
 * Use this when sprites need to track camera movement (not just actor movement).
 * 
 * @param actor     The actor to update
 * @param viewport  Current viewport (for visibility test)
 * @param new_vram  New VRAM address for this frame (for camera scroll detection)
 * 
 * If new_vram differs from actor->vram_addr and actor was visible,
 * this returns ACTOR_UPDATE_MOVE even if the actor didn't move in world coords.
 */
retro_actor_update_t retro_actor_update_visibility_ex(retro_actor_t *actor,
                                                       const retro_viewport_t *viewport,
                                                       uint16_t new_vram);

/*
 * Commit actor state after rendering.
 * Call this after the rendering action has been performed.
 * Updates prev_world_x/y and finalizes state.
 */
void retro_actor_commit(retro_actor_t *actor);

/*
 * Commit actor state with viewport tracking.
 * Same as retro_actor_commit but also saves the viewport position
 * for camera scroll detection in subsequent frames.
 * Use this variant when using retro_actor_update_visibility_ex().
 */
void retro_actor_commit_ex(retro_actor_t *actor, const retro_viewport_t *viewport);

/*
 * Check if actor moved since last commit
 */
int retro_actor_moved(const retro_actor_t *actor);

/*
 * Get horizontal movement direction since last commit.
 * Returns: -1 (moved left), 0 (no horizontal movement), +1 (moved right)
 * 
 * This checks ACTUAL position change (after clamping/collision), not input.
 * Useful for ship tilt animations, character lean effects, etc.
 * 
 * Example:
 *   // Move with clamping
 *   retro_actor_move_clamped(&actor, dx, dy, 0, 0, max_x, max_y);
 *   
 *   // Set visual based on actual movement
 *   int8_t dir = retro_actor_get_move_dir_x(&actor);
 *   if (dir < 0) sprite = SHIP_BANK_LEFT;
 *   else if (dir > 0) sprite = SHIP_BANK_RIGHT;
 *   else sprite = SHIP_LEVEL;
 */
int8_t retro_actor_get_move_dir_x(const retro_actor_t *actor);

/*
 * Get vertical movement direction since last commit.
 * Returns: -1 (moved up), 0 (no vertical movement), +1 (moved down)
 */
int8_t retro_actor_get_move_dir_y(const retro_actor_t *actor);

/*
 * Move actor with boundary clamping.
 * Applies delta then clamps to bounds. Use with get_move_dir_x/y to detect
 * actual movement (which may be zero if already at boundary).
 * 
 * @param actor   The actor to move
 * @param dx      Horizontal delta (can be negative)
 * @param dy      Vertical delta (can be negative)
 * @param min_x   Left boundary (inclusive)
 * @param min_y   Top boundary (inclusive)
 * @param max_x   Right boundary (exclusive, actor.x + width <= max_x)
 * @param max_y   Bottom boundary (exclusive, actor.y + height <= max_y)
 */
void retro_actor_move_clamped(retro_actor_t *actor, int16_t dx, int16_t dy,
                              int16_t min_x, int16_t min_y,
                              int16_t max_x, int16_t max_y);

/*
 * Get effective world position for VRAM calculation.
 * 
 * For ACTOR_COORD_WORLD: returns world_x, world_y directly
 * For ACTOR_COORD_SCREEN: returns screen_pos + viewport_pos
 * 
 * This is the position to pass to retro_modex_tilemap_calc_sprite_vram().
 */
void retro_actor_get_world_pos(const retro_actor_t *actor,
                               const retro_viewport_t *viewport,
                               int16_t *out_x, int16_t *out_y);

/*
 * Set actor coordinate mode.
 * 
 * @param actor  The actor to configure
 * @param mode   ACTOR_COORD_WORLD or ACTOR_COORD_SCREEN
 * 
 * ACTOR_COORD_SCREEN is standard for shmups (player, enemies, bullets).
 * ACTOR_COORD_WORLD is for objects that scroll with background.
 */
void retro_actor_set_coord_mode(retro_actor_t *actor, retro_actor_coord_mode_t mode);

/*
 * Set actor horizontal flip state.
 * 
 * @param actor   The actor to configure
 * @param flip_h  Non-zero to draw sprite mirrored horizontally
 * 
 * When flip_h is set, the sprite manager uses a mirror blitter to render
 * the sprite flipped left-to-right. This saves VRAM cache space by storing
 * only one direction (e.g., right-facing) and mirroring at render time.
 * 
 * Example: A tilted ship sprite can be stored once and mirrored for the
 * opposite tilt direction.
 */
void retro_actor_set_flip_h(retro_actor_t *actor, uint8_t flip_h);

/*
 * Get actor horizontal flip state.
 */
uint8_t retro_actor_get_flip_h(const retro_actor_t *actor);

/*
 * Debug: get state name as string
 */
const char* retro_actor_state_name(retro_actor_state_t state);
const char* retro_actor_update_name(retro_actor_update_t update);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_ACTOR_H */
