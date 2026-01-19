/*
 * collision.c - Fast modular collision detection system implementation
 * 
 * This file implements:
 * - AABB intersection tests (narrow phase)
 * - Spatial grid management (broad phase)
 * - Tile collision queries
 * - Movement with collision response
 * 
 * Complexity:
 * - Spatial grid insert/remove/update: O(1)
 * - Box query: O(k) where k = sprites in nearby cells
 * - Tile query: O(1) per tile, O(n) for n overlapped tiles
 * - AABB test: O(1) constant time
 */

#include "retro/collision.h"
#include <string.h>  /* memset */

/*============================================================================
 * HELPER MACROS
 *============================================================================*/

/* Get absolute value */
#define ABS(x) ((x) < 0 ? -(x) : (x))

/* Get minimum/maximum */
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* Clamp value to range */
#define CLAMP(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

int retro_collision_init(retro_collision_t *col,
                         const retro_collision_config_t *config)
{
    uint8_t grid_w, grid_h;
    
    if (!col || !config) {
        return -1;
    }
    
    /* Validate cell size (must be power of 2 for fast division) */
    if (config->cell_size == 0 || config->cell_size > 64) {
        return -1;
    }
    
    /* Calculate grid dimensions */
    grid_w = (config->world_width + config->cell_size - 1) / config->cell_size;
    grid_h = (config->world_height + config->cell_size - 1) / config->cell_size;
    
    /* Validate grid fits in static allocation */
    if (grid_w > COLLISION_MAX_GRID_W || grid_h > COLLISION_MAX_GRID_H) {
        return -1;
    }
    
    /* Initialize structure */
    memset(col, 0, sizeof(*col));
    
    col->grid_width = grid_w;
    col->grid_height = grid_h;
    col->cell_size = config->cell_size;
    col->world_width = config->world_width;
    col->world_height = config->world_height;
    
    /* Tile collision setup */
    col->tile_map = config->tile_collision_map;
    col->tile_map_width = config->tile_map_width;
    col->tile_map_height = config->tile_map_height;
    col->tile_size = config->tile_size;
    
    return 0;
}

void retro_collision_reset(retro_collision_t *col)
{
    int y, x;
    
    if (!col) return;
    
    /* Clear all grid cells */
    for (y = 0; y < col->grid_height; y++) {
        for (x = 0; x < col->grid_width; x++) {
            col->grid[y][x].count = 0;
        }
    }
    
    retro_collision_reset_stats(col);
}

void retro_collision_reset_stats(retro_collision_t *col)
{
    if (!col) return;
    
    col->broad_phase_tests = 0;
    col->narrow_phase_tests = 0;
    col->tile_tests = 0;
}

/*============================================================================
 * COLLISION BOX MANAGEMENT
 *============================================================================*/

void retro_collision_box_init(retro_collision_box_t *box,
                               int16_t x, int16_t y,
                               uint16_t w, uint16_t h,
                               uint8_t layer, uint8_t mask)
{
    if (!box) return;
    
    box->aabb.x = x;
    box->aabb.y = y;
    box->aabb.width = w;
    box->aabb.height = h;
    box->layer = layer;
    box->mask = mask;
    box->active = 1;
    box->user_data = (void*)0;
    box->grid_x = -1;
    box->grid_y = -1;
}

void retro_collision_box_set_pos(retro_collision_box_t *box,
                                  int16_t x, int16_t y)
{
    if (!box) return;
    
    box->aabb.x = x;
    box->aabb.y = y;
}

void retro_collision_box_move(retro_collision_box_t *box,
                               int16_t dx, int16_t dy)
{
    if (!box) return;
    
    box->aabb.x += dx;
    box->aabb.y += dy;
}

/*
 * Get the grid cell for a world position
 */
static void get_cell(const retro_collision_t *col, int16_t x, int16_t y,
                     int8_t *cell_x, int8_t *cell_y)
{
    int16_t cx, cy;
    
    /* Handle negative coordinates */
    if (x < 0) {
        cx = -1;
    } else {
        cx = x / col->cell_size;
        if (cx >= col->grid_width) cx = col->grid_width - 1;
    }
    
    if (y < 0) {
        cy = -1;
    } else {
        cy = y / col->cell_size;
        if (cy >= col->grid_height) cy = col->grid_height - 1;
    }
    
    *cell_x = (int8_t)cx;
    *cell_y = (int8_t)cy;
}

int retro_collision_add(retro_collision_t *col, retro_collision_box_t *box)
{
    int8_t cx, cy;
    retro_collision_cell_t *cell;
    
    if (!col || !box) return -1;
    
    /* Get cell for box center */
    get_cell(col, box->aabb.x + box->aabb.width / 2,
                  box->aabb.y + box->aabb.height / 2,
                  &cx, &cy);
    
    /* Validate cell */
    if (cx < 0 || cy < 0) {
        box->grid_x = -1;
        box->grid_y = -1;
        return 0;  /* Outside world, but not an error */
    }
    
    cell = &col->grid[cy][cx];
    
    /* Check capacity */
    if (cell->count >= COLLISION_CELL_MAX_BOXES) {
        return -1;  /* Cell full */
    }
    
    /* Add to cell */
    cell->boxes[cell->count++] = box;
    box->grid_x = cx;
    box->grid_y = cy;
    
    return 0;
}

void retro_collision_remove(retro_collision_t *col, retro_collision_box_t *box)
{
    retro_collision_cell_t *cell;
    int i;
    
    if (!col || !box) return;
    if (box->grid_x < 0 || box->grid_y < 0) return;
    
    cell = &col->grid[box->grid_y][box->grid_x];
    
    /* Find and remove from cell */
    for (i = 0; i < cell->count; i++) {
        if (cell->boxes[i] == box) {
            /* Swap with last element */
            cell->boxes[i] = cell->boxes[cell->count - 1];
            cell->count--;
            break;
        }
    }
    
    box->grid_x = -1;
    box->grid_y = -1;
}

void retro_collision_update(retro_collision_t *col, retro_collision_box_t *box)
{
    int8_t new_cx, new_cy;
    
    if (!col || !box) return;
    
    /* Get new cell */
    get_cell(col, box->aabb.x + box->aabb.width / 2,
                  box->aabb.y + box->aabb.height / 2,
                  &new_cx, &new_cy);
    
    /* Only update if cell changed */
    if (new_cx != box->grid_x || new_cy != box->grid_y) {
        retro_collision_remove(col, box);
        
        /* Re-add at new position */
        if (new_cx >= 0 && new_cy >= 0) {
            retro_collision_cell_t *cell = &col->grid[new_cy][new_cx];
            if (cell->count < COLLISION_CELL_MAX_BOXES) {
                cell->boxes[cell->count++] = box;
                box->grid_x = new_cx;
                box->grid_y = new_cy;
            }
        }
    }
}

/*============================================================================
 * AABB TESTS (Narrow Phase)
 *============================================================================*/

int retro_aabb_intersects(const retro_aabb_t *a, const retro_aabb_t *b)
{
    /* Two AABBs intersect if they overlap on both axes */
    if (a->x >= b->x + (int16_t)b->width) return 0;   /* a is right of b */
    if (a->x + (int16_t)a->width <= b->x) return 0;   /* a is left of b */
    if (a->y >= b->y + (int16_t)b->height) return 0;  /* a is below b */
    if (a->y + (int16_t)a->height <= b->y) return 0;  /* a is above b */
    
    return 1;  /* Overlapping */
}

int retro_aabb_intersects_ex(const retro_aabb_t *a, const retro_aabb_t *b,
                              int16_t *overlap_x, int16_t *overlap_y)
{
    int16_t a_right, a_bottom, b_right, b_bottom;
    int16_t left_overlap, right_overlap, top_overlap, bottom_overlap;
    
    a_right = a->x + (int16_t)a->width;
    a_bottom = a->y + (int16_t)a->height;
    b_right = b->x + (int16_t)b->width;
    b_bottom = b->y + (int16_t)b->height;
    
    /* Check for no overlap */
    if (a->x >= b_right || a_right <= b->x ||
        a->y >= b_bottom || a_bottom <= b->y) {
        *overlap_x = 0;
        *overlap_y = 0;
        return 0;
    }
    
    /* Calculate overlap on each side */
    /* Positive overlap means a is penetrating from that direction */
    left_overlap = a_right - b->x;     /* How much a is into b from left */
    right_overlap = b_right - a->x;    /* How much a is into b from right */
    top_overlap = a_bottom - b->y;     /* How much a is into b from top */
    bottom_overlap = b_bottom - a->y;  /* How much a is into b from bottom */
    
    /* Return the smaller of left/right as X overlap (with sign) */
    if (left_overlap < right_overlap) {
        *overlap_x = left_overlap;   /* a should move left (negative) */
    } else {
        *overlap_x = -right_overlap; /* a should move right (positive) */
    }
    
    /* Return the smaller of top/bottom as Y overlap (with sign) */
    if (top_overlap < bottom_overlap) {
        *overlap_y = top_overlap;    /* a should move up (negative) */
    } else {
        *overlap_y = -bottom_overlap; /* a should move down (positive) */
    }
    
    return 1;
}

int retro_aabb_resolve(const retro_aabb_t *a, const retro_aabb_t *b,
                        int16_t *resolve_x, int16_t *resolve_y)
{
    int16_t overlap_x, overlap_y;
    
    if (!retro_aabb_intersects_ex(a, b, &overlap_x, &overlap_y)) {
        *resolve_x = 0;
        *resolve_y = 0;
        return 0;
    }
    
    /* Resolve on axis with smaller overlap (Minimum Translation Vector) */
    if (ABS(overlap_x) < ABS(overlap_y)) {
        *resolve_x = -overlap_x;  /* Push opposite to overlap */
        *resolve_y = 0;
    } else {
        *resolve_x = 0;
        *resolve_y = -overlap_y;
    }
    
    return 1;
}

/*============================================================================
 * COLLISION QUERIES
 *============================================================================*/

/*
 * Check if two collision boxes should collide (layer filtering)
 */
static int layers_collide(const retro_collision_box_t *a,
                          const retro_collision_box_t *b)
{
    /* Bidirectional: either a wants to collide with b, or b with a */
    return (a->layer & b->mask) || (b->layer & a->mask);
}

int retro_collision_test_box(retro_collision_t *col,
                              const retro_collision_box_t *box,
                              retro_collision_result_t *results,
                              uint16_t max_results)
{
    int8_t start_x, start_y, end_x, end_y;
    int y, x, i;
    int count = 0;
    
    if (!col || !box || !results || max_results == 0) return 0;
    if (!box->active) return 0;
    
    /* Get cells that the box overlaps (could span multiple cells) */
    get_cell(col, box->aabb.x, box->aabb.y, &start_x, &start_y);
    get_cell(col, box->aabb.x + box->aabb.width - 1,
                  box->aabb.y + box->aabb.height - 1, &end_x, &end_y);
    
    /* Clamp to valid range */
    if (start_x < 0) start_x = 0;
    if (start_y < 0) start_y = 0;
    if (end_x >= col->grid_width) end_x = col->grid_width - 1;
    if (end_y >= col->grid_height) end_y = col->grid_height - 1;
    
    /* Also check neighboring cells (box center might be in different cell than edges) */
    if (start_x > 0) start_x--;
    if (start_y > 0) start_y--;
    if (end_x < col->grid_width - 1) end_x++;
    if (end_y < col->grid_height - 1) end_y++;
    
    /* Iterate cells */
    for (y = start_y; y <= end_y; y++) {
        for (x = start_x; x <= end_x; x++) {
            retro_collision_cell_t *cell = &col->grid[y][x];
            col->broad_phase_tests++;
            
            /* Test each box in cell */
            for (i = 0; i < cell->count; i++) {
                retro_collision_box_t *other = cell->boxes[i];
                int16_t overlap_x, overlap_y;
                
                /* Skip self */
                if (other == box) continue;
                
                /* Skip inactive */
                if (!other->active) continue;
                
                /* Layer filtering */
                if (!layers_collide(box, other)) continue;
                
                col->narrow_phase_tests++;
                
                /* AABB test */
                if (retro_aabb_intersects_ex(&box->aabb, &other->aabb,
                                              &overlap_x, &overlap_y)) {
                    retro_collision_result_t *r = &results[count];
                    
                    r->collided = 1;
                    r->overlap_x = overlap_x;
                    r->overlap_y = overlap_y;
                    r->other = other;
                    r->tile_x = -1;
                    r->tile_y = -1;
                    r->tile_type = TILE_COLLISION_NONE;
                    
                    /* Determine direction */
                    r->direction = 0;
                    if (overlap_x > 0) r->direction |= COLLISION_DIR_RIGHT;
                    if (overlap_x < 0) r->direction |= COLLISION_DIR_LEFT;
                    if (overlap_y > 0) r->direction |= COLLISION_DIR_BOTTOM;
                    if (overlap_y < 0) r->direction |= COLLISION_DIR_TOP;
                    
                    count++;
                    if (count >= max_results) {
                        return count;
                    }
                }
            }
        }
    }
    
    return count;
}

void retro_collision_test_box_ex(retro_collision_t *col,
                                  const retro_collision_box_t *box,
                                  retro_collision_query_t *query)
{
    if (!query || !query->results) {
        if (query) {
            query->count = 0;
            query->truncated = 0;
        }
        return;
    }
    
    query->count = retro_collision_test_box(col, box, query->results, query->max_results);
    query->truncated = (query->count >= query->max_results);
}

int retro_collision_query_rect(retro_collision_t *col,
                                int16_t x, int16_t y,
                                uint16_t w, uint16_t h,
                                retro_collision_box_t **results,
                                uint16_t max_results,
                                uint8_t layer_mask)
{
    retro_aabb_t query_aabb;
    int8_t start_x, start_y, end_x, end_y;
    int row, colx, i;
    int count = 0;
    
    if (!col || !results || max_results == 0) return 0;
    
    query_aabb.x = x;
    query_aabb.y = y;
    query_aabb.width = w;
    query_aabb.height = h;
    
    /* Get cell range */
    get_cell(col, x, y, &start_x, &start_y);
    get_cell(col, x + w - 1, y + h - 1, &end_x, &end_y);
    
    /* Clamp and expand (same as test_box) */
    if (start_x < 0) start_x = 0;
    if (start_y < 0) start_y = 0;
    if (end_x >= col->grid_width) end_x = col->grid_width - 1;
    if (end_y >= col->grid_height) end_y = col->grid_height - 1;
    if (start_x > 0) start_x--;
    if (start_y > 0) start_y--;
    if (end_x < col->grid_width - 1) end_x++;
    if (end_y < col->grid_height - 1) end_y++;
    
    for (row = start_y; row <= end_y; row++) {
        for (colx = start_x; colx <= end_x; colx++) {
            retro_collision_cell_t *cell = &col->grid[row][colx];
            
            for (i = 0; i < cell->count; i++) {
                retro_collision_box_t *box = cell->boxes[i];
                
                if (!box->active) continue;
                if (!(box->layer & layer_mask)) continue;
                
                if (retro_aabb_intersects(&query_aabb, &box->aabb)) {
                    results[count++] = box;
                    if (count >= max_results) {
                        return count;
                    }
                }
            }
        }
    }
    
    return count;
}

retro_collision_box_t* retro_collision_query_point(retro_collision_t *col,
                                                    int16_t x, int16_t y,
                                                    uint8_t layer_mask)
{
    int8_t cx, cy;
    retro_collision_cell_t *cell;
    int i;
    
    if (!col) return (retro_collision_box_t*)0;
    
    get_cell(col, x, y, &cx, &cy);
    
    if (cx < 0 || cy < 0) return (retro_collision_box_t*)0;
    
    cell = &col->grid[cy][cx];
    
    for (i = 0; i < cell->count; i++) {
        retro_collision_box_t *box = cell->boxes[i];
        
        if (!box->active) continue;
        if (!(box->layer & layer_mask)) continue;
        
        /* Point-in-AABB test */
        if (x >= box->aabb.x && x < box->aabb.x + (int16_t)box->aabb.width &&
            y >= box->aabb.y && y < box->aabb.y + (int16_t)box->aabb.height) {
            return box;
        }
    }
    
    return (retro_collision_box_t*)0;
}

/*============================================================================
 * TILE COLLISION
 *============================================================================*/

retro_tile_collision_t retro_collision_get_tile(const retro_collision_t *col,
                                                 int16_t x, int16_t y)
{
    int16_t tile_x, tile_y;
    
    if (!col || !col->tile_map || col->tile_size == 0) {
        return TILE_COLLISION_NONE;
    }
    
    /* Convert to tile coordinates */
    if (x < 0 || y < 0) return TILE_COLLISION_NONE;
    
    tile_x = x / col->tile_size;
    tile_y = y / col->tile_size;
    
    return retro_collision_get_tile_at(col, tile_x, tile_y);
}

retro_tile_collision_t retro_collision_get_tile_at(const retro_collision_t *col,
                                                    int16_t tile_x, int16_t tile_y)
{
    if (!col || !col->tile_map) {
        return TILE_COLLISION_NONE;
    }
    
    if (tile_x < 0 || tile_y < 0 ||
        tile_x >= col->tile_map_width || tile_y >= col->tile_map_height) {
        return TILE_COLLISION_NONE;
    }
    
    return (retro_tile_collision_t)col->tile_map[tile_y * col->tile_map_width + tile_x];
}

void retro_collision_set_tile(retro_collision_t *col,
                               int16_t tile_x, int16_t tile_y,
                               retro_tile_collision_t type)
{
    uint8_t *tile_map;
    
    if (!col || !col->tile_map) return;
    
    if (tile_x < 0 || tile_y < 0 ||
        tile_x >= col->tile_map_width || tile_y >= col->tile_map_height) {
        return;
    }
    
    /* Cast away const for dynamic modification */
    tile_map = (uint8_t*)col->tile_map;
    tile_map[tile_y * col->tile_map_width + tile_x] = (uint8_t)type;
}

int retro_collision_test_tiles(const retro_collision_t *col,
                                const retro_collision_box_t *box,
                                retro_collision_result_t *result)
{
    int16_t start_tx, start_ty, end_tx, end_ty;
    int16_t ty, tx;
    retro_aabb_t tile_aabb;
    
    if (!col || !box || !result) return 0;
    if (!col->tile_map || col->tile_size == 0) return 0;
    
    /* Initialize result */
    result->collided = 0;
    result->other = (retro_collision_box_t*)0;
    
    /* Get tile range that box overlaps */
    start_tx = box->aabb.x / col->tile_size;
    start_ty = box->aabb.y / col->tile_size;
    end_tx = (box->aabb.x + box->aabb.width - 1) / col->tile_size;
    end_ty = (box->aabb.y + box->aabb.height - 1) / col->tile_size;
    
    /* Clamp to valid range */
    if (start_tx < 0) start_tx = 0;
    if (start_ty < 0) start_ty = 0;
    if (end_tx >= col->tile_map_width) end_tx = col->tile_map_width - 1;
    if (end_ty >= col->tile_map_height) end_ty = col->tile_map_height - 1;
    
    tile_aabb.width = col->tile_size;
    tile_aabb.height = col->tile_size;
    
    /* Test each overlapped tile */
    for (ty = start_ty; ty <= end_ty; ty++) {
        for (tx = start_tx; tx <= end_tx; tx++) {
            retro_tile_collision_t type;
            int16_t overlap_x, overlap_y;
            
            type = retro_collision_get_tile_at(col, tx, ty);
            
            /* Skip non-solid tiles */
            if (type == TILE_COLLISION_NONE) continue;
            
            /* For platforms, only collide from above */
            if (type == TILE_COLLISION_PLATFORM) {
                /* Player must be moving down and above the tile */
                int16_t tile_top = ty * col->tile_size;
                int16_t box_bottom = box->aabb.y + box->aabb.height;
                
                /* Only collide if box bottom is near tile top (within tile height) */
                if (box_bottom > tile_top + col->tile_size / 2) {
                    continue;  /* Too far into platform, ignore */
                }
            }
            
            /* Solid tile - check overlap */
            tile_aabb.x = tx * col->tile_size;
            tile_aabb.y = ty * col->tile_size;
            
            if (retro_aabb_intersects_ex(&box->aabb, &tile_aabb,
                                          &overlap_x, &overlap_y)) {
                result->collided = 1;
                result->overlap_x = overlap_x;
                result->overlap_y = overlap_y;
                result->tile_x = tx;
                result->tile_y = ty;
                result->tile_type = type;
                
                /* Direction */
                result->direction = 0;
                if (overlap_x > 0) result->direction |= COLLISION_DIR_RIGHT;
                if (overlap_x < 0) result->direction |= COLLISION_DIR_LEFT;
                if (overlap_y > 0) result->direction |= COLLISION_DIR_BOTTOM;
                if (overlap_y < 0) result->direction |= COLLISION_DIR_TOP;
                
                return 1;  /* Return first collision */
            }
        }
    }
    
    return 0;
}

int retro_collision_test_tiles_all(const retro_collision_t *col,
                                    const retro_collision_box_t *box,
                                    retro_collision_result_t *results,
                                    uint16_t max_results)
{
    int16_t start_tx, start_ty, end_tx, end_ty;
    int16_t ty, tx;
    retro_aabb_t tile_aabb;
    int count = 0;
    
    if (!col || !box || !results || max_results == 0) return 0;
    if (!col->tile_map || col->tile_size == 0) return 0;
    
    /* Get tile range */
    start_tx = box->aabb.x / col->tile_size;
    start_ty = box->aabb.y / col->tile_size;
    end_tx = (box->aabb.x + box->aabb.width - 1) / col->tile_size;
    end_ty = (box->aabb.y + box->aabb.height - 1) / col->tile_size;
    
    if (start_tx < 0) start_tx = 0;
    if (start_ty < 0) start_ty = 0;
    if (end_tx >= col->tile_map_width) end_tx = col->tile_map_width - 1;
    if (end_ty >= col->tile_map_height) end_ty = col->tile_map_height - 1;
    
    tile_aabb.width = col->tile_size;
    tile_aabb.height = col->tile_size;
    
    for (ty = start_ty; ty <= end_ty; ty++) {
        for (tx = start_tx; tx <= end_tx; tx++) {
            retro_tile_collision_t type;
            int16_t overlap_x, overlap_y;
            
            type = retro_collision_get_tile_at(col, tx, ty);
            if (type == TILE_COLLISION_NONE) continue;
            
            tile_aabb.x = tx * col->tile_size;
            tile_aabb.y = ty * col->tile_size;
            
            if (retro_aabb_intersects_ex(&box->aabb, &tile_aabb,
                                          &overlap_x, &overlap_y)) {
                retro_collision_result_t *r = &results[count];
                
                r->collided = 1;
                r->overlap_x = overlap_x;
                r->overlap_y = overlap_y;
                r->other = (retro_collision_box_t*)0;
                r->tile_x = tx;
                r->tile_y = ty;
                r->tile_type = type;
                
                r->direction = 0;
                if (overlap_x > 0) r->direction |= COLLISION_DIR_RIGHT;
                if (overlap_x < 0) r->direction |= COLLISION_DIR_LEFT;
                if (overlap_y > 0) r->direction |= COLLISION_DIR_BOTTOM;
                if (overlap_y < 0) r->direction |= COLLISION_DIR_TOP;
                
                count++;
                if (count >= max_results) {
                    return count;
                }
            }
        }
    }
    
    return count;
}

/*============================================================================
 * MOVEMENT AND RESOLUTION
 *============================================================================*/

void retro_collision_move(retro_collision_t *col,
                           retro_collision_box_t *box,
                           int16_t dx, int16_t dy,
                           retro_move_result_t *result)
{
    retro_collision_result_t tile_result;
    int16_t new_x, new_y;
    
    if (!result) return;
    
    /* Initialize result */
    result->blocked_x = 0;
    result->blocked_y = 0;
    result->on_ground = 0;
    result->hit_ceiling = 0;
    result->remaining_dx = 0;
    result->remaining_dy = 0;
    result->ground_type = TILE_COLLISION_NONE;
    
    if (!col || !box) {
        result->final_x = box ? box->aabb.x : 0;
        result->final_y = box ? box->aabb.y : 0;
        return;
    }
    
    /* Try moving to new position */
    new_x = box->aabb.x + dx;
    new_y = box->aabb.y + dy;
    
    /* Update box position */
    box->aabb.x = new_x;
    box->aabb.y = new_y;
    
    /* Test tile collision */
    if (retro_collision_test_tiles(col, box, &tile_result)) {
        int16_t resolve_x, resolve_y;
        
        /* Resolve collision */
        retro_aabb_t tile_aabb;
        tile_aabb.x = tile_result.tile_x * col->tile_size;
        tile_aabb.y = tile_result.tile_y * col->tile_size;
        tile_aabb.width = col->tile_size;
        tile_aabb.height = col->tile_size;
        
        if (retro_aabb_resolve(&box->aabb, &tile_aabb, &resolve_x, &resolve_y)) {
            box->aabb.x += resolve_x;
            box->aabb.y += resolve_y;
            
            if (resolve_x != 0) {
                result->blocked_x = 1;
                result->remaining_dx = dx > 0 ? dx - resolve_x : dx + resolve_x;
            }
            if (resolve_y != 0) {
                result->blocked_y = 1;
                result->remaining_dy = dy > 0 ? dy - resolve_y : dy + resolve_y;
                
                if (resolve_y < 0) {
                    result->on_ground = 1;
                    result->ground_type = tile_result.tile_type;
                } else {
                    result->hit_ceiling = 1;
                }
            }
        }
    }
    
    result->final_x = box->aabb.x;
    result->final_y = box->aabb.y;
}

void retro_collision_move_and_slide(retro_collision_t *col,
                                     retro_collision_box_t *box,
                                     int16_t dx, int16_t dy,
                                     retro_move_result_t *result)
{
    retro_collision_result_t tile_results[4];
    int16_t orig_x, orig_y;
    int tile_count;
    int i;
    int16_t step_height;
    
    if (!result) return;
    
    /* Initialize result */
    result->blocked_x = 0;
    result->blocked_y = 0;
    result->on_ground = 0;
    result->hit_ceiling = 0;
    result->remaining_dx = 0;
    result->remaining_dy = 0;
    result->ground_type = TILE_COLLISION_NONE;
    
    if (!col || !box) {
        result->final_x = box ? box->aabb.x : 0;
        result->final_y = box ? box->aabb.y : 0;
        return;
    }
    
    orig_x = box->aabb.x;
    orig_y = box->aabb.y;
    
    /* Step-up height: half a tile allows climbing stairs smoothly */
    step_height = col->tile_size / 2;
    
    /* STEP 1: Move X, resolve X collisions */
    if (dx != 0) {
        box->aabb.x += dx;
        
        tile_count = retro_collision_test_tiles_all(col, box, tile_results, 4);
        
        for (i = 0; i < tile_count; i++) {
            retro_tile_collision_t type = tile_results[i].tile_type;
            
            /* Skip platforms for horizontal movement */
            if (type == TILE_COLLISION_PLATFORM) continue;
            
            if (type == TILE_COLLISION_SOLID) {
                /* Try step-up: move up, check if horizontal path is clear */
                int16_t saved_y = box->aabb.y;
                int step_tile_count;
                int step_blocked = 0;
                int j;
                
                box->aabb.y -= step_height;
                
                /* Check if we can fit at the stepped-up position */
                step_tile_count = retro_collision_test_tiles_all(col, box, tile_results, 4);
                for (j = 0; j < step_tile_count; j++) {
                    if (tile_results[j].tile_type == TILE_COLLISION_SOLID) {
                        step_blocked = 1;
                        break;
                    }
                }
                
                if (!step_blocked) {
                    /* Step-up succeeded! Keep the new position */
                    /* We'll land back down in the Y movement phase */
                    break;  /* Don't mark as blocked_x */
                } else {
                    /* Step-up failed, restore Y and resolve normally */
                    box->aabb.y = saved_y;
                    
                    /* Re-test tiles at original Y (tile_results was overwritten) */
                    tile_count = retro_collision_test_tiles_all(col, box, tile_results, 4);
                    for (i = 0; i < tile_count; i++) {
                        if (tile_results[i].tile_type == TILE_COLLISION_SOLID) {
                            if (dx > 0) {
                                int16_t tile_left = tile_results[i].tile_x * col->tile_size;
                                box->aabb.x = tile_left - box->aabb.width;
                            } else {
                                int16_t tile_right = (tile_results[i].tile_x + 1) * col->tile_size;
                                box->aabb.x = tile_right;
                            }
                            result->blocked_x = 1;
                            result->remaining_dx = orig_x + dx - box->aabb.x;
                            break;
                        }
                    }
                    break;
                }
            }
        }
    }
    
    /* STEP 2: Move Y, resolve Y collisions */
    if (dy != 0) {
        box->aabb.y += dy;
        
        tile_count = retro_collision_test_tiles_all(col, box, tile_results, 4);
        
        for (i = 0; i < tile_count; i++) {
            retro_tile_collision_t type = tile_results[i].tile_type;
            
            if (type == TILE_COLLISION_SOLID ||
                (type == TILE_COLLISION_PLATFORM && dy > 0)) {
                
                if (dy > 0) {
                    /* Moving down, land on tile */
                    int16_t tile_top = tile_results[i].tile_y * col->tile_size;
                    box->aabb.y = tile_top - box->aabb.height;
                    result->on_ground = 1;
                    result->ground_type = type;
                } else if (type == TILE_COLLISION_SOLID) {
                    /* Moving up, hit ceiling */
                    int16_t tile_bottom = (tile_results[i].tile_y + 1) * col->tile_size;
                    box->aabb.y = tile_bottom;
                    result->hit_ceiling = 1;
                }
                result->blocked_y = 1;
                result->remaining_dy = orig_y + dy - box->aabb.y;
                break;
            }
        }
    }
    
    result->final_x = box->aabb.x;
    result->final_y = box->aabb.y;
}

/*============================================================================
 * DEBUG / STATISTICS
 *============================================================================*/

void retro_collision_get_stats(const retro_collision_t *col,
                                uint32_t *broad_tests,
                                uint32_t *narrow_tests,
                                uint32_t *tile_tests)
{
    if (!col) {
        if (broad_tests) *broad_tests = 0;
        if (narrow_tests) *narrow_tests = 0;
        if (tile_tests) *tile_tests = 0;
        return;
    }
    
    if (broad_tests) *broad_tests = col->broad_phase_tests;
    if (narrow_tests) *narrow_tests = col->narrow_phase_tests;
    if (tile_tests) *tile_tests = col->tile_tests;
}
