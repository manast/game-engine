/*
 * collision.h - Fast modular collision detection system
 * 
 * Architecture overview:
 * 
 * 1. BROAD PHASE (Spatial Grid)
 *    - World divided into cells matching tile size (typically 16x16)
 *    - O(1) insertion/removal, O(k) neighbor query where k = sprites in nearby cells
 *    - Memory: (world_w / cell_size) * (world_h / cell_size) * sizeof(cell)
 * 
 * 2. NARROW PHASE (AABB Tests)
 *    - Fast axis-aligned bounding box intersection
 *    - Inline functions for maximum performance
 *    - Returns overlap/penetration depth for resolution
 * 
 * 3. TILE COLLISION
 *    - Direct lookup from tile collision map (O(1))
 *    - Supports solid, platform, and future slope types
 *    - Integrates with tilemap scroll system
 * 
 * 4. LAYER FILTERING
 *    - 8-bit layer + 8-bit mask per collision box
 *    - Collision only if (a.layer & b.mask) || (b.layer & a.mask)
 *    - Eliminates unnecessary narrow-phase tests
 * 
 * Usage example:
 * 
 *   retro_collision_t col;
 *   retro_collision_config_t cfg = {
 *       .world_width = 960, .world_height = 320,
 *       .cell_size = 16,
 *       .tile_collision_map = my_tiles, .tile_map_width = 60, ...
 *   };
 *   retro_collision_init(&col, &cfg);
 *   
 *   // Register a sprite
 *   retro_collision_box_t player_box;
 *   retro_collision_box_init(&player_box, x, y, 16, 16,
 *                            COLLISION_LAYER_PLAYER,
 *                            COLLISION_LAYER_ENEMY | COLLISION_LAYER_PICKUP);
 *   retro_collision_add(&col, &player_box);
 *   
 *   // Each frame, after moving:
 *   retro_collision_update(&col, &player_box);
 *   
 *   // Query for collisions
 *   retro_collision_result_t results[8];
 *   int count = retro_collision_test_box(&col, &player_box, results, 8);
 */

#ifndef RETRO_COLLISION_H
#define RETRO_COLLISION_H

#include <stdint.h>
#include "collision_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * COLLISION SYSTEM STATE
 *============================================================================*/

/* Maximum grid dimensions (64x64 cells = 1024x1024 pixels at 16px cells) */
/* Maximum grid dimensions for static allocation.
 * For DOS (16-bit), we must stay under 64KB struct limit.
 * At 16px cells: 320x200 screen = 20x13 cells.
 * Allow 2x for scrolling: 40x26 = 1040 cells.
 * Each cell = 8 pointers (32 bytes on DOS) + 1 byte = ~33 bytes.
 * 40x26x33 = ~34KB, well within 64KB limit.
 */
#define COLLISION_MAX_GRID_W 40
#define COLLISION_MAX_GRID_H 26

/*
 * Main collision system state
 * 
 * Contains the spatial grid and tile collision configuration.
 * Designed for static allocation (no malloc).
 */
typedef struct {
    /* Grid dimensions */
    uint8_t grid_width;         /* Number of cells horizontally */
    uint8_t grid_height;        /* Number of cells vertically */
    uint8_t cell_size;          /* Pixels per cell */
    uint8_t tile_size;          /* Pixels per tile (for tile collisions) */
    
    /* World dimensions */
    uint16_t world_width;
    uint16_t world_height;
    
    /* Spatial grid (2D array of cells) */
    retro_collision_cell_t grid[COLLISION_MAX_GRID_H][COLLISION_MAX_GRID_W];
    
    /* Tile collision data */
    const uint8_t *tile_map;    /* Tile collision types (can be NULL) */
    uint16_t tile_map_width;
    uint16_t tile_map_height;
    
    /* Statistics (for debugging/benchmarking) */
    uint32_t broad_phase_tests;
    uint32_t narrow_phase_tests;
    uint32_t tile_tests;
} retro_collision_t;

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/*
 * Initialize the collision system
 * 
 * @param col    Collision system state (caller-allocated)
 * @param config Configuration parameters
 * @return       0 on success, -1 on invalid config
 */
int retro_collision_init(retro_collision_t *col,
                         const retro_collision_config_t *config);

/*
 * Reset the collision system (clear all registered boxes)
 */
void retro_collision_reset(retro_collision_t *col);

/*
 * Clear statistics counters
 */
void retro_collision_reset_stats(retro_collision_t *col);

/*============================================================================
 * COLLISION BOX MANAGEMENT
 *============================================================================*/

/*
 * Initialize a collision box
 * 
 * @param box       The box to initialize
 * @param x, y      World position (top-left corner)
 * @param w, h      Dimensions
 * @param layer     What layer this box belongs to
 * @param mask      What layers this box collides with
 */
void retro_collision_box_init(retro_collision_box_t *box,
                               int16_t x, int16_t y,
                               uint16_t w, uint16_t h,
                               uint8_t layer, uint8_t mask);

/*
 * Set collision box position
 */
void retro_collision_box_set_pos(retro_collision_box_t *box,
                                  int16_t x, int16_t y);

/*
 * Move collision box by delta
 */
void retro_collision_box_move(retro_collision_box_t *box,
                               int16_t dx, int16_t dy);

/*
 * Add a collision box to the spatial grid
 * 
 * @param col   Collision system
 * @param box   Box to add (must remain valid while in grid)
 * @return      0 on success, -1 if cell is full
 */
int retro_collision_add(retro_collision_t *col, retro_collision_box_t *box);

/*
 * Remove a collision box from the spatial grid
 */
void retro_collision_remove(retro_collision_t *col, retro_collision_box_t *box);

/*
 * Update a collision box's position in the grid
 * 
 * Call this after moving a box. It will only modify the grid
 * if the box has moved to a different cell.
 */
void retro_collision_update(retro_collision_t *col, retro_collision_box_t *box);

/*============================================================================
 * AABB TESTS (Narrow Phase)
 *============================================================================*/

/*
 * Test if two AABBs intersect
 * 
 * @return 1 if intersecting, 0 otherwise
 */
int retro_aabb_intersects(const retro_aabb_t *a, const retro_aabb_t *b);

/*
 * Test AABB intersection and get overlap
 * 
 * @param a, b        The two boxes to test
 * @param overlap_x   Output: X penetration depth (negative = a is left of b)
 * @param overlap_y   Output: Y penetration depth (negative = a is above b)
 * @return            1 if intersecting, 0 otherwise
 */
int retro_aabb_intersects_ex(const retro_aabb_t *a, const retro_aabb_t *b,
                              int16_t *overlap_x, int16_t *overlap_y);

/*
 * Get the minimum translation vector (MTV) to resolve overlap
 * 
 * Returns the axis with smaller overlap (more efficient resolution)
 * 
 * @param a, b        The two boxes
 * @param resolve_x   Output: X push distance (0 if resolving on Y)
 * @param resolve_y   Output: Y push distance (0 if resolving on X)
 * @return            1 if intersecting, 0 otherwise
 */
int retro_aabb_resolve(const retro_aabb_t *a, const retro_aabb_t *b,
                        int16_t *resolve_x, int16_t *resolve_y);

/*============================================================================
 * COLLISION QUERIES
 *============================================================================*/

/*
 * Test a collision box against all other boxes in the grid
 * 
 * Uses broad phase (spatial grid) then narrow phase (AABB).
 * Respects layer/mask filtering.
 * 
 * @param col         Collision system
 * @param box         The box to test
 * @param results     Array to receive results
 * @param max_results Size of results array
 * @return            Number of collisions found
 */
int retro_collision_test_box(retro_collision_t *col,
                              const retro_collision_box_t *box,
                              retro_collision_result_t *results,
                              uint16_t max_results);

/*
 * Test a collision box against all other boxes (extended version)
 * 
 * Same as test_box but fills a query structure with truncation info.
 */
void retro_collision_test_box_ex(retro_collision_t *col,
                                  const retro_collision_box_t *box,
                                  retro_collision_query_t *query);

/*
 * Query all boxes in a rectangular region
 * 
 * @param col         Collision system
 * @param x, y, w, h  Rectangle to query
 * @param results     Array to receive box pointers
 * @param max_results Size of results array
 * @param layer_mask  Only return boxes matching this mask (use 0xFF for all)
 * @return            Number of boxes found
 */
int retro_collision_query_rect(retro_collision_t *col,
                                int16_t x, int16_t y,
                                uint16_t w, uint16_t h,
                                retro_collision_box_t **results,
                                uint16_t max_results,
                                uint8_t layer_mask);

/*
 * Query the first box at a point
 * 
 * @param col         Collision system
 * @param x, y        Point to test
 * @param layer_mask  Only consider boxes matching this mask
 * @return            First matching box, or NULL if none
 */
retro_collision_box_t* retro_collision_query_point(retro_collision_t *col,
                                                    int16_t x, int16_t y,
                                                    uint8_t layer_mask);

/*============================================================================
 * TILE COLLISION
 *============================================================================*/

/*
 * Get tile collision type at world position
 * 
 * @param col     Collision system
 * @param x, y    World coordinates (pixels)
 * @return        Tile collision type at that position
 */
retro_tile_collision_t retro_collision_get_tile(const retro_collision_t *col,
                                                 int16_t x, int16_t y);

/*
 * Get tile collision type at tile position
 * 
 * @param col         Collision system
 * @param tile_x, y   Tile coordinates
 * @return            Tile collision type
 */
retro_tile_collision_t retro_collision_get_tile_at(const retro_collision_t *col,
                                                    int16_t tile_x, int16_t tile_y);

/*
 * Set tile collision type at tile position
 * 
 * For dynamic tile changes (breakable blocks, etc.)
 * NOTE: Modifies the tile_map directly (must not be const)
 */
void retro_collision_set_tile(retro_collision_t *col,
                               int16_t tile_x, int16_t tile_y,
                               retro_tile_collision_t type);

/*
 * Test a collision box against tiles
 * 
 * @param col         Collision system
 * @param box         Box to test
 * @param result      Single result (first solid tile hit)
 * @return            1 if colliding with solid tile, 0 otherwise
 */
int retro_collision_test_tiles(const retro_collision_t *col,
                                const retro_collision_box_t *box,
                                retro_collision_result_t *result);

/*
 * Test a collision box against tiles (multi-result version)
 * 
 * Returns all tiles the box overlaps with.
 */
int retro_collision_test_tiles_all(const retro_collision_t *col,
                                    const retro_collision_box_t *box,
                                    retro_collision_result_t *results,
                                    uint16_t max_results);

/*============================================================================
 * MOVEMENT AND RESOLUTION
 *============================================================================*/

/*
 * Attempt to move a box with collision response
 * 
 * This is the high-level "physics" function that:
 * 1. Attempts to move by (dx, dy)
 * 2. Tests against tiles
 * 3. Resolves any collisions (pushes box out)
 * 4. Returns final position and collision info
 * 
 * Does NOT test against other sprites (use test_box for that)
 * 
 * @param col     Collision system
 * @param box     Box to move (will be modified)
 * @param dx, dy  Desired movement
 * @param result  Output: movement result info
 */
void retro_collision_move(retro_collision_t *col,
                           retro_collision_box_t *box,
                           int16_t dx, int16_t dy,
                           retro_move_result_t *result);

/*
 * Attempt to move with collision response (X and Y separate)
 * 
 * Moves X first, resolves, then moves Y. This gives cleaner
 * "sliding" behavior along walls compared to diagonal moves.
 */
void retro_collision_move_and_slide(retro_collision_t *col,
                                     retro_collision_box_t *box,
                                     int16_t dx, int16_t dy,
                                     retro_move_result_t *result);

/*============================================================================
 * DEBUG / STATISTICS
 *============================================================================*/

/*
 * Get collision statistics
 */
void retro_collision_get_stats(const retro_collision_t *col,
                                uint32_t *broad_tests,
                                uint32_t *narrow_tests,
                                uint32_t *tile_tests);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_COLLISION_H */
