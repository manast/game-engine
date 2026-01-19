# Composite Actor System

> **Status:** Design Specification  
> **Author:** Game Engine Team  
> **Date:** January 2026

## Overview

The Composite Actor System enables complex, multi-part sprites composed of smaller sprite components. This allows for:

- **Larger characters** beyond single 16×16 sprites
- **Irregular shapes** (L-shaped, T-shaped, etc.)
- **Independent animations** per part (legs walk while arms shoot)
- **Runtime mirroring** to save VRAM (store tilt_right, render tilt_left mirrored)
- **Hierarchical attachment** (exhaust flame follows ship)

## Design Goals

1. **Zero dynamic allocation** - All structures fit in static memory
2. **ROM-able definitions** - Sprite templates stored in `const` data
3. **VRAM efficient** - Mirroring at render time, not storage time
4. **DOS 16-bit compatible** - Small structs, 16-bit offsets
5. **Integrates with existing systems** - Tilemap, camera, collision

---

## Architecture

### Layer Diagram

```
┌─────────────────────────────────────────────────────────────┐
│                    Game Logic Layer                         │
│   (player controller, enemy AI, boss patterns)              │
└─────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────┐
│              Composite Actor System (NEW)                   │
│   - Part management                                         │
│   - Animation state machine                                 │
│   - Per-part frame control                                  │
│   - Mirror flag handling                                    │
└─────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────┐
│                 Existing Systems                            │
│   - Actor visibility (retro_actor.h)                        │
│   - VRAM assets (vram_assets.h)                             │
│   - Sprite blitters (modex_blit.h)                          │
│   - Palette cycling (palette.h)                             │
└─────────────────────────────────────────────────────────────┘
```

---

## Data Structures

### Sprite Part Definition (Static/ROM)

Defines one component of a composite sprite. This is **compile-time data**.

```c
/**
 * Flags for sprite part behavior
 */
#define PART_FLAG_NONE          0x00
#define PART_FLAG_FLIP_H        0x01  /* Horizontally flip this part */
#define PART_FLAG_FLIP_V        0x02  /* Vertically flip this part */
#define PART_FLAG_OPTIONAL      0x04  /* Can be disabled (e.g., destroyed arm) */
#define PART_FLAG_ANIM_LOOP     0x08  /* Animation loops (vs. play once) */
#define PART_FLAG_ANIM_PINGPONG 0x10  /* Animation ping-pongs */
#define PART_FLAG_BEHIND        0x20  /* Render behind other parts at same Y */

/**
 * Static definition of one sprite part within a composite
 */
typedef struct retro_part_def {
    int8_t offset_x;          /* X offset from actor origin (signed, -128 to +127) */
    int8_t offset_y;          /* Y offset from actor origin */
    uint8_t size;             /* VRAM_SIZE_4x4, VRAM_SIZE_8x8, VRAM_SIZE_16x16 */
    uint8_t frame_count;      /* Number of animation frames (1 = static) */
    uint8_t anim_speed;       /* Default ticks per frame (0 = no auto-anim) */
    uint8_t flags;            /* PART_FLAG_* */
    uint8_t z_order;          /* Render priority (lower = behind, 0-255) */
    uint8_t _reserved;        /* Padding for alignment */
} retro_part_def_t;
```

**Size:** 8 bytes per part

### Composite Sprite Definition (Static/ROM)

Template for a complete multi-part sprite. Stored in ROM/const.

```c
/**
 * Static definition of a complete composite sprite
 * Example: "player_ship", "boss_mech", "walking_enemy"
 */
typedef struct retro_composite_def {
    const char *name;                     /* Debug identifier */
    const retro_part_def_t *parts;        /* Array of part definitions */
    uint8_t part_count;                   /* Number of parts (max 8) */
    uint8_t bounding_width;               /* Collision/culling width */
    uint8_t bounding_height;              /* Collision/culling height */
    int8_t origin_x;                      /* Origin offset within bounding box */
    int8_t origin_y;                      /* (for centered sprites) */
    uint8_t _reserved[3];                 /* Padding */
} retro_composite_def_t;
```

**Size:** 16 bytes + pointer to parts array

### Animation Set Definition (Static/ROM)

Maps animation states to frame ranges for each part.

```c
/**
 * Frame range for one part in one animation state
 */
typedef struct retro_part_anim {
    uint8_t start_frame;      /* First frame index in this animation */
    uint8_t frame_count;      /* Number of frames (0 = use part default) */
    uint8_t speed;            /* Ticks per frame (0 = use part default) */
    uint8_t flags;            /* Override flags (PART_FLAG_FLIP_H, etc.) */
} retro_part_anim_t;

/**
 * Complete animation state definition
 * Maps state -> frame ranges for all parts
 */
typedef struct retro_anim_state_def {
    const char *name;                     /* "idle", "walk", "attack" */
    const retro_part_anim_t *part_anims;  /* Array [part_count] */
    uint8_t duration;                     /* State duration (0 = infinite) */
    uint8_t next_state;                   /* Auto-transition to this state */
    uint8_t flags;                        /* ANIM_STATE_LOOP, etc. */
    uint8_t _reserved;
} retro_anim_state_def_t;

/**
 * Animation set - all states for a composite sprite
 */
typedef struct retro_anim_set {
    const retro_anim_state_def_t *states;
    uint8_t state_count;
    uint8_t default_state;
} retro_anim_set_t;
```

### Sprite Part Instance (Runtime)

Runtime state for one part of an actor instance.

```c
/**
 * Runtime state for one sprite part
 */
typedef struct retro_part_instance {
    /* VRAM addresses */
    uint16_t sprite_cache;    /* Base VRAM offset for this part's frames */
    uint16_t scratch_addr;    /* Background save slot */
    uint16_t vram_addr;       /* Current rendered screen position */
    
    /* Animation state */
    uint8_t current_frame;    /* Active frame index */
    uint8_t anim_timer;       /* Countdown to next frame */
    
    /* Runtime flags */
    uint8_t runtime_flags;    /* PART_RT_VISIBLE, PART_RT_DIRTY, etc. */
    uint8_t flip_flags;       /* Runtime flip state (can differ from def) */
} retro_part_instance_t;
```

**Size:** 12 bytes per part

**Runtime flags:**

```c
#define PART_RT_VISIBLE     0x01  /* Part is on-screen */
#define PART_RT_DIRTY       0x02  /* Needs redraw */
#define PART_RT_BG_SAVED    0x04  /* Background has been saved */
#define PART_RT_DISABLED    0x08  /* Part disabled (e.g., destroyed) */
```

### Composite Actor Instance (Runtime)

Full runtime state for a composite actor.

```c
#define COMPOSITE_MAX_PARTS 8

/**
 * Runtime state for a complete composite actor
 */
typedef struct retro_composite_actor {
    /* World position */
    int16_t world_x;
    int16_t world_y;
    
    /* Velocity (optional, for physics) */
    int16_t vel_x;
    int16_t vel_y;
    
    /* Definitions (ROM pointers) */
    const retro_composite_def_t *def;
    const retro_anim_set_t *anims;        /* NULL if no state machine */
    
    /* Part instances */
    retro_part_instance_t parts[COMPOSITE_MAX_PARTS];
    
    /* Visibility state (for culling) */
    uint8_t state;            /* ACTOR_HIDDEN, ACTOR_VISIBLE, etc. */
    uint8_t was_visible;
    
    /* Animation state machine */
    uint8_t anim_state;       /* Current state index */
    uint8_t anim_state_timer; /* Countdown for state duration */
    
    /* Actor-wide flags */
    uint8_t actor_flags;      /* ACTOR_FLAG_FLIP_H (mirrors all parts) */
    uint8_t _reserved[3];
    
    /* Render order cache (part indices sorted by Y + z_order) */
    uint8_t render_order[COMPOSITE_MAX_PARTS];
    
    /* Palette animation (optional) */
    uint8_t palette_base;     /* First palette index used by this actor */
    uint8_t palette_len;      /* Number of palette entries */
    uint8_t palette_cycle_timer;
    uint8_t palette_cycle_speed; /* 0 = disabled */
    
} retro_composite_actor_t;
```

**Size:** ~128 bytes per actor instance

**Actor-wide flags:**

```c
#define ACTOR_FLAG_FLIP_H       0x01  /* Mirror entire actor horizontally */
#define ACTOR_FLAG_FLIP_V       0x02  /* Mirror entire actor vertically */
#define ACTOR_FLAG_ACTIVE       0x04  /* Actor is active in game */
#define ACTOR_FLAG_PALETTE_ANIM 0x08  /* Palette animation enabled */
```

---

## Mirroring System

### The Problem

A player ship has 3 visual states:
- Center (facing forward)
- Tilted right
- Tilted left (mirror of tilted right)

**Naive approach:** Store 3 separate sprites = 3 × 288 bytes = 864 bytes VRAM

**Optimized approach:** Store 2 sprites + mirror at render time = 2 × 288 bytes = 576 bytes VRAM (33% savings)

### Mirroring Levels

```
┌─────────────────────────────────────────────────────────────┐
│ Level 1: Actor-wide flip (ACTOR_FLAG_FLIP_H)                │
│   - Mirrors ALL parts                                       │
│   - Also mirrors part offsets                               │
│   - Use case: Character facing left vs right                │
├─────────────────────────────────────────────────────────────┤
│ Level 2: Part-specific flip (part.flip_flags)               │
│   - Mirrors individual part                                 │
│   - Does NOT affect other parts                             │
│   - Use case: Tilted ship (body tilts, exhaust doesn't)     │
├─────────────────────────────────────────────────────────────┤
│ Level 3: Animation state flip (retro_part_anim.flags)       │
│   - Flip applied during specific animation                  │
│   - Use case: Attack animation uses mirrored arm            │
└─────────────────────────────────────────────────────────────┘
```

### Offset Mirroring

When `ACTOR_FLAG_FLIP_H` is set, part offsets are mirrored around the actor origin:

```
Original (facing right):       Mirrored (facing left):
                              
    [head]                         [head]
[arm]  [body]  [gun]          [gun]  [body]  [arm]
    [legs]                         [legs]
    
Part offsets:                  Mirrored offsets:
  head: (0, -16)                 head: (0, -16)      [unchanged]
  arm:  (-12, 0)                 arm:  (+12, 0)      [X negated]
  body: (0, 0)                   body: (0, 0)        [unchanged]
  gun:  (+12, 0)                 gun:  (-12, 0)      [X negated]
  legs: (0, +16)                 legs: (0, +16)      [unchanged]
```

**Formula:**
```c
int16_t render_offset_x = part_def->offset_x;
if (actor->actor_flags & ACTOR_FLAG_FLIP_H) {
    render_offset_x = -render_offset_x - part_width + actor_width;
}
```

### Blitter Selection

The render function selects the appropriate blitter based on flip flags:

```c
uint8_t flip = part->flip_flags;
if (actor->actor_flags & ACTOR_FLAG_FLIP_H) {
    flip ^= PART_FLAG_FLIP_H;  /* Toggle horizontal flip */
}

if (flip & PART_FLAG_FLIP_H) {
    /* Use mirrored blitter - reads from mirror mask offset */
    modex_sprite_blit_aligned_mirror_strided(vram_addr, sprite_mirror_cache, stride, stride);
} else {
    /* Use normal blitter */
    modex_sprite_blit_aligned_strided(vram_addr, sprite_cache, stride, stride);
}
```

### VRAM Layout for Mirrored Sprites

Sprites that need mirroring are stored as `VRAM_ASSET_SPRITE_MIRROR`:

```
Normal sprite (288 bytes):
┌──────────────────────────────────────────────────────┐
│ Rows 0-15: [mask_L, pix0, pix1, pix2, pix3, mask_R]  │
│            × 16 rows × screen_stride spacing         │
└──────────────────────────────────────────────────────┘
       ↑ mask_L for normal blit    ↑ mask_R for mirror blit

Blitter uses:
  - Normal:  Reads mask from offset +0, pixels from +1
  - Mirrored: Reads mask from offset +5, pixels from +1 (reversed)
```

---

## Animation System

### Frame Indexing

Each part has its own frame array in VRAM cache:

```
Part 0 (ship body): frames 0-2
  Frame 0: center     @ cache + 0
  Frame 1: tilt_right @ cache + 288
  Frame 2: (unused, tilt_left is frame 1 mirrored)

Part 1 (exhaust): frames 0-1  
  Frame 0: flame_a    @ cache + 0
  Frame 1: flame_b    @ cache + 288
```

### Animation State Machine

```c
/* Example: Player ship animation states */
enum {
    SHIP_ANIM_IDLE = 0,      /* Center, exhaust animating */
    SHIP_ANIM_TILT_LEFT,     /* Tilted, moving left */
    SHIP_ANIM_TILT_RIGHT,    /* Tilted, moving right */
    SHIP_ANIM_BOOST,         /* Center, fast exhaust */
    SHIP_ANIM_DAMAGED,       /* Flash + smoke */
};

/* State definitions */
static const retro_part_anim_t ship_idle_anims[] = {
    /* Part 0 (body): frame 0, no animation */
    { .start_frame = 0, .frame_count = 1, .speed = 0, .flags = 0 },
    /* Part 1 (exhaust): frames 0-1, animate at speed 4 */
    { .start_frame = 0, .frame_count = 2, .speed = 4, .flags = PART_FLAG_ANIM_LOOP },
};

static const retro_part_anim_t ship_tilt_left_anims[] = {
    /* Part 0 (body): frame 1 (tilt_right) MIRRORED */
    { .start_frame = 1, .frame_count = 1, .speed = 0, .flags = PART_FLAG_FLIP_H },
    /* Part 1 (exhaust): same as idle */
    { .start_frame = 0, .frame_count = 2, .speed = 4, .flags = PART_FLAG_ANIM_LOOP },
};

static const retro_part_anim_t ship_tilt_right_anims[] = {
    /* Part 0 (body): frame 1 (tilt_right) normal */
    { .start_frame = 1, .frame_count = 1, .speed = 0, .flags = 0 },
    /* Part 1 (exhaust): same as idle */
    { .start_frame = 0, .frame_count = 2, .speed = 4, .flags = PART_FLAG_ANIM_LOOP },
};
```

### Animation Transitions

```c
/* In game logic */
if (moving_left) {
    retro_composite_set_state(&player, SHIP_ANIM_TILT_LEFT);
} else if (moving_right) {
    retro_composite_set_state(&player, SHIP_ANIM_TILT_RIGHT);
} else {
    retro_composite_set_state(&player, SHIP_ANIM_IDLE);
}
```

---

## Rendering Pipeline

### Per-Frame Update Flow

```
1. VISIBILITY CHECK
   └─ Is actor bounding box on screen?
      ├─ No  → Skip actor entirely
      └─ Yes → Continue to step 2

2. PART VISIBILITY
   └─ For each part:
      └─ Calculate screen position (world + offset ± mirror)
         └─ Mark PART_RT_VISIBLE or clear

3. ANIMATION UPDATE
   └─ For each visible part:
      └─ Decrement anim_timer
         └─ If 0: advance frame, reset timer

4. VRAM ADDRESS CALCULATION
   └─ For each visible part:
      └─ Calculate vram_addr from screen position
      └─ Mark PART_RT_DIRTY if vram_addr changed

5. RENDER ORDER SORT
   └─ Sort visible parts by (world_y + offset_y + z_order)
   └─ Store in render_order[] array
```

### Render Execution (During VBLANK)

```
1. RESTORE PHASE (reverse render order)
   └─ For each part with PART_RT_BG_SAVED:
      └─ Restore background from scratch

2. SAVE PHASE (render order)
   └─ For each visible part:
      └─ Save background to scratch
      └─ Set PART_RT_BG_SAVED

3. DRAW PHASE (render order)
   └─ For each visible part:
      └─ Select sprite frame
      └─ Select blitter (normal vs mirrored)
      └─ Blit sprite
```

---

## API Reference

### Initialization

```c
/**
 * Initialize a composite actor from a definition.
 * 
 * @param actor     Actor instance to initialize
 * @param def       Static composite definition
 * @param anims     Animation set (NULL for no state machine)
 * @return          0 on success, -1 on error
 */
int retro_composite_init(retro_composite_actor_t *actor,
                         const retro_composite_def_t *def,
                         const retro_anim_set_t *anims);

/**
 * Set VRAM cache addresses for actor parts.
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
```

### Position and Movement

```c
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
 * Set actor-wide flip state.
 * Affects all parts and their offsets.
 */
void retro_composite_set_flip(retro_composite_actor_t *actor,
                               uint8_t flip_h, uint8_t flip_v);
```

### Animation Control

```c
/**
 * Set animation state (triggers transition).
 */
void retro_composite_set_state(retro_composite_actor_t *actor,
                                uint8_t state_index);

/**
 * Manually set a specific part's frame.
 * Overrides animation state for that part.
 */
void retro_composite_set_part_frame(retro_composite_actor_t *actor,
                                     uint8_t part_index,
                                     uint8_t frame);

/**
 * Manually set a part's flip flags.
 * Combines with actor-wide flip.
 */
void retro_composite_set_part_flip(retro_composite_actor_t *actor,
                                    uint8_t part_index,
                                    uint8_t flip_flags);

/**
 * Enable/disable a part (for destructible parts).
 */
void retro_composite_set_part_enabled(retro_composite_actor_t *actor,
                                       uint8_t part_index,
                                       uint8_t enabled);
```

### Update and Render

```c
/**
 * Update actor visibility, animation, and VRAM addresses.
 * Call once per frame before rendering.
 *
 * @param actor     Actor to update
 * @param viewport  Current viewport for culling
 * @return          Bitmask of parts needing render
 */
uint8_t retro_composite_update(retro_composite_actor_t *actor,
                                const retro_viewport_t *viewport);

/**
 * Restore all part backgrounds.
 * Call during VBLANK before saving new backgrounds.
 */
void retro_composite_restore(retro_composite_actor_t *actor,
                              uint16_t screen_stride);

/**
 * Save backgrounds and draw all visible parts.
 * Call during VBLANK after restore.
 *
 * @param actor         Actor to render
 * @param tilemap       Tilemap for VRAM address calculation
 * @param screen_stride Screen stride for blitters
 */
void retro_composite_render(retro_composite_actor_t *actor,
                             const retro_modex_tilemap_t *tilemap,
                             uint16_t screen_stride);
```

### Palette Animation

```c
/**
 * Configure palette cycling for the actor.
 */
void retro_composite_set_palette_cycle(retro_composite_actor_t *actor,
                                        uint8_t palette_base,
                                        uint8_t palette_len,
                                        uint8_t speed);

/**
 * Update palette animation (call once per frame).
 * Actually modifies VGA palette registers.
 */
void retro_composite_update_palette(retro_composite_actor_t *actor,
                                     const uint8_t *base_palette);
```

---

## Usage Examples

### Example 1: Player Ship (Shmup)

```c
/*========================================================================
 * SPRITE DEFINITIONS (ROM)
 *========================================================================*/

/* Part definitions */
static const retro_part_def_t ship_parts[] = {
    /* Part 0: Main body - 3 frames (center, tilt_right, unused) */
    { 
        .offset_x = 0, .offset_y = 0,
        .size = VRAM_SIZE_16x16,
        .frame_count = 2,   /* center + tilt (tilt_left is mirrored) */
        .anim_speed = 0,    /* No auto-animation */
        .flags = 0,
        .z_order = 10
    },
    /* Part 1: Exhaust flame - 2 frames, loops */
    {
        .offset_x = 0, .offset_y = 12,
        .size = VRAM_SIZE_16x16,
        .frame_count = 2,
        .anim_speed = 4,
        .flags = PART_FLAG_ANIM_LOOP,
        .z_order = 5        /* Behind body */
    },
};

static const retro_composite_def_t ship_def = {
    .name = "player_ship",
    .parts = ship_parts,
    .part_count = 2,
    .bounding_width = 16,
    .bounding_height = 28,
    .origin_x = 8,
    .origin_y = 8
};

/*========================================================================
 * ANIMATION STATES
 *========================================================================*/

/* IDLE: center body, exhaust animates */
static const retro_part_anim_t ship_idle[] = {
    { .start_frame = 0, .frame_count = 1, .speed = 0, .flags = 0 },
    { .start_frame = 0, .frame_count = 2, .speed = 4, .flags = PART_FLAG_ANIM_LOOP },
};

/* TILT LEFT: tilt_right frame MIRRORED */
static const retro_part_anim_t ship_tilt_l[] = {
    { .start_frame = 1, .frame_count = 1, .speed = 0, .flags = PART_FLAG_FLIP_H },
    { .start_frame = 0, .frame_count = 2, .speed = 4, .flags = PART_FLAG_ANIM_LOOP },
};

/* TILT RIGHT: tilt_right frame normal */
static const retro_part_anim_t ship_tilt_r[] = {
    { .start_frame = 1, .frame_count = 1, .speed = 0, .flags = 0 },
    { .start_frame = 0, .frame_count = 2, .speed = 4, .flags = PART_FLAG_ANIM_LOOP },
};

static const retro_anim_state_def_t ship_states[] = {
    { .name = "idle",    .part_anims = ship_idle,   .duration = 0, .next_state = 0 },
    { .name = "tilt_l",  .part_anims = ship_tilt_l, .duration = 0, .next_state = 0 },
    { .name = "tilt_r",  .part_anims = ship_tilt_r, .duration = 0, .next_state = 0 },
};

static const retro_anim_set_t ship_anims = {
    .states = ship_states,
    .state_count = 3,
    .default_state = 0
};

/*========================================================================
 * GAME CODE
 *========================================================================*/

static retro_composite_actor_t g_player;

void game_init(void) {
    /* Initialize actor */
    retro_composite_init(&g_player, &ship_def, &ship_anims);
    
    /* Set VRAM cache addresses (after loading sprites) */
    retro_composite_set_part_cache(&g_player, 0, body_cache, body_scratch);
    retro_composite_set_part_cache(&g_player, 1, exhaust_cache, exhaust_scratch);
    
    /* Initial position */
    retro_composite_set_position(&g_player, 160, 180);
    
    /* Enable exhaust palette cycling (colors 64-79) */
    retro_composite_set_palette_cycle(&g_player, 64, 16, 2);
}

void game_update(void) {
    /* Movement */
    if (key_left) {
        retro_composite_move(&g_player, -4, 0);
        retro_composite_set_state(&g_player, 1);  /* TILT_L */
    } else if (key_right) {
        retro_composite_move(&g_player, 4, 0);
        retro_composite_set_state(&g_player, 2);  /* TILT_R */
    } else {
        retro_composite_set_state(&g_player, 0);  /* IDLE */
    }
    
    /* Update visibility and animation */
    retro_composite_update(&g_player, &viewport);
    
    /* Update palette animation */
    retro_composite_update_palette(&g_player, base_palette);
}

void game_render(void) {
    /* During VBLANK */
    retro_composite_restore(&g_player, SCREEN_STRIDE);
    retro_composite_render(&g_player, &tilemap, SCREEN_STRIDE);
}
```

### Example 2: Walking Character (Platformer)

```c
/*
 * Character composed of:
 *   - Head (8x8) - can look left/right independently
 *   - Body (16x16) - main torso
 *   - Legs (16x16) - walk cycle animation
 *
 *       [head]        
 *       [body]        
 *       [legs]        
 */

static const retro_part_def_t char_parts[] = {
    { .offset_x = 4, .offset_y = -8, .size = VRAM_SIZE_8x8,
      .frame_count = 2, .z_order = 20 },   /* head: forward, look_up */
    { .offset_x = 0, .offset_y = 0, .size = VRAM_SIZE_16x16,
      .frame_count = 1, .z_order = 10 },   /* body: static */
    { .offset_x = 0, .offset_y = 16, .size = VRAM_SIZE_16x16,
      .frame_count = 4, .z_order = 5 },    /* legs: 4-frame walk cycle */
};

/* WALK animation: legs cycle, body static, head forward */
static const retro_part_anim_t walk_anim[] = {
    { .start_frame = 0, .frame_count = 1, .speed = 0, .flags = 0 },       /* head */
    { .start_frame = 0, .frame_count = 1, .speed = 0, .flags = 0 },       /* body */
    { .start_frame = 0, .frame_count = 4, .speed = 6, .flags = PART_FLAG_ANIM_LOOP }, /* legs */
};

/* Character facing: use ACTOR_FLAG_FLIP_H for left/right */
if (facing_left) {
    retro_composite_set_flip(&character, 1, 0);
} else {
    retro_composite_set_flip(&character, 0, 0);
}
```

### Example 3: Boss with Destructible Parts

```c
/*
 * Boss with arms that can be destroyed:
 *
 *       [head]
 *  [arm][body][arm]
 *       [legs]
 */

static const retro_part_def_t boss_parts[] = {
    { .offset_x = 0,   .offset_y = -24, .size = VRAM_SIZE_16x16, /* head */ },
    { .offset_x = -20, .offset_y = 0,   .size = VRAM_SIZE_8x8,   /* left arm */
      .flags = PART_FLAG_OPTIONAL },
    { .offset_x = 0,   .offset_y = 0,   .size = VRAM_SIZE_16x16, /* body */ },
    { .offset_x = 20,  .offset_y = 0,   .size = VRAM_SIZE_8x8,   /* right arm */
      .flags = PART_FLAG_OPTIONAL },
    { .offset_x = 0,   .offset_y = 24,  .size = VRAM_SIZE_16x16, /* legs */ },
};

/* When arm is destroyed */
void boss_destroy_arm(retro_composite_actor_t *boss, int arm_index) {
    retro_composite_set_part_enabled(boss, arm_index, 0);
    spawn_explosion(boss->world_x + boss->def->parts[arm_index].offset_x,
                    boss->world_y + boss->def->parts[arm_index].offset_y);
}
```

---

## Memory Budget

### Per-Actor Memory

| Component | Size | Notes |
|-----------|------|-------|
| Base actor fields | 24 bytes | Position, velocity, pointers, flags |
| Part instances (×8 max) | 96 bytes | 12 bytes × 8 parts |
| Render order cache | 8 bytes | Sorted part indices |
| Palette animation | 4 bytes | Cycle state |
| **Total per actor** | **~132 bytes** | |

### VRAM Budget (per part)

| Asset Type | Size (16×16) | Notes |
|------------|--------------|-------|
| Normal sprite frame | 288 bytes | With mask |
| Mirrored sprite frame | 320 bytes | With both masks |
| Scratch slot | 64 bytes | Background save |

**Example: Player ship (2 parts, 4 frames total)**
- Body: 2 frames × 320 bytes = 640 bytes (mirrored for tilt)
- Exhaust: 2 frames × 288 bytes = 576 bytes
- Scratch: 2 × 64 bytes = 128 bytes
- **Total VRAM: 1,344 bytes**

---

## Integration Points

### With VRAM Assets Manager

```c
/* Define sheets for composite actor parts */
static const vram_sheet_def_t ship_body_sheet = {
    .name = "ship_body",
    .type = VRAM_ASSET_SPRITE_MIRROR,  /* Needs mirroring */
    .size = VRAM_SIZE_16x16,
    .count = 2,  /* center + tilt */
    .data = ship_body_data,
};

static const vram_sheet_def_t ship_exhaust_sheet = {
    .name = "ship_exhaust",
    .type = VRAM_ASSET_SPRITE,  /* No mirroring needed */
    .size = VRAM_SIZE_16x16,
    .count = 2,
    .data = ship_exhaust_data,
};

/* Load and wire up */
retro_vram_assets_load_sheet(&assets, &ship_body_sheet);
retro_vram_assets_load_sheet(&assets, &ship_exhaust_sheet);

uint16_t body_cache = retro_vram_assets_get_offset(&assets, &ship_body_sheet, 0);
uint16_t exhaust_cache = retro_vram_assets_get_offset(&assets, &ship_exhaust_sheet, 0);

retro_composite_set_part_cache(&player, 0, body_cache, scratch0);
retro_composite_set_part_cache(&player, 1, exhaust_cache, scratch1);
```

### With Collision System

```c
/* Use composite's bounding box for collision */
retro_collision_box_t player_box;
retro_collision_box_init(&player_box,
                          g_player.world_x - g_player.def->origin_x,
                          g_player.world_y - g_player.def->origin_y,
                          g_player.def->bounding_width,
                          g_player.def->bounding_height,
                          COLLISION_LAYER_PLAYER,
                          COLLISION_LAYER_ENEMY);
```

### With Camera System

```c
/* Camera follows composite actor */
retro_camera_set_target(&camera, &g_player.world_x, &g_player.world_y);
```

---

## Future Extensions

1. **Skeletal animation** - Parts connected by joints with rotation
2. **Particle emitters** - Parts that spawn particle effects
3. **Shadow casting** - Auto-generate shadow parts
4. **Hit flash** - Palette manipulation on damage
5. **Sprite scaling** - Zoom parts in/out (for depth or power-ups)

---

## File Organization

```
engine/
├── include/retro/
│   ├── composite_actor.h      # Public API
│   └── composite_types.h      # Type definitions
└── src/composite/
    ├── composite_actor.c      # Core implementation
    ├── composite_anim.c       # Animation state machine
    └── composite_render.c     # Rendering pipeline
```
