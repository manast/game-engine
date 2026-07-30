/**
 * @file composite_actor.c
 * @brief Composite Actor System Implementation
 */

#include <retro/composite_actor.h>
#include <retro/sprite_batch.h>
#include <string.h>

#ifndef TEST_HOST
#include <retro/modex_sprite_blit.h>
#else
/* Stub declarations for host-side testing (no VGA hardware) */
static inline void modex_restore_bg_aligned_strided(uint16_t d, uint16_t s, uint16_t ds, uint16_t ss) {(void)d;(void)s;(void)ds;(void)ss;}
static inline void modex_save_bg_aligned_strided(uint16_t d, uint16_t s, uint16_t ds, uint16_t ss) {(void)d;(void)s;(void)ds;(void)ss;}
static inline void modex_sprite_blit_aligned_strided(uint16_t d, uint16_t s, uint16_t ds, uint16_t ss) {(void)d;(void)s;(void)ds;(void)ss;}
static inline void modex_sprite_blit_aligned_mirror_strided(uint16_t d, uint16_t s, uint16_t ds, uint16_t ss) {(void)d;(void)s;(void)ds;(void)ss;}
static inline void modex_set_plane_read_write(uint8_t p) {(void)p;}
static inline void modex_restore_all_planes(void) { }
static inline void modex_save_bg_plane(uint16_t d, uint16_t s, uint16_t ds) {(void)d;(void)s;(void)ds;}
static inline void modex_restore_bg_plane(uint16_t d, uint16_t s, uint16_t ds) {(void)d;(void)s;(void)ds;}
static inline void modex_sprite_blit_plane_color0_strided(uint16_t d, uint16_t s, uint16_t ds, uint16_t ss, uint16_t xo, uint16_t p) {(void)d;(void)s;(void)ds;(void)ss;(void)xo;(void)p;}

/* Stub sprite batch functions for host testing */
static int test_batch_add_vram(retro_sprite_batch_t *batch,
                               uint16_t old_vram, uint16_t new_vram,
                               uint16_t scratch, uint16_t sprite_cache,
                               uint8_t sprite_type, uint8_t x_offset,
                               uint8_t flags)
{
    retro_sprite_batch_entry_t *entry;

    if (!batch || batch->count >= batch->capacity) return 0;

    entry = &batch->entries[batch->count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->scratch = scratch;
    entry->sprite_cache = sprite_cache;
    entry->flags = flags;
    entry->sprite_type = sprite_type;
    entry->x_offset = x_offset;
    return 1;
}

int retro_sprite_batch_add(retro_sprite_batch_t *batch,
                            uint16_t old_vram, uint16_t new_vram,
                            uint16_t scratch, uint16_t sprite_cache,
                            uint8_t flags) {
    return test_batch_add_vram(batch, old_vram, new_vram, scratch,
                               sprite_cache, SPRITE_TYPE_NORMAL, 0, flags);
}
int retro_sprite_batch_add_mirror(retro_sprite_batch_t *batch,
                                   uint16_t old_vram, uint16_t new_vram,
                                   uint16_t scratch, uint16_t sprite_cache,
                                   uint8_t flags) {
    return test_batch_add_vram(batch, old_vram, new_vram, scratch,
                               sprite_cache, SPRITE_TYPE_MIRROR, 0, flags);
}
int retro_sprite_batch_add_opaque(retro_sprite_batch_t *batch,
                                   uint16_t old_vram, uint16_t new_vram,
                                   uint16_t scratch, uint16_t sprite_cache,
                                   uint8_t x_offset, uint8_t flags) {
    return test_batch_add_vram(batch, old_vram, new_vram, scratch,
                               sprite_cache, SPRITE_TYPE_OPAQUE,
                               x_offset & 3, flags);
}
int retro_sprite_batch_add_color0_precise(retro_sprite_batch_t *batch,
                            uint16_t old_vram, uint16_t new_vram,
                            uint16_t scratch, uint16_t sprite_cache,
                            uint8_t x_offset, uint8_t flags) {
    return test_batch_add_vram(batch, old_vram, new_vram, scratch,
                               sprite_cache, SPRITE_TYPE_COLOR0_PRECISE,
                               x_offset & 3, flags);
}
int retro_sprite_batch_add_ram(retro_sprite_batch_t *batch,
                                uint16_t old_vram, uint16_t new_vram,
                                uint8_t RETRO_FAR *background_ram,
                                uint8_t RETRO_FAR *sprite_ram,
                                uint8_t x_offset, uint8_t flags) {
    (void)batch; (void)old_vram; (void)new_vram; (void)background_ram;
    (void)sprite_ram; (void)x_offset; (void)flags;
    return 1;
}
int retro_sprite_batch_add_ram_clipped(retro_sprite_batch_t *batch,
                                uint16_t old_vram, uint16_t new_vram,
                                uint8_t RETRO_FAR *background_ram,
                                uint8_t RETRO_FAR *sprite_ram,
                                uint8_t x_offset, uint8_t flags,
                                uint8_t clip_top, uint8_t clip_bottom) {
    (void)batch; (void)old_vram; (void)new_vram; (void)background_ram; (void)sprite_ram;
    (void)x_offset; (void)flags; (void)clip_top; (void)clip_bottom;
    return 1;
}
int retro_sprite_batch_add_ram_offsets(retro_sprite_batch_t *batch,
                                uint16_t old_vram, uint16_t new_vram,
                                uint8_t RETRO_FAR *background_ram,
                                uint8_t RETRO_FAR *sprite_ram,
                                uint8_t old_x_offset, uint8_t x_offset,
                                uint8_t flags) {
    (void)batch; (void)old_vram; (void)new_vram; (void)background_ram;
    (void)sprite_ram; (void)old_x_offset; (void)x_offset; (void)flags;
    return 1;
}
int retro_sprite_batch_add_ram_clipped_offsets(retro_sprite_batch_t *batch,
                                uint16_t old_vram, uint16_t new_vram,
                                uint8_t RETRO_FAR *background_ram,
                                uint8_t RETRO_FAR *sprite_ram,
                                uint8_t old_x_offset, uint8_t x_offset,
                                uint8_t flags, uint8_t clip_top,
                                uint8_t clip_bottom) {
    (void)batch; (void)old_vram; (void)new_vram; (void)background_ram;
    (void)sprite_ram; (void)old_x_offset; (void)x_offset; (void)flags;
    (void)clip_top; (void)clip_bottom;
    return 1;
}
int retro_sprite_batch_add_ram_vram_bg_offsets(retro_sprite_batch_t *batch,
                                uint16_t old_vram, uint16_t new_vram,
                                uint16_t background_vram,
                                uint8_t RETRO_FAR *sprite_ram,
                                uint8_t old_x_offset, uint8_t x_offset,
                                uint8_t flags) {
    (void)batch; (void)old_vram; (void)new_vram; (void)background_vram;
    (void)sprite_ram; (void)old_x_offset; (void)x_offset; (void)flags;
    return 1;
}
int retro_sprite_batch_add_ram_vram_bg_clipped_offsets(
                                retro_sprite_batch_t *batch,
                                uint16_t old_vram, uint16_t new_vram,
                                uint16_t background_vram,
                                uint8_t RETRO_FAR *sprite_ram,
                                uint8_t old_x_offset, uint8_t x_offset,
                                uint8_t flags, uint8_t clip_top,
                                uint8_t clip_bottom) {
    retro_sprite_batch_entry_ram_t *entry;

    if (!batch || !batch->ram_entries ||
        batch->ram_count >= batch->ram_capacity) return 0;

    entry = &batch->ram_entries[batch->ram_count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->background_ram = NULL;
    entry->sprite_ram = sprite_ram;
    entry->background_vram = background_vram;
    entry->flags = flags;
    entry->old_x_offset = old_x_offset & 3;
    entry->x_offset = x_offset & 3;
    entry->clip_top = clip_top;
    entry->clip_bottom = clip_bottom;
    return 1;
}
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

/** Get VRAM bytes per frame for a part size (strided mode).
 * 
 * In strided mode, sprites are stored with interleaved mask/pixel columns:
 *   Each column is 5 bytes: [mask][p0][p1][p2][p3]
 *   16×16 sprite = 4 columns × 5 bytes = 20 bytes per frame
 */
static uint16_t get_part_vram_bytes(uint8_t size_enum)
{
    /* Strided mode: columns × 5 bytes per column */
    switch (size_enum) {
        case VRAM_SIZE_4x4:  return 1 * 5;   /* 1 column × 5 bytes */
        case VRAM_SIZE_8x8:  return 2 * 5;   /* 2 columns × 5 bytes = 10 */
        case VRAM_SIZE_16x16: return 4 * 5;  /* 4 columns × 5 bytes = 20 */
        default: return 20;
    }
}

/** Get VRAM bytes per frame for COLOR0 sprites (no mask).
 * 
 * COLOR0 sprites have NO mask byte, just pixel data:
 *   Each column is 4 bytes: [p0][p1][p2][p3]
 *   16×16 sprite = 4 columns × 4 bytes = 16 bytes per frame
 */
static uint16_t get_part_vram_bytes_color0(uint8_t size_enum)
{
    /* COLOR0 mode: columns × 4 bytes per column (no mask) */
    switch (size_enum) {
        case VRAM_SIZE_4x4:  return 1 * 4;   /* 1 column × 4 bytes */
        case VRAM_SIZE_8x8:  return 2 * 4;   /* 2 columns × 4 bytes = 8 */
        case VRAM_SIZE_16x16: return 4 * 4;  /* 4 columns × 4 bytes = 16 */
        default: return 16;
    }
}

/** Get RAM bytes per frame for COLOR0 sprites (strided format).
 * 
 * RAM sprites use strided format: 16 bytes per row × 16 rows = 256 bytes per frame
 * for 16×16 sprites.
 */
static uint16_t get_part_ram_bytes_color0(uint8_t size_enum)
{
    /* RAM sprites use strided format: 16 bytes/row × height */
    switch (size_enum) {
        case VRAM_SIZE_4x4:  return 16 * 4;    /* 16 bytes/row × 4 rows = 64 */
        case VRAM_SIZE_8x8:  return 16 * 8;    /* 16 bytes/row × 8 rows = 128 */
        case VRAM_SIZE_16x16: return 16 * 16;  /* 16 bytes/row × 16 rows = 256 */
        default: return 256;
    }
}

static int add_ram_part_to_batch(retro_sprite_batch_t *batch,
                                 retro_part_instance_t *part,
                                 uint8_t page,
                                 uint16_t old_vram,
                                 uint16_t new_vram,
                                 uint8_t RETRO_FAR *sprite_ram,
                                 uint8_t old_x_offset,
                                 uint8_t x_offset,
                                 uint8_t flags,
                                 uint8_t clip_top,
                                 uint8_t clip_bottom)
{
    if (!part->background_ram[page]) {
        if (clip_top > 0 || clip_bottom > 0) {
            return retro_sprite_batch_add_ram_vram_bg_clipped_offsets(
                batch, old_vram, new_vram, part->scratch_addr[page],
                sprite_ram, old_x_offset, x_offset, flags,
                clip_top, clip_bottom);
        }
        return retro_sprite_batch_add_ram_vram_bg_offsets(
            batch, old_vram, new_vram, part->scratch_addr[page],
            sprite_ram, old_x_offset, x_offset, flags);
    }

    if (clip_top > 0 || clip_bottom > 0) {
        return retro_sprite_batch_add_ram_clipped_offsets(
            batch, old_vram, new_vram, part->background_ram[page],
            sprite_ram, old_x_offset, x_offset, flags,
            clip_top, clip_bottom);
    }
    return retro_sprite_batch_add_ram_offsets(
        batch, old_vram, new_vram, part->background_ram[page],
        sprite_ram, old_x_offset, x_offset, flags);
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
        part->scratch_addr[0] = 0xFFFFu;
        part->scratch_addr[1] = 0xFFFFu;
        
        /* Initialize render order */
        actor->render_order[i] = i;
    }
    
    /* Set initial state */
    actor->state = COMPOSITE_STATE_HIDDEN;
    actor->was_visible = 0;
    actor->coord_mode = ACTOR_COORD_WORLD;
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
                                     uint16_t scratch_addr0,
                                     uint16_t scratch_addr1)
{
    if (!actor || part_index >= actor->def->part_count) return;
    
    actor->parts[part_index].sprite_cache = sprite_cache;
    actor->parts[part_index].sprite_ram = NULL;  /* Clear RAM pointer when using VRAM cache */
    actor->parts[part_index].scratch_addr[0] = scratch_addr0;
    actor->parts[part_index].scratch_addr[1] = scratch_addr1;
    actor->parts[part_index].background_ram[0] = NULL;
    actor->parts[part_index].background_ram[1] = NULL;
}

void retro_composite_set_part_ram(retro_composite_actor_t *actor,
                                   uint8_t part_index,
                                   uint8_t RETRO_FAR *sprite_ram,
                                   uint8_t RETRO_FAR *background_page0,
                                   uint8_t RETRO_FAR *background_page1)
{
    if (!actor || part_index >= actor->def->part_count) return;

    actor->parts[part_index].sprite_ram = sprite_ram;
    actor->parts[part_index].sprite_cache = 0;
    actor->parts[part_index].scratch_addr[0] = 0xFFFFu;
    actor->parts[part_index].scratch_addr[1] = 0xFFFFu;
    actor->parts[part_index].background_ram[0] = background_page0;
    actor->parts[part_index].background_ram[1] = background_page1;
}

void retro_composite_set_part_ram_vram_bg(retro_composite_actor_t *actor,
                                           uint8_t part_index,
                                           uint8_t RETRO_FAR *sprite_ram,
                                           uint16_t background_page0,
                                           uint16_t background_page1)
{
    if (!actor || part_index >= actor->def->part_count) return;

    actor->parts[part_index].sprite_ram = sprite_ram;
    actor->parts[part_index].sprite_cache = 0;
    actor->parts[part_index].scratch_addr[0] = background_page0;
    actor->parts[part_index].scratch_addr[1] = background_page1;
    actor->parts[part_index].background_ram[0] = NULL;
    actor->parts[part_index].background_ram[1] = NULL;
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
                                   int16_t x, int16_t y)
{
    if (actor) {
        actor->world_x = x;
        actor->world_y = y;
    }
}

void retro_composite_set_coord_mode(retro_composite_actor_t *actor,
                                     retro_actor_coord_mode_t mode)
{
    if (actor) actor->coord_mode = (uint8_t)mode;
}

void retro_composite_get_screen_position(
    const retro_composite_actor_t *actor,
    int16_t cam_x, int16_t cam_y,
    int16_t *out_x, int16_t *out_y)
{
    if (!actor) return;

    if (out_x) {
        *out_x = actor->world_x;
        if (actor->coord_mode == ACTOR_COORD_WORLD) *out_x -= cam_x;
    }
    if (out_y) {
        *out_y = actor->world_y;
        if (actor->coord_mode == ACTOR_COORD_WORLD) *out_y -= cam_y;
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
                                uint8_t page,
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
    
    if (!actor || !viewport || !tilemap || page >= COMPOSITE_NUM_PAGES) return 0;
    
    def = actor->def;
    
    /* Calculate actor screen position (top-left corner, accounting for origin)
     * world_x/world_y is the position of the origin point (e.g., center of sprite)
     * Subtract origin to get the top-left corner for part placement */
    retro_composite_get_screen_position(actor, viewport->x, viewport->y,
                                        &screen_x, &screen_y);
    screen_x -= def->origin_x;
    screen_y -= def->origin_y;
    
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
        
        /* Calculate new VRAM address for this page */
        part->vram_addr[page] = retro_modex_tilemap_calc_sprite_vram_screen(
            tilemap, part_screen_x, part_screen_y, &x_offset);
        part->x_offset = x_offset;
        
        /* Mark dirty if position changed from what we had on this page */
        part->runtime_flags |= PART_RT_DIRTY;  /* Always mark dirty for now - page state is independent */
    }
    
    actor->visible_count = visible_count;
    
    /* Sort render order by Y + z_order */
    if (visible_count > 1) {
        sort_render_order(actor);
    }
    
    return result_mask;
}

uint8_t retro_composite_get_part_x_offset(const retro_composite_actor_t *actor,
                                           uint8_t part_index)
{
    if (!actor || part_index >= actor->def->part_count) {
        return 0;
    }
    return actor->parts[part_index].x_offset;
}

/*============================================================================
 * RENDER (Page-Flip Aware)
 *============================================================================*/

void retro_composite_restore(retro_composite_actor_t *actor, uint8_t page)
{
    uint8_t i;
    uint8_t plane;
    uint16_t stride;
    
    if (!actor || page >= COMPOSITE_NUM_PAGES) return;
    
    stride = actor->screen_stride;
    
    /* Restore ALL parts that have saved backgrounds on this page.
     * This handles parts that were disabled since last frame - they still
     * need their backgrounds restored even though they're not in render_order.
     * 
     * We iterate all parts and check the per-page bg_saved flag. */
    for (i = 0; i < actor->def->part_count; i++) {
        retro_part_instance_t *part = &actor->parts[i];
        const retro_part_def_t *part_def = &actor->def->parts[i];
        
        /* Only restore if background was saved on this page */
        if (part->bg_saved[page]) {
            if (part_def->flags & PART_FLAG_COLOR0) {
                for (plane = 0; plane < 4; plane++) {
                    /* Each plane saves 80 bytes; offset by 256 (one row) to stay in cache cols */
                    uint16_t scratch = part->scratch_addr[page] + (uint16_t)(plane * 256);
                    modex_set_plane_read_write(plane);
                    modex_restore_bg_plane(part->vram_addr[page],
                                           scratch,
                                           stride);
                }
                modex_restore_all_planes();
            } else {
                modex_restore_bg_aligned_strided(part->vram_addr[page],
                                                  part->scratch_addr[page],
                                                  stride, stride);
            }
            part->bg_saved[page] = 0;
        }
    }
}

void retro_composite_invalidate_backgrounds(retro_composite_actor_t *actor, uint8_t page)
{
    uint8_t i;
    
    if (!actor || page >= COMPOSITE_NUM_PAGES) return;
    
    /* Clear bg_saved flag on all parts for this page so restore is skipped */
    for (i = 0; i < actor->def->part_count; i++) {
        actor->parts[i].bg_saved[page] = 0;
    }
}

void retro_composite_save_backgrounds(retro_composite_actor_t *actor, uint8_t page)
{
    uint8_t i;
    uint8_t idx;
    uint8_t plane;
    uint16_t stride;
    const retro_part_def_t *part_def;
    retro_part_instance_t *part;
    
    if (!actor || actor->visible_count == 0 || page >= COMPOSITE_NUM_PAGES) return;
    
    stride = actor->screen_stride;
    
    /* Save backgrounds for ALL visible parts on this page */
    for (i = 0; i < actor->visible_count; i++) {
        idx = actor->render_order[i];
        part = &actor->parts[idx];
        part_def = &actor->def->parts[idx];
        
        if (!(part->runtime_flags & PART_RT_VISIBLE)) continue;
        
        if (part_def->flags & PART_FLAG_COLOR0) {
            /* Per-plane save for COLOR0 sprites */
            for (plane = 0; plane < 4; plane++) {
                uint16_t scratch = part->scratch_addr[page] + (uint16_t)(plane * 256);
                modex_set_plane_read_write(plane);
                modex_save_bg_plane(part->vram_addr[page], scratch, stride);
            }
            modex_restore_all_planes();
        } else {
            /* Standard aligned save */
            modex_save_bg_aligned_strided(part->vram_addr[page],
                                           part->scratch_addr[page],
                                           stride, stride);
        }
        part->bg_saved[page] = 1;
    }
}

void retro_composite_draw(retro_composite_actor_t *actor, uint8_t page)
{
    uint8_t i;
    uint8_t idx;
    uint8_t plane;
    uint16_t stride;
    uint16_t sprite_src;
    uint8_t use_mirror;
    const retro_part_def_t *part_def;
    retro_part_instance_t *part;
    uint16_t frame_offset;
    uint8_t has_color0_parts = 0;
    
    if (!actor || actor->visible_count == 0 || page >= COMPOSITE_NUM_PAGES) return;
    
    stride = actor->screen_stride;
    
    /* Check if we have any COLOR0 parts */
    for (i = 0; i < actor->visible_count; i++) {
        idx = actor->render_order[i];
        part_def = &actor->def->parts[idx];
        if (part_def->flags & PART_FLAG_COLOR0) {
            has_color0_parts = 1;
            break;
        }
    }
    
    /* COLOR0 sprites: plane outer loop, parts inner */
    if (has_color0_parts) {
        for (plane = 0; plane < 4; plane++) {
            modex_set_plane_read_write(plane);
            for (i = 0; i < actor->visible_count; i++) {
                idx = actor->render_order[i];
                part = &actor->parts[idx];
                part_def = &actor->def->parts[idx];
                
                if (!(part->runtime_flags & PART_RT_VISIBLE)) continue;
                if (!(part_def->flags & PART_FLAG_COLOR0)) continue;
                
                frame_offset = part->current_frame * get_part_vram_bytes_color0(part_def->size);
                sprite_src = part->sprite_cache + frame_offset;
                modex_sprite_blit_plane_color0_strided(part->vram_addr[page],
                                                       sprite_src,
                                                       stride, stride,
                                                       part->x_offset,
                                                       plane);
            }
        }
        modex_restore_all_planes();
        return;
    }
    
    /* Standard aligned draw */
    for (i = 0; i < actor->visible_count; i++) {
        idx = actor->render_order[i];
        part = &actor->parts[idx];
        part_def = &actor->def->parts[idx];
        
        if (!(part->runtime_flags & PART_RT_VISIBLE)) continue;
        
        /* Determine if we need mirrored sprite */
        use_mirror = 0;
        if (actor->actor_flags & ACTOR_FLAG_FLIP_H) {
            use_mirror ^= 1;
        }
        if (part->flip_flags & PART_FLAG_FLIP_H) {
            use_mirror ^= 1;
        }
        
        frame_offset = part->current_frame * get_part_vram_bytes(part_def->size);
        
        if (use_mirror && part->sprite_mirror != 0) {
            sprite_src = part->sprite_mirror + frame_offset;
            modex_sprite_blit_aligned_mirror_strided(part->vram_addr[page],
                                                      sprite_src,
                                                      stride, stride);
        } else {
            sprite_src = part->sprite_cache + frame_offset;
            modex_sprite_blit_aligned_strided(part->vram_addr[page],
                                               sprite_src,
                                               stride, stride);
        }
    }
}

void retro_composite_draw_color0_plane(retro_composite_actor_t *actor,
                                        uint8_t page,
                                        uint8_t plane)
{
    uint8_t i;
    uint8_t idx;
    uint16_t stride;
    uint16_t sprite_src;
    const retro_part_def_t *part_def;
    retro_part_instance_t *part;
    uint16_t frame_offset;

    if (!actor || actor->visible_count == 0 || page >= COMPOSITE_NUM_PAGES) return;

    stride = actor->screen_stride;

    for (i = 0; i < actor->visible_count; i++) {
        idx = actor->render_order[i];
        part = &actor->parts[idx];
        part_def = &actor->def->parts[idx];

        if (!(part->runtime_flags & PART_RT_VISIBLE)) continue;
        if (!(part_def->flags & PART_FLAG_COLOR0)) continue;

        frame_offset = part->current_frame * get_part_vram_bytes_color0(part_def->size);
        sprite_src = part->sprite_cache + frame_offset;
        modex_sprite_blit_plane_color0_strided(part->vram_addr[page],
                                               sprite_src,
                                               stride, stride,
                                               part->x_offset,
                                               plane);
    }
}

void retro_composite_render(retro_composite_actor_t *actor,
                             uint8_t page,
                             const retro_modex_tilemap_t *tilemap)
{
    (void)tilemap;  /* VRAM addresses already calculated in update */
    
    /* For backwards compatibility, render does save + draw.
     * For overlapping sprites, call save_backgrounds() and draw() separately. */
    retro_composite_save_backgrounds(actor, page);
    retro_composite_draw(actor, page);
}

void retro_composite_commit(retro_composite_actor_t *actor, uint8_t page)
{
    (void)page;  /* Commit is now simpler - state tracking is per-page via bg_saved[] */
    
    if (!actor) return;
    
    /* Update was_visible */
    actor->was_visible = (actor->state == COMPOSITE_STATE_VISIBLE || actor->state == COMPOSITE_STATE_ENTERING);
    
    /* Clear dirty flags */
    {
        uint8_t i;
        for (i = 0; i < actor->def->part_count; i++) {
            actor->parts[i].runtime_flags &= ~PART_RT_DIRTY;
        }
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
    
    retro_composite_get_screen_position(actor, viewport->x, viewport->y,
                                        &screen_x, &screen_y);
    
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
    
    retro_composite_get_screen_position(actor, cam_x, cam_y, out_x, out_y);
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

/*============================================================================
 * BATCH RENDERER INTEGRATION
 *============================================================================*/

uint8_t retro_composite_add_to_batch(retro_composite_actor_t *actor,
                                      uint8_t page,
                                      struct retro_sprite_batch *batch)
{
    uint8_t i;
    uint8_t added = 0;
    const retro_composite_def_t *def;
    const retro_part_def_t *part_def;
    uint16_t frame_offset;
    uint8_t use_mirror;
    uint16_t sprite_src;
    uint8_t RETRO_FAR *sprite_ram_src;
    uint8_t flags;
    uint8_t is_color0;
    uint8_t is_ram_sprite;
    uint8_t is_opaque;
    retro_part_instance_t *part;
    
    if (!actor || !batch || page >= COMPOSITE_NUM_PAGES) return 0;
    
    def = actor->def;
    
    /* First, add restore entries for any parts that had saved backgrounds on this page.
     * This handles parts that were disabled or moved off-screen. */
    for (i = 0; i < def->part_count; i++) {
        part = &actor->parts[i];
        part_def = &def->parts[i];
        
        is_color0 = (part_def->flags & PART_FLAG_COLOR0) != 0;
        is_ram_sprite = (part_def->flags & PART_FLAG_RAM_SPRITE) != 0;
        is_opaque = part_def->draw_mode == PART_DRAW_OPAQUE;
        
        if (part->bg_saved[page]) {
            /* This part needs its old background restored on this page */
            flags = BATCH_RESTORE;
            
            /* Check if it's still visible and needs redraw */
            if (part->runtime_flags & PART_RT_VISIBLE) {
                flags |= BATCH_SAVE | BATCH_DRAW;
            }
            
            /* Calculate sprite source with frame offset */
            if (is_ram_sprite) {
                /* RAM sprite: calculate pointer offset */
                frame_offset = part->current_frame * get_part_ram_bytes_color0(part_def->size);
                sprite_ram_src = part->sprite_ram + frame_offset;
                sprite_src = 0;  /* Not used for RAM sprites */
            } else if (is_color0 || is_opaque) {
                /* VRAM COLOR0 sprite */
                frame_offset = part->current_frame * get_part_vram_bytes_color0(part_def->size);
                sprite_src = part->sprite_cache + frame_offset;
                sprite_ram_src = NULL;
            } else {
                /* VRAM masked sprite */
                frame_offset = part->current_frame * get_part_vram_bytes(part_def->size);
                use_mirror = 0;
                if (actor->actor_flags & ACTOR_FLAG_FLIP_H) use_mirror ^= 1;
                if (part->flip_flags & PART_FLAG_FLIP_H) use_mirror ^= 1;
                sprite_src = (use_mirror && part->sprite_mirror != 0) 
                            ? part->sprite_mirror + frame_offset
                            : part->sprite_cache + frame_offset;
                sprite_ram_src = NULL;
            }
            
            /* Choose appropriate batch add function */
            if (is_ram_sprite) {
                /* RAM→VRAM batch draw */
                add_ram_part_to_batch(batch, part, page,
                    part->vram_addr[page],  /* old = current for this page */
                    part->vram_addr[page],
                    sprite_ram_src,
                    part->bg_x_offset[page],
                    part->x_offset,
                    flags | (is_opaque ? BATCH_OPAQUE : 0), 0, 0);
            } else if (is_opaque) {
                retro_sprite_batch_add_opaque(batch,
                    part->vram_addr[page],
                    part->vram_addr[page],
                    part->scratch_addr[page],
                    sprite_src,
                    part->x_offset,
                    flags);
            } else if (is_color0) {
                /* VRAM COLOR0 precise */
                retro_sprite_batch_add_color0_precise(batch,
                    part->vram_addr[page],
                    part->vram_addr[page],
                    part->scratch_addr[page],
                    sprite_src,
                    part->x_offset,
                    flags);
            } else {
                /* VRAM masked sprites (normal or mirrored) */
                use_mirror = 0;
                if (actor->actor_flags & ACTOR_FLAG_FLIP_H) use_mirror ^= 1;
                if (part->flip_flags & PART_FLAG_FLIP_H) use_mirror ^= 1;
                
                if (use_mirror && part->sprite_mirror != 0) {
                    retro_sprite_batch_add_mirror(batch,
                        part->vram_addr[page],
                        part->vram_addr[page],
                        part->scratch_addr[page],
                        sprite_src,
                        flags);
                } else {
                    retro_sprite_batch_add(batch,
                        part->vram_addr[page],
                        part->vram_addr[page],
                        part->scratch_addr[page],
                        sprite_src,
                        flags);
                }
            }
            
            /* Mark background as saved on this page if we're going to draw */
            if (flags & BATCH_SAVE) {
                part->bg_saved[page] = 1;
                part->bg_x_offset[page] = part->x_offset;
            } else {
                part->bg_saved[page] = 0;
                part->bg_x_offset[page] = 0;
            }
            
            added++;
        }
        else if (part->runtime_flags & PART_RT_VISIBLE) {
            /* Part is visible but had no saved background on this page (newly visible) */
            
            /* Calculate sprite source with frame offset */
            if (is_ram_sprite) {
                frame_offset = part->current_frame * get_part_ram_bytes_color0(part_def->size);
                sprite_ram_src = part->sprite_ram + frame_offset;
                sprite_src = 0;
            } else if (is_color0 || is_opaque) {
                frame_offset = part->current_frame * get_part_vram_bytes_color0(part_def->size);
                sprite_src = part->sprite_cache + frame_offset;
                sprite_ram_src = NULL;
            } else {
                frame_offset = part->current_frame * get_part_vram_bytes(part_def->size);
                use_mirror = 0;
                if (actor->actor_flags & ACTOR_FLAG_FLIP_H) use_mirror ^= 1;
                if (part->flip_flags & PART_FLAG_FLIP_H) use_mirror ^= 1;
                sprite_src = (use_mirror && part->sprite_mirror != 0)
                            ? part->sprite_mirror + frame_offset
                            : part->sprite_cache + frame_offset;
                sprite_ram_src = NULL;
            }
            
            /* Choose appropriate batch add function - use per-page addresses */
            if (is_ram_sprite) {
                add_ram_part_to_batch(batch, part, page,
                    0,  /* No old position */
                    part->vram_addr[page],
                    sprite_ram_src,
                    part->x_offset,
                    part->x_offset,
                    BATCH_ENTER | (is_opaque ? BATCH_OPAQUE : 0), 0, 0);
            } else if (is_opaque) {
                retro_sprite_batch_add_opaque(batch,
                    0,
                    part->vram_addr[page],
                    part->scratch_addr[page],
                    sprite_src,
                    part->x_offset,
                    BATCH_ENTER);
            } else if (is_color0) {
                retro_sprite_batch_add_color0_precise(batch,
                    0,
                    part->vram_addr[page],
                    part->scratch_addr[page],
                    sprite_src,
                    part->x_offset,
                    BATCH_ENTER);
            } else {
                use_mirror = 0;
                if (actor->actor_flags & ACTOR_FLAG_FLIP_H) use_mirror ^= 1;
                if (part->flip_flags & PART_FLAG_FLIP_H) use_mirror ^= 1;
                
                if (use_mirror && part->sprite_mirror != 0) {
                    retro_sprite_batch_add_mirror(batch,
                        0,
                        part->vram_addr[page],
                        part->scratch_addr[page],
                        sprite_src,
                        BATCH_ENTER);
                } else {
                    retro_sprite_batch_add(batch,
                        0,
                        part->vram_addr[page],
                        part->scratch_addr[page],
                        sprite_src,
                        BATCH_ENTER);
                }
            }
            
            part->bg_saved[page] = 1;
            part->bg_x_offset[page] = part->x_offset;
            added++;
        }
    }
    
    return added;
}

/*============================================================================
 * VRAM RESOURCE BINDING HELPERS
 *============================================================================*/

#include <retro/vram_cache.h>

int retro_composite_bind_part(retro_composite_actor_t *actor,
                               uint8_t part_index,
                               uint16_t sprite_cache,
                               retro_vram_cache_t *scratch_cache,
                               uint8_t sprite_width,
                               uint8_t sprite_height)
{
    uint16_t scratch0, scratch1;
    uint8_t scratch_cols;
    
    if (!actor || !scratch_cache) return -1;
    if (part_index >= actor->def->part_count) return -1;
    
    /* Calculate scratch size: width/4 + 1 for sub-pixel positioning */
    scratch_cols = (sprite_width >> 2) + 1;
    
    /* Allocate two scratch buffers (one per page for page-flipping) */
    scratch0 = retro_vram_cache_alloc(scratch_cache, scratch_cols, sprite_height);
    scratch1 = retro_vram_cache_alloc(scratch_cache, scratch_cols, sprite_height);
    
    if (scratch0 == VRAM_CACHE_INVALID || scratch1 == VRAM_CACHE_INVALID) {
        return -1;
    }
    
    /* Set the part cache */
    retro_composite_set_part_cache(actor, part_index, sprite_cache, scratch0, scratch1);
    
    return 0;
}

#ifndef TEST_HOST
#include <retro/vram_assets.h>

int retro_composite_bind_part_sheet(retro_composite_actor_t *actor,
                                     uint8_t part_index,
                                     vram_assets_t *assets,
                                     const vram_sheet_def_t *sheet,
                                     uint8_t frame_index,
                                     retro_vram_cache_t *scratch_cache)
{
    uint16_t sprite_cache;
    uint8_t sprite_size;
    
    if (!actor || !assets || !sheet || !scratch_cache) return -1;
    if (part_index >= actor->def->part_count) return -1;
    
    /* Get sprite cache offset from asset manager */
    sprite_cache = retro_vram_assets_get_offset(assets, sheet, frame_index);
    if (sprite_cache == 0 && frame_index == 0) {
        /* Sheet not loaded or error */
        return -1;
    }
    
    /* Get sprite size from sheet */
    sprite_size = (sheet->size == VRAM_SIZE_16x16) ? 16 :
                  (sheet->size == VRAM_SIZE_8x8) ? 8 : 4;
    
    return retro_composite_bind_part(actor, part_index, sprite_cache,
                                      scratch_cache, sprite_size, sprite_size);
}
#endif /* TEST_HOST */

int retro_composite_init_with_cache(retro_composite_actor_t *actor,
                                     const retro_composite_def_t *def,
                                     uint16_t stride,
                                     const uint16_t *sprite_caches,
                                     retro_vram_cache_t *scratch_cache,
                                     uint8_t sprite_width,
                                     uint8_t sprite_height)
{
    uint8_t i;
    int result;
    
    if (!actor || !def || !scratch_cache) return -1;
    
    /* Initialize the composite actor */
    result = retro_composite_init(actor, def, NULL);
    if (result != 0) return result;
    
    /* Set stride */
    retro_composite_set_stride(actor, stride);
    
    /* Bind all parts with sprite caches and auto-allocated scratch */
    for (i = 0; i < def->part_count; i++) {
        uint16_t cache = (sprite_caches && sprite_caches[i]) ? sprite_caches[i] : 0;
        
        if (cache != 0) {
            result = retro_composite_bind_part(actor, i, cache, scratch_cache,
                                                sprite_width, sprite_height);
            if (result != 0) return result;
        }
    }
    
    return 0;
}


/*============================================================================
 * PER-PART BATCH ADD WITH OLD/NEW VRAM TRACKING
 *============================================================================*/

void retro_composite_part_add_to_batch(retro_composite_actor_t *actor,
                                        uint8_t part_index,
                                        struct retro_sprite_batch *batch,
                                        uint8_t page,
                                        uint16_t new_vram,
                                        uint8_t x_offset,
                                        uint8_t clip_top,
                                        uint8_t clip_bottom)
{
    retro_part_instance_t *part;
    const retro_part_def_t *part_def;
    uint8_t RETRO_FAR *sprite_ram_src;
    uint16_t frame_offset;
    uint8_t flags;

    if (!actor || !batch || part_index >= actor->def->part_count) return;
    if (page >= COMPOSITE_NUM_PAGES) return;

    part = &actor->parts[part_index];
    part_def = &actor->def->parts[part_index];

    /* Calculate RAM sprite pointer for current animation frame */
    frame_offset = part->current_frame * get_part_ram_bytes_color0(part_def->size);
    sprite_ram_src = part->sprite_ram + frame_offset;

    flags = BATCH_SAVE | BATCH_DRAW;
    if (part_def->draw_mode == PART_DRAW_OPAQUE) flags |= BATCH_OPAQUE;

    if (part->bg_saved[page]) {
        flags |= BATCH_RESTORE;

        /* Detect clip-state change: must restore with OLD clip, save/draw with NEW */
        if (part->clip_top[page] != clip_top ||
            part->clip_bottom[page] != clip_bottom) {

            /* Emit restore-only with OLD clip values */
            if (part->clip_top[page] > 0 || part->clip_bottom[page] > 0) {
                add_ram_part_to_batch(batch, part, page,
                    part->vram_addr[page], 0, sprite_ram_src,
                    part->bg_x_offset[page], 0, BATCH_RESTORE,
                    part->clip_top[page], part->clip_bottom[page]);
            } else {
                add_ram_part_to_batch(batch, part, page,
                    part->vram_addr[page], 0, sprite_ram_src,
                    part->bg_x_offset[page], 0,
                    BATCH_RESTORE, 0, 0);
            }
            flags &= ~BATCH_RESTORE;
        }
    }

    /* Add save/draw (and restore if clip state unchanged) */
    if (clip_top > 0 || clip_bottom > 0) {
        add_ram_part_to_batch(batch, part, page,
            part->vram_addr[page], new_vram, sprite_ram_src,
            part->bg_x_offset[page], x_offset, flags,
            clip_top, clip_bottom);
    } else {
        add_ram_part_to_batch(batch, part, page,
            part->vram_addr[page], new_vram, sprite_ram_src,
            part->bg_x_offset[page], x_offset,
            flags, 0, 0);
    }

    /* Update per-page state */
    part->vram_addr[page] = new_vram;
    part->x_offset = x_offset;
    part->bg_saved[page] = 1;
    part->clip_top[page] = clip_top;
    part->clip_bottom[page] = clip_bottom;
    part->bg_x_offset[page] = x_offset;
}

void retro_composite_part_restore(retro_composite_actor_t *actor,
                                   uint8_t part_index,
                                   struct retro_sprite_batch *batch,
                                   uint8_t page)
{
    retro_part_instance_t *part;

    if (!actor || !batch || part_index >= actor->def->part_count) return;
    if (page >= COMPOSITE_NUM_PAGES) return;

    part = &actor->parts[part_index];
    if (!part->bg_saved[page]) return;

    /* Restore with saved clip values */
    if (part->clip_top[page] > 0 || part->clip_bottom[page] > 0) {
        add_ram_part_to_batch(batch, part, page,
            part->vram_addr[page], 0, part->sprite_ram,
            part->bg_x_offset[page], 0, BATCH_RESTORE,
            part->clip_top[page], part->clip_bottom[page]);
    } else {
        add_ram_part_to_batch(batch, part, page,
            part->vram_addr[page], 0, part->sprite_ram,
            part->bg_x_offset[page], 0,
            BATCH_RESTORE, 0, 0);
    }

    part->bg_saved[page] = 0;
    part->clip_top[page] = 0;
    part->clip_bottom[page] = 0;
    part->bg_x_offset[page] = 0;
}

