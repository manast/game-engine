/*
 * collision_types.h - Type definitions for collision detection system
 * 
 * This file contains all the fundamental types used by the collision system:
 * - AABB (Axis-Aligned Bounding Box)
 * - Collision layers and masks for filtering
 * - Tile collision types (solid, platform, etc.)
 * - Result structures for collision queries
 * 
 * Part of the Retro Game Engine collision subsystem.
 */

#ifndef RETRO_COLLISION_TYPES_H
#define RETRO_COLLISION_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * COLLISION LAYERS - Bitmask filtering for collision groups
 *============================================================================*/

/* 
 * Predefined collision layers (can be combined with |)
 * Example: player collides with enemies and pickups:
 *   player.layer = COLLISION_LAYER_PLAYER
 *   player.mask = COLLISION_LAYER_ENEMY | COLLISION_LAYER_PICKUP
 */
#define COLLISION_LAYER_NONE      0x00
#define COLLISION_LAYER_PLAYER    0x01
#define COLLISION_LAYER_ENEMY     0x02
#define COLLISION_LAYER_BULLET    0x04
#define COLLISION_LAYER_PICKUP    0x08
#define COLLISION_LAYER_PLATFORM  0x10
#define COLLISION_LAYER_TRIGGER   0x20
#define COLLISION_LAYER_CUSTOM1   0x40
#define COLLISION_LAYER_CUSTOM2   0x80
#define COLLISION_LAYER_ALL       0xFF

/*============================================================================
 * TILE COLLISION TYPES
 *============================================================================*/

/*
 * Tile collision classification
 * 
 * TILE_COLLISION_NONE:     Background tile, no collision
 * TILE_COLLISION_SOLID:    Fully solid block, collides from all sides
 * TILE_COLLISION_PLATFORM: One-way platform (solid from above only)
 * TILE_COLLISION_SLOPE_L:  Future: 45° slope ascending left to right
 * TILE_COLLISION_SLOPE_R:  Future: 45° slope ascending right to left
 * TILE_COLLISION_MASK:     Future: Per-pixel collision mask
 */
typedef enum {
    TILE_COLLISION_NONE = 0,
    TILE_COLLISION_SOLID,
    TILE_COLLISION_PLATFORM,
    /* Reserved for future: slopes, masks */
    TILE_COLLISION_SLOPE_L,
    TILE_COLLISION_SLOPE_R,
    TILE_COLLISION_MASK
} retro_tile_collision_t;

/*============================================================================
 * AXIS-ALIGNED BOUNDING BOX (AABB)
 *============================================================================*/

/*
 * AABB structure for collision detection
 * 
 * Uses x,y as top-left corner with width,height for consistency
 * with the rest of the engine (viewport, rect, etc.)
 */
typedef struct {
    int16_t x;              /* Left edge (world coordinates) */
    int16_t y;              /* Top edge (world coordinates) */
    uint16_t width;         /* Box width in pixels */
    uint16_t height;        /* Box height in pixels */
} retro_aabb_t;

/*============================================================================
 * COLLISION BOX - Extended AABB with metadata
 *============================================================================*/

/*
 * Collision box with layer/mask filtering and user data
 * 
 * This is what gets registered with the collision system.
 * The layer/mask system works bidirectionally:
 *   Collision occurs if: (a.layer & b.mask) || (b.layer & a.mask)
 * 
 * user_data can point to the owning actor/entity for callbacks.
 */
typedef struct retro_collision_box {
    retro_aabb_t aabb;      /* Bounding box */
    uint8_t layer;          /* What layer this box is on */
    uint8_t mask;           /* What layers this box collides with */
    uint8_t active;         /* Is this box participating in collisions? */
    uint8_t _pad;           /* Alignment padding */
    void *user_data;        /* Pointer to owning actor/entity */
    
    /* For internal spatial grid tracking */
    int8_t grid_x;          /* Current grid cell X (-1 if not in grid) */
    int8_t grid_y;          /* Current grid cell Y (-1 if not in grid) */
    uint16_t _reserved;     /* Future use */
} retro_collision_box_t;

/*============================================================================
 * COLLISION DIRECTION FLAGS
 *============================================================================*/

/*
 * Direction flags indicating which side(s) a collision occurred on
 * Can be combined for corner collisions
 */
#define COLLISION_DIR_NONE    0x00
#define COLLISION_DIR_LEFT    0x01
#define COLLISION_DIR_RIGHT   0x02
#define COLLISION_DIR_TOP     0x04
#define COLLISION_DIR_BOTTOM  0x08

/*============================================================================
 * COLLISION RESULT STRUCTURES
 *============================================================================*/

/*
 * Result of a single collision test
 */
typedef struct {
    uint8_t collided;           /* Did a collision occur? (0/1) */
    uint8_t direction;          /* Direction flags (COLLISION_DIR_*) */
    int16_t overlap_x;          /* X overlap (penetration depth, signed) */
    int16_t overlap_y;          /* Y overlap (penetration depth, signed) */
    retro_collision_box_t *other; /* The box we collided with (NULL if tile) */
    int16_t tile_x;             /* Tile X if collided with tile (-1 otherwise) */
    int16_t tile_y;             /* Tile Y if collided with tile (-1 otherwise) */
    retro_tile_collision_t tile_type; /* Type of tile collided with */
} retro_collision_result_t;

/*
 * Multiple collision results (for queries returning many hits)
 * 
 * The caller provides the results array; the system fills it.
 */
typedef struct {
    retro_collision_result_t *results;  /* Array of results */
    uint16_t max_results;               /* Array capacity */
    uint16_t count;                     /* Number of hits found */
    uint8_t truncated;                  /* Was result list truncated? */
} retro_collision_query_t;

/*============================================================================
 * MOVEMENT RESULT - For physics/platformer movement
 *============================================================================*/

/*
 * Result of attempting to move a collision box
 * 
 * This is used by the sweep/resolution functions to report
 * where the box actually ended up and what it hit.
 */
typedef struct {
    int16_t final_x;            /* Final X position after collision */
    int16_t final_y;            /* Final Y position after collision */
    int16_t remaining_dx;       /* Remaining X movement (if blocked) */
    int16_t remaining_dy;       /* Remaining Y movement (if blocked) */
    uint8_t blocked_x;          /* Was movement blocked horizontally? */
    uint8_t blocked_y;          /* Was movement blocked vertically? */
    uint8_t on_ground;          /* Is the box resting on solid ground? */
    uint8_t hit_ceiling;        /* Did we hit something above? */
    retro_tile_collision_t ground_type;  /* Type of ground underneath */
} retro_move_result_t;

/*============================================================================
 * SPATIAL GRID CELL (Internal use)
 *============================================================================*/

/* Maximum boxes per grid cell (for static allocation) */
#define COLLISION_CELL_MAX_BOXES 8

typedef struct {
    retro_collision_box_t *boxes[COLLISION_CELL_MAX_BOXES];
    uint8_t count;
} retro_collision_cell_t;

/*============================================================================
 * COLLISION SYSTEM CONFIGURATION
 *============================================================================*/

/*
 * Configuration for initializing the collision system
 */
typedef struct {
    uint16_t world_width;       /* World width in pixels */
    uint16_t world_height;      /* World height in pixels */
    uint8_t cell_size;          /* Grid cell size (typically 16 or 32) */
    
    /* Tile collision data (optional, can be NULL for sprite-only) */
    const uint8_t *tile_collision_map;  /* Array of retro_tile_collision_t */
    uint16_t tile_map_width;            /* Width in tiles */
    uint16_t tile_map_height;           /* Height in tiles */
    uint8_t tile_size;                  /* Pixels per tile (typically 16) */
} retro_collision_config_t;

#ifdef __cplusplus
}
#endif

#endif /* RETRO_COLLISION_TYPES_H */
