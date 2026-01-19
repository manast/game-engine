/*
 * Mode X Frame Management Subsystem - Implementation
 * 
 * Coordinates scroll, tile streaming, and sprite rendering.
 */

#include "retro/modex_frame.h"
#include "retro/modex_scroll.h"
#include <string.h>
#include <conio.h>

/* ============================================================================
 * CONSTANTS
 * ============================================================================ */

#define MODEX_VISIBLE_HEIGHT    200     /* Mode X visible height */
#define MODEX_VISIBLE_WIDTH     320     /* Mode X visible width */

/* ============================================================================
 * VGA PORTS
 * ============================================================================ */

#define VGA_SEQ_INDEX       0x3C4
#define VGA_SEQ_DATA        0x3C5
#define VGA_GC_INDEX        0x3CE
#define VGA_GC_DATA         0x3CF
#define VGA_CRTC_INDEX      0x3D4
#define VGA_CRTC_DATA       0x3D5
#define VGA_STATUS_1        0x3DA

#define SEQ_MAP_MASK        0x02
#define GC_MODE             0x05
#define GC_BIT_MASK         0x08

/* ============================================================================
 * FORWARD DECLARATIONS
 * ============================================================================ */

static void sort_sprites_by_y(retro_modex_frame_state_t *frame);
static void restore_backgrounds(retro_modex_frame_state_t *frame);
static void save_backgrounds(retro_modex_frame_state_t *frame);
static void draw_sprites(retro_modex_frame_state_t *frame);
static void wait_vblank(void);

/* ============================================================================
 * INITIALIZATION
 * ============================================================================ */

int retro_modex_frame_init(retro_modex_frame_state_t *frame,
                           retro_modex_scroll_state_t *scroll)
{
    /* Zero everything */
    memset(frame, 0, sizeof(*frame));
    
    frame->scroll = scroll;
    
    /*
     * VRAM Layout (Mode X 320x200):
     * 
     * For horizontal scrolling (stride 168):
     * 0x0000 - 0x8EFF: Scroll buffer (168 bytes × 200 rows = ~33KB)
     * 0x9000 - 0xBFFF: Sprite scratch (backgrounds) ~12KB
     * 0xC000 - 0xFFFF: Sprite/tile cache ~16KB
     * 
     * TODO: This should be configurable based on game needs
     */
    if (scroll) {
        /* Use scratch area after scroll buffer */
        frame->scratch_base = MODEX_VISIBLE_HEIGHT * MODEX_STRIDE_MIRRORED;
        frame->scratch_size = 0xC000 - frame->scratch_base;
        
        frame->sprite_cache_base = 0xC000;
        frame->sprite_cache_size = 0x4000;  /* 16KB */
    } else {
        /* No scrolling - simple layout */
        /* Visible screen: 0x0000 - 0x3E80 (64000/4 = 16000 = 0x3E80) */
        frame->scratch_base = 0x4000;
        frame->scratch_size = 0x4000;       /* 16KB */
        frame->sprite_cache_base = 0x8000;
        frame->sprite_cache_size = 0x8000;  /* 32KB */
    }
    
    return 0;
}

void retro_modex_frame_shutdown(retro_modex_frame_state_t *frame)
{
    /* Nothing to free for now */
    (void)frame;
}

/* ============================================================================
 * SPRITE MANAGEMENT
 * ============================================================================ */

int16_t retro_modex_frame_register_sprite(
    retro_modex_frame_state_t *frame,
    uint8_t width,
    uint8_t height,
    const uint8_t __far *pixel_data,
    uint8_t flags)
{
    uint16_t sprite_size;
    uint16_t cache_offset;
    retro_modex_sprite_def_t *def;
    
    /* Validate */
    if (frame->sprite_def_count >= MODEX_MAX_SPRITE_DEFS) {
        return -1;  /* Too many sprites */
    }
    
    if ((width & 3) != 0) {
        return -1;  /* Width must be multiple of 4 */
    }
    
    /* Calculate sprite size in VRAM (planar) */
    /* In Mode X, each 4 pixels = 1 byte per plane, 4 planes */
    sprite_size = (width / 4) * height;  /* Per-plane size */
    /* All 4 planes at same address, so this IS the total */
    
    /* Check cache space */
    if (frame->sprite_cache_used + sprite_size > frame->sprite_cache_size) {
        return -1;  /* Cache full */
    }
    
    /* Allocate slot */
    def = &frame->sprite_defs[frame->sprite_def_count];
    cache_offset = frame->sprite_cache_base + frame->sprite_cache_used;
    
    def->cache_offset = cache_offset;
    def->width = width;
    def->height = height;
    def->flags = flags;
    
    /* Upload sprite to VRAM cache */
    /* TODO: Call ASM routine to upload with proper plane interleaving */
    /* For now, this is a placeholder - real implementation needs */
    /* to convert linear pixel data to planar format */
    
    frame->sprite_cache_used += sprite_size;
    
    return (int16_t)frame->sprite_def_count++;
}

void retro_modex_frame_add_sprite(
    retro_modex_frame_state_t *frame,
    uint16_t sprite_id,
    int16_t x,
    int16_t y,
    uint8_t flags)
{
    retro_modex_sprite_instance_t *inst;
    
    if (frame->sprite_count >= MODEX_MAX_SPRITES) {
        return;  /* Too many sprites this frame */
    }
    
    if (sprite_id >= frame->sprite_def_count) {
        return;  /* Invalid sprite ID */
    }
    
    inst = &frame->sprites[frame->sprite_count++];
    inst->x = x;
    inst->y = y;
    inst->sprite_id = sprite_id;
    inst->flags = flags;
}

void retro_modex_frame_clear_sprites(retro_modex_frame_state_t *frame)
{
    frame->sprite_count = 0;
}

/* ============================================================================
 * FRAME EXECUTION
 * ============================================================================ */

void retro_modex_frame_execute(retro_modex_frame_state_t *frame)
{
    retro_modex_frame_execute_ex(frame, NULL, NULL, NULL, NULL);
}

void retro_modex_frame_execute_ex(
    retro_modex_frame_state_t *frame,
    void (*pre_vblank)(void *ctx),
    void (*during_vblank)(void *ctx),
    void (*post_vblank)(void *ctx),
    void *ctx)
{
    /* Pre-VBLANK hook (prepare data, etc.) */
    if (pre_vblank) {
        pre_vblank(ctx);
    }
    
    /* Sort sprites by Y for correct overlap and beam racing */
    sort_sprites_by_y(frame);
    
    /*
     * ================================================================
     * VBLANK CRITICAL SECTION - Must complete before beam catches up!
     * ================================================================
     */
    
    /* 1. Wait for VBLANK */
    wait_vblank();
    
    /* 2. Apply scroll registers (must be first during VBLANK) */
    if (frame->scroll) {
        retro_modex_scroll_apply(frame->scroll);
    }
    
    /* 3. Restore sprite backgrounds (top-to-bottom) */
    restore_backgrounds(frame);
    
    /* 4. Save new sprite backgrounds (top-to-bottom) */
    save_backgrounds(frame);
    
    /* 5. Draw sprites (top-to-bottom) */
    draw_sprites(frame);
    
    /* During-VBLANK hook (custom effects during safe window) */
    if (during_vblank) {
        during_vblank(ctx);
    }
    
    /*
     * ================================================================
     * POST-VBLANK - Safe to do slower operations
     * ================================================================
     */
    
    /* 6. Stream tiles (can happen after VBLANK - tiles are off-screen) */
    if (frame->scroll) {
        retro_modex_scroll_update(frame->scroll);
    }
    
    /* 7. Clear sprite list for next frame */
    retro_modex_frame_clear_sprites(frame);
    
    /* Post-VBLANK hook */
    if (post_vblank) {
        post_vblank(ctx);
    }
}

/* ============================================================================
 * SCROLL INTEGRATION
 * ============================================================================ */

void retro_modex_frame_set_scroll(retro_modex_frame_state_t *frame,
                                   int16_t x, int16_t y)
{
    if (frame->scroll) {
        retro_modex_scroll_set(frame->scroll, x, y);
    }
}

void retro_modex_frame_world_to_screen(
    const retro_modex_frame_state_t *frame,
    int16_t world_x, int16_t world_y,
    int16_t *screen_x, int16_t *screen_y)
{
    if (frame->scroll) {
        *screen_x = world_x - frame->scroll->scroll_x;
        *screen_y = world_y - frame->scroll->scroll_y;
    } else {
        *screen_x = world_x;
        *screen_y = world_y;
    }
}

/* ============================================================================
 * UTILITY
 * ============================================================================ */

void retro_modex_frame_get_stats(const retro_modex_frame_state_t *frame,
                                  uint16_t *vblank_ticks,
                                  uint16_t *stream_ticks)
{
    if (vblank_ticks) *vblank_ticks = frame->last_vblank_ticks;
    if (stream_ticks) *stream_ticks = frame->last_stream_ticks;
}

/* ============================================================================
 * INTERNAL HELPERS
 * ============================================================================ */

/**
 * Wait for vertical blanking period.
 */
static void wait_vblank(void)
{
    /* Wait for display to end (if in VBLANK, wait for it to end first) */
    while ((inp(VGA_STATUS_1) & 0x08) != 0);
    /* Wait for VBLANK to start */
    while ((inp(VGA_STATUS_1) & 0x08) == 0);
}

/**
 * Insertion sort sprites by Y coordinate.
 * 
 * Insertion sort is efficient for small N and nearly-sorted data
 * (sprites usually don't change order much frame-to-frame).
 */
static void sort_sprites_by_y(retro_modex_frame_state_t *frame)
{
    uint16_t i, j;
    retro_modex_sprite_instance_t temp;
    
    for (i = 1; i < frame->sprite_count; i++) {
        temp = frame->sprites[i];
        j = i;
        
        while (j > 0 && frame->sprites[j - 1].y > temp.y) {
            frame->sprites[j] = frame->sprites[j - 1];
            j--;
        }
        
        frame->sprites[j] = temp;
    }
}

/**
 * Restore backgrounds from previous frame.
 * 
 * Must be done top-to-bottom (lowest Y first) to race the beam.
 * Sprites are already sorted by Y.
 */
static void restore_backgrounds(retro_modex_frame_state_t *frame)
{
    uint16_t i;
    
    /*
     * Process slots in order (top-to-bottom = increasing Y).
     * 
     * TODO: Implement actual VRAM-to-VRAM copy using Write Mode 1
     * This needs ASM routine: retro_modex_restore_bg()
     */
    
    for (i = 0; i < frame->bg_slot_count; i++) {
        retro_modex_bg_slot_t *slot = &frame->bg_slots[i];
        
        if (slot->active) {
            /* TODO: Call ASM routine */
            /* retro_modex_restore_bg(slot->scratch_offset, */
            /*                        slot->screen_offset, */
            /*                        slot->width, slot->height); */
            slot->active = 0;
        }
    }
    
    frame->bg_slot_count = 0;
}

/**
 * Save backgrounds under new sprite positions.
 * 
 * Must be done top-to-bottom to race the beam.
 */
static void save_backgrounds(retro_modex_frame_state_t *frame)
{
    uint16_t i;
    uint16_t scratch_used = 0;
    
    for (i = 0; i < frame->sprite_count; i++) {
        retro_modex_sprite_instance_t *inst = &frame->sprites[i];
        retro_modex_sprite_def_t *def = &frame->sprite_defs[inst->sprite_id];
        retro_modex_bg_slot_t *slot;
        uint16_t width_bytes;
        uint16_t screen_offset;
        uint16_t bg_size;
        
        /* Skip if sprite is off-screen */
        if (inst->y < 0 || inst->y >= 200 ||
            inst->x < 0 || inst->x >= 320) {
            continue;
        }
        
        /* Calculate screen offset */
        /* Mode X: offset = (y * stride) + (x / 4) */
        /* With mirrored stride (168 bytes) for scrolling */
        if (frame->scroll) {
            screen_offset = inst->y * MODEX_STRIDE_MIRRORED + (inst->x / 4);
        } else {
            screen_offset = inst->y * (320 / 4) + (inst->x / 4);
        }
        
        /* Width in bytes (4 pixels per byte) */
        width_bytes = def->width / 4;
        
        /* Background size */
        bg_size = width_bytes * def->height;
        
        /* Check scratch space */
        if (scratch_used + bg_size > frame->scratch_size) {
            break;  /* Out of scratch space */
        }
        
        /* Allocate slot */
        slot = &frame->bg_slots[frame->bg_slot_count++];
        slot->screen_offset = screen_offset;
        slot->scratch_offset = frame->scratch_base + scratch_used;
        slot->width = width_bytes;
        slot->height = def->height;
        slot->active = 1;
        
        scratch_used += bg_size;
        
        /* TODO: Call ASM routine */
        /* retro_modex_save_bg(slot->screen_offset, */
        /*                     slot->scratch_offset, */
        /*                     slot->width, slot->height); */
    }
}

/**
 * Draw all sprites (top-to-bottom).
 */
static void draw_sprites(retro_modex_frame_state_t *frame)
{
    uint16_t i;
    
    for (i = 0; i < frame->sprite_count; i++) {
        retro_modex_sprite_instance_t *inst = &frame->sprites[i];
        retro_modex_sprite_def_t *def = &frame->sprite_defs[inst->sprite_id];
        
        /* Skip if sprite is off-screen */
        if (inst->y < 0 || inst->y >= 200 ||
            inst->x < 0 || inst->x >= 320) {
            continue;
        }
        
        /* TODO: Call ASM blitter */
        /* if (def->flags & MODEX_SPRITE_MASKED) { */
        /*     retro_modex_blit_sprite_masked(def->cache_offset, */
        /*                                    inst->x, inst->y, */
        /*                                    def->width, def->height); */
        /* } else { */
        /*     retro_modex_blit_sprite_opaque(def->cache_offset, */
        /*                                    inst->x, inst->y, */
        /*                                    def->width, def->height); */
        /* } */
        
        (void)def;  /* Suppress unused warning until ASM is implemented */
    }
}
