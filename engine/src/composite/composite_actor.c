/**
 * @file composite_actor.c
 * @brief Composite Actor System Implementation
 */

#include <retro/composite_actor.h>
#include <string.h>

#ifndef TEST_HOST
#include <retro/modex_blit.h>
#else
/* Stub declarations for host-side testing (no VGA hardware) */
static inline void modex_restore_bg_aligned_strided(uint16_t d, uint16_t s, uint16_t ds, uint16_t ss) {(void)d;(void)s;(void)ds;(void)ss;}
static inline void modex_save_bg_aligned_strided(uint16_t d, uint16_t s, uint16_t ds, uint16_t ss) {(void)d;(void)s;(void)ds;(void)ss;}
static inline void modex_sprite_blit_aligned_strided(uint16_t d, uint16_t s, uint16_t ds, uint16_t ss) {(void)d;(void)s;(void)ds;(void)ss;}
static inline void modex_sprite_blit_aligned_mirror_strided(uint16_t d, uint16_t s, uint16_t ds, uint16_t ss) {(void)d;(void)s;(void)ds;(void)ss;}
#endif

/*============================================================================
 * INTERNAL HELPERS
 *============================================================================*/

/** Get pixel size for a size enum */
static uint8_t get_part_pixels(uint8_t size_enum)
{
    switch (size_enum) {
        case VRAM_SIZE_4x4:  return 4;
        case VRAM_SIZE_8x8:  return 8;
        case VRAM_SIZE_16x16: return 16;
        default: return 16;
    }
}

/** Get VRAM bytes per frame for a part size (strided mode) */
static uint16_t get_part_vram_bytes(uint8_t size_enum)
{
    /* In strided mode: width_bytes × (height + 1 for mask row) */
    switch (size_enum) {
        case VRAM_SIZE_4x4:  return 1 * 5;   /* 1 byte × 5 rows */
        case VRAM_SIZE_8x8:  return 2 * 9;   /* 2 bytes × 9 rows */
        case VRAM_SIZE_16x16: return 4 * 17; /* 4 bytes × 17 rows */
        default: return 68;
    }
}

/** Swap two uint8_t values */
static void swap_u8(uint8_t *a, uint8_t *b)
{
    uint8_t tmp = *a;
    *a = *b;
    *b = tmp;
}

/** Sort render order by Y position + z_order (insertion sort, max 8 elements) */
static void sort_render_order(retro_composite_actor_t *actor)
{
    uint8_t i, j;
    const retro_composite_def_t *def = actor->def;
    int16_t key_y, cmp_y;
    uint8_t key_z, cmp_z;
    uint8_t count = actor->visible_count;
    
    /* Insertion sort - efficient for small arrays */
    for (i = 1; i < count; i++) {
        j = i;
        while (j > 0) {
            uint8_t idx_j = actor->render_order[j];
            uint8_t idx_jm1 = actor->render_order[j - 1];
            
            key_y = actor->world_y + def->parts[idx_j].offset_y;
            cmp_y = actor->world_y + def->parts[idx_jm1].offset_y;
            key_z = def->parts[idx_j].z_order;
            cmp_z = def->parts[idx_jm1].z_order;
            
            /* Sort by Y, then by z_order */
            if (key_y < cmp_y || (key_y == cmp_y && key_z < cmp_z)) {
                swap_u8(&actor->render_order[j], &actor->render_order[j - 1]);
                j--;
            } else {
                break;
            }
        }
    }
}

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

int retro_composite_init(retro_composite_actor_t *actor,
                         const retro_composite_def_t *def,
                         const retro_anim_set_t *anims)
{
    uint8_t i;
    
    if (!actor || !def || def->part_count > COMPOSITE_MAX_PARTS) {
        return -1;
    }
    
    /* Clear everything */
    memset(actor, 0, sizeof(retro_composite_actor_t));
    
    /* Set definitions */
    actor->def = def;
    actor->anims = anims;
    
    /* Initialize part instances from definitions */
    for (i = 0; i < def->part_count; i++) {
        const retro_part_def_t *part_def = &def->parts[i];
        retro_part_instance_t *part = &actor->parts[i];
        
        part->current_frame = 0;
        part->anim_timer = part_def->anim_speed;
        part->anim_dir = 1;  /* Forward */
        part->runtime_flags = 0;
        part->flip_flags = part_def->flags & (PART_FLAG_FLIP_H | PART_FLAG_FLIP_V);
        
        /* Initialize render order */
        actor->render_order[i] = i;
    }
    
    /* Set initial state */
    actor->state = COMPOSITE_STATE_HIDDEN;
    actor->was_visible = 0;
    actor->actor_flags = ACTOR_FLAG_ACTIVE;
    actor->screen_stride = 256;  /* Default to wide stride */
    
    /* Set default animation state */
    if (anims && anims->state_count > 0) {
        actor->anim_state = anims->default_state;
    }
    
    return 0;
}

void retro_composite_set_part_cache(retro_composite_actor_t *actor,
                                     uint8_t part_index,
                                     uint16_t sprite_cache,
                                     uint16_t scratch_addr)
{
    if (!actor || part_index >= actor->def->part_count) return;
    
    actor->parts[part_index].sprite_cache = sprite_cache;
    actor->parts[part_index].scratch_addr = scratch_addr;
}

void retro_composite_set_part_mirror(retro_composite_actor_t *actor,
                                      uint8_t part_index,
                                      uint16_t mirror_cache)
{
    if (!actor || part_index >= actor->def->part_count) return;
    
    actor->parts[part_index].sprite_mirror = mirror_cache;
}

void retro_composite_set_stride(retro_composite_actor_t *actor,
                                 uint16_t stride)
{
    if (actor) {
        actor->screen_stride = stride;
    }
}

/*============================================================================
 * POSITION AND MOVEMENT
 *============================================================================*/

void retro_composite_set_position(retro_composite_actor_t *actor,
                                   int16_t world_x, int16_t world_y)
{
    if (actor) {
        actor->world_x = world_x;
        actor->world_y = world_y;
    }
}

void retro_composite_move(retro_composite_actor_t *actor,
                           int16_t dx, int16_t dy)
{
    if (actor) {
        actor->world_x += dx;
        actor->world_y += dy;
    }
}

void retro_composite_set_velocity(retro_composite_actor_t *actor,
                                   int16_t vel_x, int16_t vel_y)
{
    if (actor) {
        actor->vel_x = vel_x;
        actor->vel_y = vel_y;
    }
}

void retro_composite_apply_velocity(retro_composite_actor_t *actor)
{
    if (actor) {
        actor->world_x += actor->vel_x;
        actor->world_y += actor->vel_y;
    }
}

/*============================================================================
 * MIRRORING AND FLIP
 *============================================================================*/

void retro_composite_set_flip(retro_composite_actor_t *actor,
                               uint8_t flip_h, uint8_t flip_v)
{
    if (!actor) return;
    
    if (flip_h) {
        actor->actor_flags |= ACTOR_FLAG_FLIP_H;
    } else {
        actor->actor_flags &= ~ACTOR_FLAG_FLIP_H;
    }
    
    if (flip_v) {
        actor->actor_flags |= ACTOR_FLAG_FLIP_V;
    } else {
        actor->actor_flags &= ~ACTOR_FLAG_FLIP_V;
    }
}

void retro_composite_set_part_flip(retro_composite_actor_t *actor,
                                    uint8_t part_index,
                                    uint8_t flip_flags)
{
    if (!actor || part_index >= actor->def->part_count) return;
    
    actor->parts[part_index].flip_flags = flip_flags & (PART_FLAG_FLIP_H | PART_FLAG_FLIP_V);
}

/*============================================================================
 * ANIMATION CONTROL
 *============================================================================*/

void retro_composite_set_state(retro_composite_actor_t *actor,
                                uint8_t state_index)
{
    uint8_t i;
    const retro_anim_state_def_t *state_def;
    
    if (!actor || !actor->anims) return;
    if (state_index >= actor->anims->state_count) return;
    if (state_index == actor->anim_state) return;  /* No change */
    
    actor->prev_anim_state = actor->anim_state;
    actor->anim_state = state_index;
    
    /* Apply new state to parts */
    state_def = &actor->anims->states[state_index];
    actor->anim_state_timer = state_def->duration;
    
    if (state_def->part_anims) {
        for (i = 0; i < actor->def->part_count; i++) {
            const retro_part_anim_t *pa = &state_def->part_anims[i];
            retro_part_instance_t *part = &actor->parts[i];
            
            /* Reset animation to start frame */
            part->current_frame = pa->start_frame;
            part->anim_timer = pa->speed > 0 ? pa->speed : actor->def->parts[i].anim_speed;
            part->anim_dir = 1;
            
            /* Apply state-specific flip flags */
            part->flip_flags = pa->flags & (PART_FLAG_FLIP_H | PART_FLAG_FLIP_V);
        }
    }
}

uint8_t retro_composite_get_state(const retro_composite_actor_t *actor)
{
    return actor ? actor->anim_state : 0;
}

void retro_composite_set_part_frame(retro_composite_actor_t *actor,
                                     uint8_t part_index,
                                     uint8_t frame)
{
    if (!actor || part_index >= actor->def->part_count) return;
    
    if (frame < actor->def->parts[part_index].frame_count) {
        actor->parts[part_index].current_frame = frame;
    }
}

void retro_composite_set_part_enabled(retro_composite_actor_t *actor,
                                       uint8_t part_index,
                                       uint8_t enabled)
{
    if (!actor || part_index >= actor->def->part_count) return;
    
    if (enabled) {
        actor->parts[part_index].runtime_flags &= ~PART_RT_DISABLED;
    } else {
        actor->parts[part_index].runtime_flags |= PART_RT_DISABLED;
    }
}

uint8_t retro_composite_is_part_enabled(const retro_composite_actor_t *actor,
                                         uint8_t part_index)
{
    if (!actor || part_index >= actor->def->part_count) return 0;
    return !(actor->parts[part_index].runtime_flags & PART_RT_DISABLED);
}

/*============================================================================
 * UPDATE
 *============================================================================*/

/** Update part animation */
static void update_part_animation(retro_composite_actor_t *actor, uint8_t part_index)
{
    retro_part_instance_t *part = &actor->parts[part_index];
    const retro_part_def_t *part_def = &actor->def->parts[part_index];
    const retro_part_anim_t *anim = NULL;
    uint8_t frame_count, flags, speed;
    
    /* Get animation parameters from state or part definition */
    if (actor->anims && actor->anim_state < actor->anims->state_count) {
        const retro_anim_state_def_t *state = &actor->anims->states[actor->anim_state];
        if (state->part_anims) {
            anim = &state->part_anims[part_index];
        }
    }
    
    if (anim && anim->frame_count > 0) {
        frame_count = anim->frame_count;
        flags = anim->flags | part_def->flags;
        speed = anim->speed > 0 ? anim->speed : part_def->anim_speed;
    } else {
        frame_count = part_def->frame_count;
        flags = part_def->flags;
        speed = part_def->anim_speed;
    }
    
    /* No animation if single frame or speed is 0 */
    if (frame_count <= 1 || speed == 0) return;
    
    /* Decrement timer */
    if (part->anim_timer > 0) {
        part->anim_timer--;
        return;
    }
    
    /* Reset timer */
    part->anim_timer = speed;
    
    /* Advance frame */
    if (flags & PART_FLAG_ANIM_PINGPONG) {
        /* Ping-pong animation */
        int8_t next = (int8_t)part->current_frame + part->anim_dir;
        uint8_t start = anim ? anim->start_frame : 0;
        
        if (next >= (int8_t)(start + frame_count)) {
            part->anim_dir = -1;
            next = start + frame_count - 2;
            if (next < (int8_t)start) next = start;
        } else if (next < (int8_t)start) {
            part->anim_dir = 1;
            next = start + 1;
            if (next >= (int8_t)(start + frame_count)) next = start;
        }
        part->current_frame = (uint8_t)next;
    } else if (flags & PART_FLAG_ANIM_LOOP) {
        /* Loop animation */
        uint8_t start = anim ? anim->start_frame : 0;
        part->current_frame++;
        if (part->current_frame >= start + frame_count) {
            part->current_frame = start;
        }
    } else {
        /* Play once */
        uint8_t start = anim ? anim->start_frame : 0;
        if (part->current_frame < start + frame_count - 1) {
            part->current_frame++;
        }
    }
}

uint8_t retro_composite_update(retro_composite_actor_t *actor,
                                const retro_viewport_t *viewport,
                                const retro_modex_tilemap_t *tilemap)
{
    uint8_t i;
    uint8_t result_mask = 0;
    int16_t screen_x, screen_y;
    int16_t part_screen_x, part_screen_y;
    int16_t part_offset_x, part_offset_y;
    uint8_t x_offset;
    uint8_t part_size;
    uint8_t visible_count = 0;
    const retro_composite_def_t *def;
    
    if (!actor || !viewport || !tilemap) return 0;
    
    def = actor->def;
    
    /* Calculate actor screen position */
    screen_x = actor->world_x - viewport->x;
    screen_y = actor->world_y - viewport->y;
    
    /* Check bounding box visibility */
    if (screen_x + def->bounding_width < 0 ||
        screen_x >= viewport->width ||
        screen_y + def->bounding_height < 0 ||
        screen_y >= viewport->height) {
        /* Actor fully off-screen */
        if (actor->state == COMPOSITE_STATE_VISIBLE) {
            actor->state = COMPOSITE_STATE_EXITING;
        } else {
            actor->state = COMPOSITE_STATE_HIDDEN;
        }
    } else {
        /* Actor on-screen */
        if (actor->state == COMPOSITE_STATE_HIDDEN) {
            actor->state = COMPOSITE_STATE_ENTERING;
        } else {
            actor->state = COMPOSITE_STATE_VISIBLE;
        }
    }
    
    /* Update animation state timer */
    if (actor->anims && actor->anim_state_timer > 0) {
        actor->anim_state_timer--;
        if (actor->anim_state_timer == 0) {
            const retro_anim_state_def_t *state = &actor->anims->states[actor->anim_state];
            if (state->next_state != actor->anim_state) {
                retro_composite_set_state(actor, state->next_state);
            }
        }
    }
    
    /* Update each part */
    for (i = 0; i < def->part_count; i++) {
        const retro_part_def_t *part_def = &def->parts[i];
        retro_part_instance_t *part = &actor->parts[i];
        
        /* Skip disabled parts */
        if (part->runtime_flags & PART_RT_DISABLED) {
            part->runtime_flags &= ~PART_RT_VISIBLE;
            continue;
        }
        
        /* Calculate part offset (handle actor-wide flip) */
        part_offset_x = part_def->offset_x;
        part_offset_y = part_def->offset_y;
        part_size = get_part_pixels(part_def->size);
        
        if (actor->actor_flags & ACTOR_FLAG_FLIP_H) {
            /* Mirror X offset around actor origin */
            part_offset_x = def->bounding_width - part_offset_x - part_size;
        }
        if (actor->actor_flags & ACTOR_FLAG_FLIP_V) {
            /* Mirror Y offset */
            part_offset_y = def->bounding_height - part_offset_y - part_size;
        }
        
        /* Calculate part screen position */
        part_screen_x = screen_x + part_offset_x;
        part_screen_y = screen_y + part_offset_y;
        
        /* Check part visibility */
        if (part_screen_x + part_size < 0 ||
            part_screen_x >= viewport->width ||
            part_screen_y + part_size < 0 ||
            part_screen_y >= viewport->height) {
            /* Part off-screen */
            part->runtime_flags &= ~PART_RT_VISIBLE;
            continue;
        }
        
        /* Part is visible */
        part->runtime_flags |= PART_RT_VISIBLE;
        result_mask |= (1 << i);
        
        /* Add to render order */
        actor->render_order[visible_count++] = i;
        
        /* Update animation */
        update_part_animation(actor, i);
        
        /* Save previous VRAM address */
        part->prev_vram_addr = part->vram_addr;
        
        /* Calculate new VRAM address */
        part->vram_addr = retro_modex_tilemap_calc_sprite_vram_screen(
            tilemap, part_screen_x, part_screen_y, &x_offset);
        
        /* Mark dirty if position changed */
        if (part->vram_addr != part->prev_vram_addr) {
            part->runtime_flags |= PART_RT_DIRTY;
        }
    }
    
    actor->visible_count = visible_count;
    
    /* Sort render order by Y + z_order */
    if (visible_count > 1) {
        sort_render_order(actor);
    }
    
    return result_mask;
}

/*============================================================================
 * RENDER
 *============================================================================*/

void retro_composite_restore(retro_composite_actor_t *actor)
{
    uint8_t i;
    uint16_t stride;
    
    if (!actor) return;
    
    stride = actor->screen_stride;
    
    /* Restore in REVERSE render order (bottom to top) */
    for (i = actor->visible_count; i > 0; i--) {
        uint8_t idx = actor->render_order[i - 1];
        retro_part_instance_t *part = &actor->parts[idx];
        
        /* Only restore if background was saved */
        if (part->runtime_flags & PART_RT_BG_SAVED) {
            modex_restore_bg_aligned_strided(part->prev_vram_addr, 
                                              part->scratch_addr,
                                              stride, stride);
            part->runtime_flags &= ~PART_RT_BG_SAVED;
        }
    }
}

void retro_composite_render(retro_composite_actor_t *actor,
                             const retro_modex_tilemap_t *tilemap)
{
    uint8_t i;
    uint8_t idx;
    uint16_t stride;
    uint16_t sprite_src;
    uint8_t use_mirror;
    const retro_part_def_t *part_def;
    retro_part_instance_t *part;
    uint16_t frame_offset;
    
    (void)tilemap;  /* VRAM addresses already calculated in update */
    
    if (!actor || actor->visible_count == 0) return;
    
    stride = actor->screen_stride;
    
    /* Render in Y-sorted order (top to bottom).
     * Parts should not overlap, so single-pass save+draw is fine. */
    for (i = 0; i < actor->visible_count; i++) {
        idx = actor->render_order[i];
        part = &actor->parts[idx];
        part_def = &actor->def->parts[idx];
        
        if (!(part->runtime_flags & PART_RT_VISIBLE)) continue;
        
        /* Save background */
        modex_save_bg_aligned_strided(part->vram_addr,
                                       part->scratch_addr,
                                       stride, stride);
        part->runtime_flags |= PART_RT_BG_SAVED;
        
        /* Determine if we need mirrored sprite */
        use_mirror = 0;
        if (actor->actor_flags & ACTOR_FLAG_FLIP_H) {
            use_mirror ^= 1;  /* Toggle if actor is flipped */
        }
        if (part->flip_flags & PART_FLAG_FLIP_H) {
            use_mirror ^= 1;  /* Toggle if part is flipped */
        }
        
        /* Calculate sprite frame VRAM offset */
        /* In strided mode, frames are spaced by get_part_vram_bytes() but
         * stored with screen_stride row spacing. For simplicity, assume
         * frames are stored consecutively with stride-based row layout.
         * frame_offset = frame * frame_spacing where frame_spacing depends on size */
        frame_offset = part->current_frame * 4;  /* 4 bytes horizontal spacing for 16x16 */
        
        if (use_mirror && part->sprite_mirror != 0) {
            sprite_src = part->sprite_mirror + frame_offset;
            modex_sprite_blit_aligned_mirror_strided(part->vram_addr,
                                                      sprite_src,
                                                      stride, stride);
        } else {
            sprite_src = part->sprite_cache + frame_offset;
            modex_sprite_blit_aligned_strided(part->vram_addr,
                                               sprite_src,
                                               stride, stride);
        }
    }
}

void retro_composite_commit(retro_composite_actor_t *actor)
{
    uint8_t i;
    
    if (!actor) return;
    
    /* Update was_visible */
    actor->was_visible = (actor->state == COMPOSITE_STATE_VISIBLE || actor->state == COMPOSITE_STATE_ENTERING);
    
    /* Clear dirty flags */
    for (i = 0; i < actor->def->part_count; i++) {
        actor->parts[i].runtime_flags &= ~PART_RT_DIRTY;
    }
}

/*============================================================================
 * PALETTE ANIMATION
 *============================================================================*/

void retro_composite_set_palette_cycle(retro_composite_actor_t *actor,
                                        uint8_t palette_base,
                                        uint8_t palette_len,
                                        uint8_t speed)
{
    if (!actor) return;
    
    actor->palette_base = palette_base;
    actor->palette_len = palette_len;
    actor->palette_cycle_speed = speed;
    actor->palette_cycle_timer = speed;
    
    if (speed > 0) {
        actor->actor_flags |= ACTOR_FLAG_PALETTE_ANIM;
    } else {
        actor->actor_flags &= ~ACTOR_FLAG_PALETTE_ANIM;
    }
}

void retro_composite_update_palette(retro_composite_actor_t *actor,
                                     const uint8_t *base_palette)
{
    /* Palette cycling implementation - shifts colors in the range */
    /* This would modify VGA DAC registers during VBLANK */
    /* For now, this is a stub - full implementation requires VGA port access */
    (void)actor;
    (void)base_palette;
}

/*============================================================================
 * UTILITY FUNCTIONS
 *============================================================================*/

uint8_t retro_composite_is_visible(const retro_composite_actor_t *actor,
                                    const retro_viewport_t *viewport)
{
    int16_t screen_x, screen_y;
    
    if (!actor || !viewport) return 0;
    
    screen_x = actor->world_x - viewport->x;
    screen_y = actor->world_y - viewport->y;
    
    return !(screen_x + actor->def->bounding_width < 0 ||
             screen_x >= viewport->width ||
             screen_y + actor->def->bounding_height < 0 ||
             screen_y >= viewport->height);
}

void retro_composite_get_screen_bounds(const retro_composite_actor_t *actor,
                                        int16_t cam_x, int16_t cam_y,
                                        int16_t *out_x, int16_t *out_y,
                                        int16_t *out_w, int16_t *out_h)
{
    if (!actor) return;
    
    if (out_x) *out_x = actor->world_x - cam_x;
    if (out_y) *out_y = actor->world_y - cam_y;
    if (out_w) *out_w = actor->def->bounding_width;
    if (out_h) *out_h = actor->def->bounding_height;
}

uint8_t retro_composite_part_size_pixels(uint8_t size_enum)
{
    return get_part_pixels(size_enum);
}

uint16_t retro_composite_get_frame_vram(const retro_composite_actor_t *actor,
                                         uint8_t part_index,
                                         uint8_t frame,
                                         uint8_t use_mirror)
{
    const retro_part_instance_t *part;
    uint16_t frame_offset;
    
    if (!actor || part_index >= actor->def->part_count) return 0;
    
    part = &actor->parts[part_index];
    frame_offset = frame * 4;  /* 4 bytes per frame horizontal spacing */
    
    if (use_mirror && part->sprite_mirror != 0) {
        return part->sprite_mirror + frame_offset;
    }
    return part->sprite_cache + frame_offset;
}
