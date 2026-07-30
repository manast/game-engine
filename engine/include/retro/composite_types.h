/**
 * @file composite_types.h
 * @brief Type definitions for the Composite Actor System
 * 
 * Defines structures for multi-part sprites with independent animations,
 * runtime mirroring, and hierarchical composition.
 */

#ifndef RETRO_COMPOSITE_TYPES_H
#define RETRO_COMPOSITE_TYPES_H

#include <stdint.h>
#include "retro/base_types.h"

/*============================================================================
 * CONSTANTS
 *============================================================================*/

/** Maximum parts per composite actor */
#define COMPOSITE_MAX_PARTS     8

/** Maximum animation states per actor */
#define COMPOSITE_MAX_STATES    16

/*============================================================================
 * PART FLAGS (Static definition flags)
 *============================================================================*/

#define PART_FLAG_NONE          0x00
#define PART_FLAG_FLIP_H        0x01  /**< Horizontally flip this part */
#define PART_FLAG_FLIP_V        0x02  /**< Vertically flip this part */
#define PART_FLAG_OPTIONAL      0x04  /**< Can be disabled (e.g., destroyed arm) */
#define PART_FLAG_ANIM_LOOP     0x08  /**< Animation loops */
#define PART_FLAG_ANIM_PINGPONG 0x10  /**< Animation ping-pongs */
#define PART_FLAG_BEHIND        0x20  /**< Render behind other parts at same Y */
#define PART_FLAG_COLOR0        0x40  /**< Sprite stored in COLOR0 format (no mask) */
#define PART_FLAG_RAM_SPRITE    0x80  /**< Sprite data is in RAM (not VRAM cache) */

/* Part draw modes. Zero preserves the existing masked/COLOR0 behavior. */
#define PART_DRAW_DEFAULT       0
#define PART_DRAW_OPAQUE        1     /**< Maskless data; copy every pixel */

/*============================================================================
 * PART RUNTIME FLAGS
 *============================================================================*/

#define PART_RT_VISIBLE     0x01  /**< Part is on-screen */
#define PART_RT_DIRTY       0x02  /**< Needs redraw */
#define PART_RT_BG_SAVED    0x04  /**< Background has been saved */
#define PART_RT_DISABLED    0x08  /**< Part disabled (destroyed) */

/*============================================================================
 * ACTOR FLAGS
 *============================================================================*/

#define ACTOR_FLAG_NONE         0x00
#define ACTOR_FLAG_FLIP_H       0x01  /**< Mirror entire actor horizontally */
#define ACTOR_FLAG_FLIP_V       0x02  /**< Mirror entire actor vertically */
#define ACTOR_FLAG_ACTIVE       0x04  /**< Actor is active in game */
#define ACTOR_FLAG_PALETTE_ANIM 0x08  /**< Palette animation enabled */

/*============================================================================
 * ASSET SIZES (matches vram_assets.h)
 *============================================================================*/

#ifndef VRAM_SIZE_4x4
#define VRAM_SIZE_4x4   0
#define VRAM_SIZE_8x8   1
#define VRAM_SIZE_16x16 2
#endif

/*============================================================================
 * SPRITE PART DEFINITION (Static/ROM)
 *============================================================================*/

/**
 * Static definition of one sprite part within a composite.
 * This is compile-time constant data.
 */
typedef struct retro_part_def {
    int8_t offset_x;          /**< X offset from actor origin (-128 to +127) */
    int8_t offset_y;          /**< Y offset from actor origin */
    uint8_t size;             /**< VRAM_SIZE_4x4, _8x8, or _16x16 */
    uint8_t frame_count;      /**< Number of animation frames (1 = static) */
    uint8_t anim_speed;       /**< Default ticks per frame (0 = no auto-anim) */
    uint8_t flags;            /**< PART_FLAG_* */
    uint8_t z_order;          /**< Render priority (lower = behind) */
    uint8_t draw_mode;        /**< PART_DRAW_* */
} retro_part_def_t;

/*============================================================================
 * COMPOSITE SPRITE DEFINITION (Static/ROM)
 *============================================================================*/

/**
 * Static definition of a complete composite sprite.
 * Example: "player_ship", "boss_mech", "walking_enemy"
 */
typedef struct retro_composite_def {
    const char *name;                     /**< Debug identifier */
    const retro_part_def_t *parts;        /**< Array of part definitions */
    uint8_t part_count;                   /**< Number of parts (max 8) */
    uint8_t bounding_width;               /**< Collision/culling width */
    uint8_t bounding_height;              /**< Collision/culling height */
    int8_t origin_x;                      /**< Origin offset within bounding box */
    int8_t origin_y;                      /**< Origin offset */
    uint8_t _reserved[3];                 /**< Padding */
} retro_composite_def_t;

/*============================================================================
 * ANIMATION STRUCTURES (Static/ROM)
 *============================================================================*/

/**
 * Frame range for one part in one animation state.
 */
typedef struct retro_part_anim {
    uint8_t start_frame;      /**< First frame index in this animation */
    uint8_t frame_count;      /**< Number of frames (0 = use part default) */
    uint8_t speed;            /**< Ticks per frame (0 = use part default) */
    uint8_t flags;            /**< Override flags (PART_FLAG_FLIP_H, etc.) */
} retro_part_anim_t;

/**
 * Complete animation state definition.
 */
typedef struct retro_anim_state_def {
    const char *name;                     /**< "idle", "walk", "attack" */
    const retro_part_anim_t *part_anims;  /**< Array [part_count] */
    uint8_t duration;                     /**< State duration ticks (0 = infinite) */
    uint8_t next_state;                   /**< Auto-transition state index */
    uint8_t flags;                        /**< State flags */
    uint8_t _reserved;
} retro_anim_state_def_t;

/**
 * Animation set - all states for a composite sprite.
 */
typedef struct retro_anim_set {
    const retro_anim_state_def_t *states; /**< Array of state definitions */
    uint8_t state_count;                  /**< Number of states */
    uint8_t default_state;                /**< Initial state index */
} retro_anim_set_t;

/*============================================================================
 * PAGE FLIP CONSTANTS
 *============================================================================*/

/** Number of pages for page flipping (always 2) */
#define COMPOSITE_NUM_PAGES     2

/*============================================================================
 * SPRITE PART INSTANCE (Runtime)
 * 
 * Page-flip aware: Each part tracks VRAM state independently for each page.
 * When rendering to page N, use vram_addr[N], scratch_addr[N], etc.
 *============================================================================*/

/**
 * Runtime state for one sprite part.
 * 
 * Per-page state: vram_addr, background storage, and bg_saved are arrays[2] because
 * page flipping requires independent tracking for each page. When we return
 * to a page after 2 frames, we restore from that page's saved address.
 * 
 * Sprite data location:
 *   - VRAM cache: sprite_cache holds VRAM offset (traditional approach)
 *   - RAM sprites: sprite_ram holds far pointer (faster RAM→VRAM blit)
 *   
 * Use PART_FLAG_RAM_SPRITE in part definition to indicate RAM-based sprites.
 * RAM sprites use sprite_ram pointer; VRAM sprites use sprite_cache offset.
 */
typedef struct retro_part_instance {
    /* Shared state (same for both pages) */
    uint16_t sprite_cache;        /**< VRAM cache base for this part's frames (if VRAM) */
    uint16_t sprite_mirror;       /**< VRAM mirror offset (for FLIP_H) */
    uint8_t RETRO_FAR *sprite_ram;    /**< RAM sprite data pointer (if RAM-based) */
    
    /* Per-page state: arrays indexed by page (0 or 1) */
    uint16_t scratch_addr[COMPOSITE_NUM_PAGES];  /**< Background save slot per page */
    uint8_t RETRO_FAR *background_ram[COMPOSITE_NUM_PAGES]; /**< RAM background per page */
    uint16_t vram_addr[COMPOSITE_NUM_PAGES];     /**< Rendered screen position per page */
    uint8_t  bg_saved[COMPOSITE_NUM_PAGES];      /**< Was background saved on this page? */
    uint8_t  clip_top[COMPOSITE_NUM_PAGES];      /**< Top clip rows when bg was saved */
    uint8_t  clip_bottom[COMPOSITE_NUM_PAGES];   /**< Bottom clip rows when bg was saved */
    uint8_t  bg_x_offset[COMPOSITE_NUM_PAGES];   /**< X offset when bg was saved */
    
    /* Animation state (shared - animation is frame-based, not page-based) */
    uint8_t x_offset;         /**< Sub-pixel X offset (0-3) for unaligned blitters */
    uint8_t current_frame;    /**< Active frame index */
    uint8_t anim_timer;       /**< Countdown to next frame */
    uint8_t anim_dir;         /**< Animation direction for pingpong */
    uint8_t runtime_flags;    /**< PART_RT_* flags (visibility, dirty - shared) */
    uint8_t flip_flags;       /**< Runtime flip state */
} retro_part_instance_t;

/*============================================================================
 * COMPOSITE ACTOR INSTANCE (Runtime)
 *============================================================================*/

/**
 * Runtime state for a complete composite actor.
 */
typedef struct retro_composite_actor {
    /* Position (interpretation depends on coord_mode) */
    int16_t world_x;
    int16_t world_y;
    uint8_t coord_mode;       /**< ACTOR_COORD_WORLD or ACTOR_COORD_SCREEN */
    
    /* Velocity (for physics/movement) */
    int16_t vel_x;
    int16_t vel_y;
    
    /* Definitions (ROM pointers) */
    const retro_composite_def_t *def;
    const retro_anim_set_t *anims;
    
    /* Part instances */
    retro_part_instance_t parts[COMPOSITE_MAX_PARTS];
    
    /* Visibility state */
    uint8_t state;            /**< ACTOR_HIDDEN, ACTOR_VISIBLE, etc. */
    uint8_t was_visible;
    
    /* Animation state machine */
    uint8_t anim_state;       /**< Current state index */
    uint8_t anim_state_timer; /**< Countdown for state duration */
    uint8_t prev_anim_state;  /**< Previous state (for transitions) */
    
    /* Actor-wide flags */
    uint8_t actor_flags;
    
    /* Render order cache (part indices sorted by Y + z_order) */
    uint8_t render_order[COMPOSITE_MAX_PARTS];
    uint8_t visible_count;    /**< Number of visible parts */
    
    /* Palette animation */
    uint8_t palette_base;
    uint8_t palette_len;
    uint8_t palette_cycle_timer;
    uint8_t palette_cycle_speed;
    
    /* Screen stride for rendering */
    uint16_t screen_stride;
    
} retro_composite_actor_t;

/*============================================================================
 * VISIBILITY STATES (from actor.h)
 * Note: Do not define these if actor.h is included - use the enum from there
 *============================================================================*/

/* These values must match retro_actor_state_t from actor.h */
#define COMPOSITE_STATE_HIDDEN    0
#define COMPOSITE_STATE_VISIBLE   1
#define COMPOSITE_STATE_ENTERING  2
#define COMPOSITE_STATE_EXITING   3

#endif /* RETRO_COMPOSITE_TYPES_H */
