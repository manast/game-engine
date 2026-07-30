/*
 * actor.c - Actor implementation
 */

#include "retro/actor.h"

void retro_actor_init(retro_actor_t *actor,
                      int16_t x, int16_t y,
                      uint8_t width, uint8_t height,
                      uint16_t sprite_index)
{
    uint8_t i;
    
    actor->world_x = x;
    actor->world_y = y;
    actor->prev_world_x = x;
    actor->prev_world_y = y;
    actor->prev_viewport_x = 0;
    actor->prev_viewport_y = 0;
    actor->width = width;
    actor->height = height;
    actor->coord_mode = ACTOR_COORD_WORLD;  /* Default: world coordinates */
    actor->state = ACTOR_HIDDEN;
    actor->was_visible = 0;
    
    /* Initialize per-page state */
    for (i = 0; i < ACTOR_NUM_PAGES; i++) {
        actor->vram_addr[i] = 0;
        actor->scratch_addr[i] = 0;
        actor->bg_saved[i] = 0;
    }
    
    actor->x_offset = 0;
    actor->sprite_index = sprite_index;
    actor->flip_h = 0;  /* Default: no horizontal flip */
    
    /* Initialize tilt animation state */
    actor->tilt.tilt_target = 0;
    actor->tilt.tilt_visual = 0;
    actor->tilt.frame_timer = 0;
    actor->tilt.step_delay = 3;  /* Default: 3 frames between steps */
    
    /* No animation by default */
    actor->anim = 0;  /* NULL */
    
    actor->active = 1;
}

void retro_actor_set_position(retro_actor_t *actor, int16_t x, int16_t y)
{
    actor->world_x = x;
    actor->world_y = y;
}

void retro_actor_move(retro_actor_t *actor, int16_t dx, int16_t dy)
{
    actor->world_x += dx;
    actor->world_y += dy;
}

void retro_actor_get_rect(const retro_actor_t *actor, retro_rect_t *rect)
{
    /* For COORD_SCREEN mode, world_x/y ARE screen coordinates.
     * The visibility check still works because retro_viewport_intersects
     * compares screen-space coordinates anyway (rect.x/y - viewport.x/y).
     * We return world_x/y directly - the viewport functions handle it. */
    rect->x = actor->world_x;
    rect->y = actor->world_y;
    rect->width = actor->width;
    rect->height = actor->height;
}

int retro_actor_moved(const retro_actor_t *actor)
{
    return (actor->world_x != actor->prev_world_x ||
            actor->world_y != actor->prev_world_y);
}

int8_t retro_actor_get_move_dir_x(const retro_actor_t *actor)
{
    if (actor->world_x < actor->prev_world_x) return -1;
    if (actor->world_x > actor->prev_world_x) return 1;
    return 0;
}

int8_t retro_actor_get_move_dir_y(const retro_actor_t *actor)
{
    if (actor->world_y < actor->prev_world_y) return -1;
    if (actor->world_y > actor->prev_world_y) return 1;
    return 0;
}

void retro_actor_move_clamped(retro_actor_t *actor, int16_t dx, int16_t dy,
                              int16_t min_x, int16_t min_y,
                              int16_t max_x, int16_t max_y)
{
    int16_t new_x = actor->world_x + dx;
    int16_t new_y = actor->world_y + dy;
    
    /* Clamp to boundaries (max is exclusive: actor fits within) */
    int16_t max_actor_x = max_x - actor->width;
    int16_t max_actor_y = max_y - actor->height;
    
    if (new_x < min_x) new_x = min_x;
    if (new_x > max_actor_x) new_x = max_actor_x;
    if (new_y < min_y) new_y = min_y;
    if (new_y > max_actor_y) new_y = max_actor_y;
    
    actor->world_x = new_x;
    actor->world_y = new_y;
}

retro_actor_update_t retro_actor_update_visibility(retro_actor_t *actor,
                                                    const retro_viewport_t *viewport)
{
    retro_rect_t rect;
    int in_viewport;
    int moved;
    
    if (!actor->active) {
        return ACTOR_UPDATE_NONE;
    }
    
    /* Get actor bounding rect */
    retro_actor_get_rect(actor, &rect);
    
    /* Check viewport intersection */
    in_viewport = retro_viewport_intersects(viewport, &rect);
    
    /* Check if actor moved this frame */
    moved = retro_actor_moved(actor);
    
    /*
     * State machine:
     * 
     * was_visible=0 + in_viewport=0  -> HIDDEN, no action
     * was_visible=0 + in_viewport=1  -> ENTERING, need DRAW
     * was_visible=1 + in_viewport=1 + moved=0 -> VISIBLE, no action
     * was_visible=1 + in_viewport=1 + moved=1 -> VISIBLE, need MOVE
     * was_visible=1 + in_viewport=0  -> EXITING, need RESTORE
     */
    
    if (!in_viewport) {
        if (actor->was_visible) {
            /* Was visible, now outside - needs restore */
            actor->state = ACTOR_EXITING;
            return ACTOR_UPDATE_RESTORE;
        } else {
            /* Already hidden, stays hidden */
            actor->state = ACTOR_HIDDEN;
            return ACTOR_UPDATE_NONE;
        }
    } else {
        /* In viewport */
        if (!actor->was_visible) {
            /* Just entered viewport */
            actor->state = ACTOR_ENTERING;
            return ACTOR_UPDATE_DRAW;
        } else if (moved) {
            /* Already visible but moved */
            actor->state = ACTOR_VISIBLE;
            return ACTOR_UPDATE_MOVE;
        } else {
            /* Already visible, didn't move */
            actor->state = ACTOR_VISIBLE;
            return ACTOR_UPDATE_NONE;
        }
    }
}

retro_actor_update_t retro_actor_update_visibility_ex(retro_actor_t *actor,
                                                       const retro_viewport_t *viewport,
                                                       uint16_t new_vram)
{
    retro_rect_t rect;
    int in_viewport;
    int moved;
    int camera_scrolled;
    
    if (!actor->active) {
        return ACTOR_UPDATE_NONE;
    }
    
    /* Get actor bounding rect */
    retro_actor_get_rect(actor, &rect);
    
    /* Check viewport intersection - depends on coordinate mode */
    if (actor->coord_mode == ACTOR_COORD_SCREEN) {
        /* SCREEN mode: rect coords are screen-relative (0 to width/height).
         * Actor is visible if it overlaps the screen area (0,0,width,height).
         * This is different from WORLD mode where we check against vp->x,y. */
        in_viewport = !(rect.x + rect.width <= 0 ||
                        rect.x >= (int16_t)viewport->width ||
                        rect.y + rect.height <= 0 ||
                        rect.y >= (int16_t)viewport->height);
    } else {
        /* WORLD mode: use standard viewport intersection check */
        in_viewport = retro_viewport_intersects(viewport, &rect);
    }
    
    /* Check if actor moved in world coordinates */
    moved = retro_actor_moved(actor);
    
    /* Check if camera scrolled (viewport position changed).
     * This is essential for Mode X because:
     * - Horizontal scroll changes VRAM address (circular buffer)
     * - Vertical scroll changes which VRAM row displays at which screen row
     */
    camera_scrolled = (viewport->x != actor->prev_viewport_x ||
                       viewport->y != actor->prev_viewport_y);
    
    /*
     * State machine with camera scroll detection.
     * 
     * KEY INSIGHT for COORD_SCREEN mode with vertical scrolling:
     * When camera scrolls vertically, the same screen Y position requires
     * a different VRAM row (circular buffer). The OLD VRAM address now
     * displays at a DIFFERENT screen position. So:
     * - We CANNOT restore old VRAM (wrong screen location)
     * - We MUST save new background at new VRAM
     * - Tile streaming handles cleanup of old VRAM location
     * 
     * For this to work, caller must check if new_vram != old_vram.
     * If VRAM changed: skip restore, just save+draw.
     */
    
    if (!in_viewport) {
        if (actor->was_visible) {
            actor->state = ACTOR_EXITING;
            return ACTOR_UPDATE_RESTORE;
        } else {
            actor->state = ACTOR_HIDDEN;
            return ACTOR_UPDATE_NONE;
        }
    } else {
        /* In viewport */
        if (!actor->was_visible) {
            actor->state = ACTOR_ENTERING;
            return ACTOR_UPDATE_DRAW;
        } else if (moved || camera_scrolled) {
            /* Actor or camera moved - caller should check VRAM address change
             * to decide whether to restore or not. */
            actor->state = ACTOR_VISIBLE;
            return ACTOR_UPDATE_MOVE;
        } else {
            /* Visible, nothing changed */
            actor->state = ACTOR_VISIBLE;
            return ACTOR_UPDATE_NONE;
        }
    }
}

void retro_actor_commit(retro_actor_t *actor)
{
    /* Update was_visible based on final state */
    actor->was_visible = (actor->state == ACTOR_VISIBLE || 
                          actor->state == ACTOR_ENTERING);
    
    /* Finalize state (ENTERING -> VISIBLE, EXITING -> HIDDEN) */
    if (actor->state == ACTOR_ENTERING) {
        actor->state = ACTOR_VISIBLE;
    } else if (actor->state == ACTOR_EXITING) {
        actor->state = ACTOR_HIDDEN;
    }
    
    /* Update previous position */
    actor->prev_world_x = actor->world_x;
    actor->prev_world_y = actor->world_y;
}

void retro_actor_commit_ex(retro_actor_t *actor, const retro_viewport_t *viewport)
{
    /* Do normal commit */
    retro_actor_commit(actor);
    
    /* Also save viewport position for camera scroll detection */
    actor->prev_viewport_x = viewport->x;
    actor->prev_viewport_y = viewport->y;
}

const char* retro_actor_state_name(retro_actor_state_t state)
{
    switch (state) {
        case ACTOR_HIDDEN: return "HIDDEN";
        case ACTOR_VISIBLE: return "VISIBLE";
        case ACTOR_ENTERING: return "ENTERING";
        case ACTOR_EXITING: return "EXITING";
        default: return "UNKNOWN";
    }
}

const char* retro_actor_update_name(retro_actor_update_t update)
{
    switch (update) {
        case ACTOR_UPDATE_NONE: return "NONE";
        case ACTOR_UPDATE_DRAW: return "DRAW";
        case ACTOR_UPDATE_MOVE: return "MOVE";
        case ACTOR_UPDATE_RESTORE: return "RESTORE";
        default: return "UNKNOWN";
    }
}

void retro_actor_get_world_pos(const retro_actor_t *actor,
                               const retro_viewport_t *viewport,
                               int16_t *out_x, int16_t *out_y)
{
    if (actor->coord_mode == ACTOR_COORD_SCREEN) {
        /* Screen-relative: world pos = screen pos + camera pos */
        *out_x = actor->world_x + viewport->x;
        *out_y = actor->world_y + viewport->y;
    } else {
        /* World coordinates: use directly */
        *out_x = actor->world_x;
        *out_y = actor->world_y;
    }
}

void retro_actor_set_coord_mode(retro_actor_t *actor, retro_actor_coord_mode_t mode)
{
    actor->coord_mode = (uint8_t)mode;
}

void retro_actor_set_flip_h(retro_actor_t *actor, uint8_t flip_h)
{
    actor->flip_h = flip_h;
}

uint8_t retro_actor_get_flip_h(const retro_actor_t *actor)
{
    return actor->flip_h;
}

/* ============================================================================
 * TILT ANIMATION
 * ============================================================================ */

void retro_actor_tilt_init(retro_actor_tilt_t *tilt, uint8_t step_delay)
{
    tilt->tilt_target = 0;
    tilt->tilt_visual = 0;
    tilt->frame_timer = 0;
    tilt->step_delay = step_delay;
}

void retro_actor_tilt_update(retro_actor_tilt_t *tilt)
{
    /* Count down frame timer */
    if (tilt->frame_timer > 0) {
        tilt->frame_timer--;
        return;
    }
    
    /* Time to step toward target */
    if (tilt->tilt_visual < tilt->tilt_target) {
        tilt->tilt_visual++;
        tilt->frame_timer = tilt->step_delay;
    } else if (tilt->tilt_visual > tilt->tilt_target) {
        tilt->tilt_visual--;
        tilt->frame_timer = tilt->step_delay;
    }
    /* If visual == target, nothing to do */
}

void retro_actor_tilt_set_target(retro_actor_tilt_t *tilt, int8_t direction, int8_t magnitude)
{
    tilt->tilt_target = direction * magnitude;
}

/* ============================================================================
 * SPRITE ANIMATION
 * ============================================================================ */

void retro_actor_set_animation(retro_actor_t *actor, retro_anim_player_t *anim)
{
    actor->anim = anim;
    
    /* If attaching an animation, sync sprite_index to current frame */
    if (anim) {
        actor->sprite_index = retro_anim_player_get_frame(anim);
    }
}

int retro_actor_update_animation(retro_actor_t *actor)
{
    if (!actor->anim) {
        return 0;  /* No animation attached */
    }
    
    /* Update the animation player */
    retro_anim_player_update(actor->anim);
    
    /* Check if frame changed and update sprite_index */
    if (retro_anim_player_frame_changed(actor->anim)) {
        actor->sprite_index = retro_anim_player_get_frame(actor->anim);
        return 1;
    }
    
    return 0;
}

uint16_t retro_actor_get_sprite_frame(const retro_actor_t *actor)
{
    if (actor->anim) {
        return retro_anim_player_get_frame(actor->anim);
    }
    return actor->sprite_index;
}

int retro_actor_has_animation(const retro_actor_t *actor)
{
    return actor->anim != 0;
}
