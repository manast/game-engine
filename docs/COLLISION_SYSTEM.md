# Collision Detection System

## Overview

The Retro Game Engine collision system provides high-performance sprite-to-sprite and sprite-to-tile collision detection optimized for DOS 16-bit environments. It uses a two-phase approach (broad + narrow) with bitmask layer filtering for maximum efficiency on limited hardware.

**Key Features:**
- **Two-phase detection**: Spatial grid (broad) + AABB intersection (narrow)
- **Layer/mask filtering**: 8-bit bidirectional collision layers eliminate unnecessary tests
- **Tile collision**: Solid, platform (one-way), with step-up support for stairs
- **Movement helpers**: `move()` and `move_and_slide()` with automatic collision response
- **Zero dynamic allocation**: Static allocation fits within 64KB DOS limit
- **Step-up mechanics**: Automatically climb single-step height differences

## Architecture

```
┌─────────────────────────────────────────────────────────────────────────┐
│                         COLLISION SYSTEM FLOW                           │
├─────────────────────────────────────────────────────────────────────────┤
│                                                                         │
│   1. BROAD PHASE (Spatial Grid)                                         │
│   ┌────────────────────────────────────────────────────────────────┐    │
│   │ World divided into cells (typically 16x16 or 32x32 pixels)     │    │
│   │ Each box registered in its cell → O(1) add/remove              │    │
│   │ Query: Check only nearby cells → O(k) where k << total boxes   │    │
│   └────────────────────────────────────────────────────────────────┘    │
│                               ↓                                         │
│   2. LAYER FILTERING                                                    │
│   ┌────────────────────────────────────────────────────────────────┐    │
│   │ if ((a.layer & b.mask) || (b.layer & a.mask))                  │    │
│   │     → proceed to narrow phase                                   │    │
│   │ else                                                            │    │
│   │     → skip (incompatible layers)                                │    │
│   └────────────────────────────────────────────────────────────────┘    │
│                               ↓                                         │
│   3. NARROW PHASE (AABB Test)                                           │
│   ┌────────────────────────────────────────────────────────────────┐    │
│   │ Fast axis-aligned bounding box intersection                    │    │
│   │ Returns overlap/penetration depth for resolution               │    │
│   │ Minimum Translation Vector (MTV) for push-out                  │    │
│   └────────────────────────────────────────────────────────────────┘    │
│                               ↓                                         │
│   4. COLLISION RESPONSE                                                 │
│   ┌────────────────────────────────────────────────────────────────┐    │
│   │ move(): Attempt move, resolve collisions                       │    │
│   │ move_and_slide(): X then Y, with step-up for stairs            │    │
│   │ Returns: final position, blocked flags, ground state           │    │
│   └────────────────────────────────────────────────────────────────┘    │
│                                                                         │
└─────────────────────────────────────────────────────────────────────────┘
```

## Quick Start

### 1. Include Headers

```c
#include <retro/collision.h>
```

### 2. Initialize System

```c
/* Static allocation (no malloc) */
retro_collision_t collision;
uint8_t tile_collision_map[MAP_WIDTH * MAP_HEIGHT];
int i;

/* Fill collision map based on tile types */
for (i = 0; i < MAP_WIDTH * MAP_HEIGHT; i++) {
    uint8_t tile = visual_map[i];
    if (tile == TILE_GROUND)
        tile_collision_map[i] = TILE_COLLISION_SOLID;
    else if (tile == TILE_PLATFORM)
        tile_collision_map[i] = TILE_COLLISION_PLATFORM;
    else
        tile_collision_map[i] = TILE_COLLISION_NONE;
}

/* Configure collision system */
retro_collision_config_t config = {
    .world_width = MAP_WIDTH * TILE_SIZE,    /* e.g., 60 * 16 = 960 */
    .world_height = MAP_HEIGHT * TILE_SIZE,  /* e.g., 20 * 16 = 320 */
    .cell_size = 32,                         /* Larger cells for big maps */
    .tile_collision_map = tile_collision_map,
    .tile_map_width = MAP_WIDTH,
    .tile_map_height = MAP_HEIGHT,
    .tile_size = TILE_SIZE
};

int result = retro_collision_init(&collision, &config);
if (result != 0) {
    /* Grid too large - increase cell_size or reduce world size */
    printf("Collision init failed!\n");
    return -1;
}
```

### 3. Create Collision Boxes

```c
retro_collision_box_t player_box, enemy_box, pickup_box;

/* Player: collides with enemies and pickups */
retro_collision_box_init(&player_box, 
    player_x, player_y,      /* Position */
    16, 24,                  /* Size (can differ from sprite!) */
    COLLISION_LAYER_PLAYER,  /* What layer we're on */
    COLLISION_LAYER_ENEMY | COLLISION_LAYER_PICKUP  /* What we collide with */
);

/* Enemy: collides with player and bullets */
retro_collision_box_init(&enemy_box,
    enemy_x, enemy_y, 16, 16,
    COLLISION_LAYER_ENEMY,
    COLLISION_LAYER_PLAYER | COLLISION_LAYER_BULLET
);

/* Pickup: only collides with player */
retro_collision_box_init(&pickup_box,
    item_x, item_y, 8, 8,
    COLLISION_LAYER_PICKUP,
    COLLISION_LAYER_PLAYER
);

/* Register with spatial grid */
retro_collision_add(&collision, &player_box);
retro_collision_add(&collision, &enemy_box);
retro_collision_add(&collision, &pickup_box);
```

### 4. Game Loop Integration

```c
while (running) {
    int16_t dx = 0;
    int16_t dy = 0;
    retro_move_result_t result = {0};
    retro_collision_result_t hits[8];
    int hit_count;
    int i;

    /* Calculate desired movement */
    if (key_left)  dx = -PLAYER_SPEED;
    if (key_right) dx = +PLAYER_SPEED;
    
    /* Apply gravity */
    player_vel_y += GRAVITY;
    if (player_vel_y > MAX_FALL_SPEED)
        player_vel_y = MAX_FALL_SPEED;
    dy = player_vel_y;
    
    /* Move with collision response */
    retro_collision_move_and_slide(&collision, &player_box, dx, dy, &result);
    
    /* Handle collision response */
    if (result.on_ground) {
        player_vel_y = 0;
        if (key_jump) {
            player_vel_y = -JUMP_VELOCITY;
        }
    }
    if (result.hit_ceiling) {
        player_vel_y = 0;
    }
    
    /* Update grid position (required after move!) */
    retro_collision_update(&collision, &player_box);
    
    /* Test sprite-to-sprite collisions */
    hit_count = retro_collision_test_box(&collision, &player_box, hits, 8);

    for (i = 0; i < hit_count; i++) {
        retro_collision_box_t *other = hits[i].other;
        if (other->layer == COLLISION_LAYER_PICKUP) {
            collect_item(other->user_data);
            retro_collision_remove(&collision, other);
        } else if (other->layer == COLLISION_LAYER_ENEMY) {
            take_damage(other->user_data);
        }
    }
}
```

## API Reference

### Initialization

#### `retro_collision_init()`

```c
int retro_collision_init(retro_collision_t *col, const retro_collision_config_t *config);
```

Initialize the collision system with the given configuration.

**Parameters:**
| Name | Type | Description |
|------|------|-------------|
| `col` | `retro_collision_t*` | Collision system state (caller-allocated) |
| `config` | `const retro_collision_config_t*` | Configuration parameters |

**Returns:** `0` on success, `-1` if configuration is invalid (grid too large)

**Configuration Fields:**
| Field | Type | Description |
|-------|------|-------------|
| `world_width` | `uint16_t` | World width in pixels |
| `world_height` | `uint16_t` | World height in pixels |
| `cell_size` | `uint8_t` | Spatial grid cell size (16 or 32 recommended) |
| `tile_collision_map` | `const uint8_t*` | Array of tile collision types (can be NULL) |
| `tile_map_width` | `uint16_t` | Tile map width in tiles |
| `tile_map_height` | `uint16_t` | Tile map height in tiles |
| `tile_size` | `uint8_t` | Pixels per tile (typically 16) |

**Grid Size Limits:**
- Maximum grid: 40×26 cells (DOS 64KB struct limit)
- For a 960×320 world: use `cell_size=32` → 30×10 grid ✓
- For a 640×416 world: use `cell_size=16` → 40×26 grid ✓

---

#### `retro_collision_reset()`

```c
void retro_collision_reset(retro_collision_t *col);
```

Clear all registered collision boxes from the grid. Call when changing levels or resetting game state.

---

### Collision Box Management

#### `retro_collision_box_init()`

```c
void retro_collision_box_init(retro_collision_box_t *box,
                              int16_t x, int16_t y,
                              uint16_t w, uint16_t h,
                              uint8_t layer, uint8_t mask);
```

Initialize a collision box with position, size, and layer configuration.

**Parameters:**
| Name | Type | Description |
|------|------|-------------|
| `box` | `retro_collision_box_t*` | Box to initialize |
| `x`, `y` | `int16_t` | Top-left corner position (world coordinates) |
| `w`, `h` | `uint16_t` | Box dimensions in pixels |
| `layer` | `uint8_t` | What layer this box belongs to |
| `mask` | `uint8_t` | What layers this box collides with |

**Note:** The collision box size can differ from sprite size. Use a smaller box for "forgiving" hitboxes.

---

#### `retro_collision_add()`

```c
int retro_collision_add(retro_collision_t *col, retro_collision_box_t *box);
```

Register a collision box with the spatial grid.

**Returns:** `0` on success, `-1` if the cell is full (max 8 boxes per cell)

**Important:** The box pointer must remain valid while registered. Do not stack-allocate boxes in temporary scope.

---

#### `retro_collision_remove()`

```c
void retro_collision_remove(retro_collision_t *col, retro_collision_box_t *box);
```

Remove a collision box from the spatial grid. Call when an entity is destroyed or despawned.

---

#### `retro_collision_update()`

```c
void retro_collision_update(retro_collision_t *col, retro_collision_box_t *box);
```

Update a box's position in the spatial grid. **Must be called after moving a box** (after `move()` or `move_and_slide()`).

Only modifies the grid if the box has moved to a different cell—safe to call every frame.

---

### Movement and Physics

#### `retro_collision_move()`

```c
void retro_collision_move(retro_collision_t *col,
                          retro_collision_box_t *box,
                          int16_t dx, int16_t dy,
                          retro_move_result_t *result);
```

Attempt to move a box diagonally with collision response against tiles.

**Parameters:**
| Name | Type | Description |
|------|------|-------------|
| `col` | `retro_collision_t*` | Collision system |
| `box` | `retro_collision_box_t*` | Box to move (will be modified) |
| `dx`, `dy` | `int16_t` | Desired movement delta |
| `result` | `retro_move_result_t*` | Output: movement result info |

**Note:** Does NOT test against other sprites. Use `retro_collision_test_box()` for sprite-vs-sprite.

---

#### `retro_collision_move_and_slide()`

```c
void retro_collision_move_and_slide(retro_collision_t *col,
                                    retro_collision_box_t *box,
                                    int16_t dx, int16_t dy,
                                    retro_move_result_t *result);
```

Move with collision response, processing X and Y axes separately. This gives cleaner "sliding" behavior along walls and includes **automatic step-up** for climbing stairs.

**Step-Up Behavior:**
- When blocked horizontally by a SOLID tile, tries moving up by `tile_size/2`
- If the horizontal path is clear at the stepped-up height, the movement succeeds
- Allows climbing single-step stairs without jumping
- Step height: 8 pixels for 16px tiles

**Movement Result:**
| Field | Type | Description |
|-------|------|-------------|
| `final_x`, `final_y` | `int16_t` | Final position after collision |
| `remaining_dx`, `remaining_dy` | `int16_t` | Unused movement (if blocked) |
| `blocked_x` | `uint8_t` | Was movement blocked horizontally? |
| `blocked_y` | `uint8_t` | Was movement blocked vertically? |
| `on_ground` | `uint8_t` | Is the box resting on solid ground? |
| `hit_ceiling` | `uint8_t` | Did we hit something above? |
| `ground_type` | `retro_tile_collision_t` | Type of ground underneath |

---

### Collision Queries

#### `retro_collision_test_box()`

```c
int retro_collision_test_box(retro_collision_t *col,
                             const retro_collision_box_t *box,
                             retro_collision_result_t *results,
                             uint16_t max_results);
```

Test a collision box against all other boxes in the grid.

Uses broad phase (spatial grid) then narrow phase (AABB). Respects layer/mask filtering.

**Parameters:**
| Name | Type | Description |
|------|------|-------------|
| `col` | `retro_collision_t*` | Collision system |
| `box` | `const retro_collision_box_t*` | Box to test |
| `results` | `retro_collision_result_t*` | Array to receive results |
| `max_results` | `uint16_t` | Capacity of results array |

**Returns:** Number of collisions found (may be less than actual if truncated)

---

#### `retro_collision_query_rect()`

```c
int retro_collision_query_rect(retro_collision_t *col,
                               int16_t x, int16_t y,
                               uint16_t w, uint16_t h,
                               retro_collision_box_t **results,
                               uint16_t max_results,
                               uint8_t layer_mask);
```

Find all collision boxes within a rectangular region.

Useful for area-of-effect attacks, trigger zones, or viewport culling.

---

#### `retro_collision_query_point()`

```c
retro_collision_box_t* retro_collision_query_point(retro_collision_t *col,
                                                   int16_t x, int16_t y,
                                                   uint8_t layer_mask);
```

Find the first collision box at a specific point.

Useful for mouse picking, bullet impacts, or touch detection.

**Returns:** First matching box, or `NULL` if none found.

---

### Tile Collision

#### `retro_collision_get_tile()`

```c
retro_tile_collision_t retro_collision_get_tile(const retro_collision_t *col,
                                                int16_t x, int16_t y);
```

Get tile collision type at a world position (pixel coordinates).

---

#### `retro_collision_test_tiles()`

```c
int retro_collision_test_tiles(const retro_collision_t *col,
                               const retro_collision_box_t *box,
                               retro_collision_result_t *result);
```

Test a collision box against all tiles it overlaps.

**Returns:** `1` if colliding with a solid tile, `0` otherwise.

---

## Collision Layers

The layer system uses 8-bit bitmasks for efficient filtering:

```c
/* Predefined layers */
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
```

**How filtering works:**

Collision occurs if: `(a.layer & b.mask) || (b.layer & a.mask)`

This is **bidirectional**—either box can initiate the collision.

### Example Layer Setup

```c
/* Player: hits enemies and pickups */
player.layer = COLLISION_LAYER_PLAYER;
player.mask = COLLISION_LAYER_ENEMY | COLLISION_LAYER_PICKUP;

/* Enemy: hits player and player bullets */
enemy.layer = COLLISION_LAYER_ENEMY;
enemy.mask = COLLISION_LAYER_PLAYER | COLLISION_LAYER_BULLET;

/* Player bullet: only hits enemies */
bullet.layer = COLLISION_LAYER_BULLET;
bullet.mask = COLLISION_LAYER_ENEMY;

/* Enemy bullet: only hits player (different layer!) */
enemy_bullet.layer = COLLISION_LAYER_CUSTOM1;
enemy_bullet.mask = COLLISION_LAYER_PLAYER;

/* Pickup: player collects it (passive—waits to be hit) */
pickup.layer = COLLISION_LAYER_PICKUP;
pickup.mask = 0;  /* Doesn't initiate collisions */

/* Trigger zone: player activates it */
trigger.layer = COLLISION_LAYER_TRIGGER;
trigger.mask = 0;  /* Passive */
```

## Tile Collision Types

```c
typedef enum {
    TILE_COLLISION_NONE = 0,     /* Background, no collision */
    TILE_COLLISION_SOLID,        /* Full block, collides from all sides */
    TILE_COLLISION_PLATFORM,     /* One-way platform (solid from above only) */
    TILE_COLLISION_SLOPE_L,      /* Future: 45° slope left-to-right */
    TILE_COLLISION_SLOPE_R,      /* Future: 45° slope right-to-left */
    TILE_COLLISION_MASK          /* Future: per-pixel collision mask */
} retro_tile_collision_t;
```

### Platform Behavior

`TILE_COLLISION_PLATFORM` tiles are only solid when:
1. The player is moving **downward** (`dy > 0`)
2. The player's **bottom edge** is at or above the platform's top edge

This allows jumping up through platforms and landing on them.

### Step-Up for Stairs

When using `retro_collision_move_and_slide()`, the player can automatically climb single-step height differences:

```
Before step-up:           After step-up:
                          ┌───┐
     ┌───┐                │ P │  ← Player moved up
     │ P │───►  blocked   └───┘
     └───┘                ┌───┐
     ┌───┐                │   │  ← Original blocking tile
     │   │                └───┘
     └───┘
```

Step-up only works for steps ≤ `tile_size/2` (8 pixels for 16px tiles).

## Performance Characteristics

| Operation | Time Complexity | Notes |
|-----------|----------------|-------|
| AABB intersection | O(1) | Inline, 4 comparisons |
| Grid add/remove | O(1) | Direct cell access |
| Grid update | O(1) | Only if cell changed |
| Box query (broad phase) | O(1) cell + O(k) neighbors | k = boxes in nearby cells |
| Tile collision | O(1) per tile | Direct array lookup |
| Full collision test | O(k) | k = boxes in nearby cells |

### Benchmark Results (Modern Host)

| Operation | Performance |
|-----------|-------------|
| AABB intersection | ~377M ops/sec |
| Tile lookup | ~629M ops/sec |
| Box query (sparse) | ~564K boxes/sec |
| Move and slide | ~58M ops/sec |
| 200 sprites/frame | ~21.5M tests/sec |

**DOS Target (486/33MHz estimate):** Expect ~1/100th of these speeds, still sufficient for 60fps with ~50 active sprites.

## Memory Layout

```
retro_collision_t structure (~35KB):
┌─────────────────────────────────────────────────────────────┐
│ grid[26][40] = 1040 cells                                   │
│ Each cell: 8 pointers + 1 count = ~33 bytes (DOS)           │
│ Total grid: ~34KB                                           │
├─────────────────────────────────────────────────────────────┤
│ Tile map pointer + dimensions: ~12 bytes                    │
├─────────────────────────────────────────────────────────────┤
│ Statistics counters: 12 bytes                               │
└─────────────────────────────────────────────────────────────┘
```

**Grid Size Constraints:**
- Maximum: 40×26 cells (fits in 64KB DOS limit)
- At 16px cells: 640×416 pixel world
- At 32px cells: 1280×832 pixel world

For larger worlds, use tile-only collision or multiple grids.

## Common Patterns

### Hitbox Smaller Than Sprite

```c
/* 16x24 sprite, but only 12x20 collision box (centered) */
retro_collision_box_init(&player_box,
    player_x + 2,       /* Offset by (16-12)/2 = 2 */
    player_y + 2,       /* Offset by (24-20)/2 = 2 */
    12, 20,             /* Smaller than visual sprite */
    COLLISION_LAYER_PLAYER,
    COLLISION_LAYER_ENEMY | COLLISION_LAYER_PICKUP
);
```

### User Data for Callbacks

```c
typedef struct {
    int16_t health;
    int16_t score_value;
    /* ... */
} enemy_t;

enemy_t enemies[MAX_ENEMIES];
retro_collision_result_t hits[8];
int count;
int i;

/* Link collision box to enemy data */
enemies[i].box.user_data = &enemies[i];

/* In collision handler */
count = retro_collision_test_box(&collision, &bullet_box, hits, 8);
for (i = 0; i < count; i++) {
    enemy_t *enemy = (enemy_t*)hits[i].other->user_data;
    enemy->health -= bullet_damage;
    if (enemy->health <= 0) {
        player_score += enemy->score_value;
        retro_collision_remove(&collision, hits[i].other);
    }
}
```

### Viewport Culling

```c
/* Only test sprites near the player */
retro_collision_box_t *nearby[32];
int count;
int i;

count = retro_collision_query_rect(&collision,
    viewport_x - 32, viewport_y - 32,
    viewport_width + 64, viewport_height + 64,
    nearby, 32, COLLISION_LAYER_ENEMY
);

for (i = 0; i < count; i++) {
    /* Only update/render these enemies */
    update_enemy(nearby[i]->user_data);
}
```

### Dynamic Tiles (Breakable Blocks)

```c
/* Player hits a breakable block */
if (result.blocked_x && is_breakable_tile(result.tile_x, result.tile_y)) {
    /* Remove collision */
    retro_collision_set_tile(&collision, result.tile_x, result.tile_y,
                             TILE_COLLISION_NONE);
    /* Update visual tilemap */
    set_tile(result.tile_x, result.tile_y, TILE_BROKEN);
    /* Spawn debris particles */
    spawn_debris(result.tile_x * 16, result.tile_y * 16);
}
```

## Debugging

### Statistics

```c
uint32_t broad, narrow, tiles;
retro_collision_get_stats(&collision, &broad, &narrow, &tiles);
printf("Broad: %lu  Narrow: %lu  Tiles: %lu\n", broad, narrow, tiles);
retro_collision_reset_stats(&collision);
```

### Visual Debug

```c
int y;
int x;
int i;
retro_collision_cell_t *cell;
retro_collision_box_t *box;

/* Draw all collision boxes */
for (y = 0; y < collision.grid_height; y++) {
    for (x = 0; x < collision.grid_width; x++) {
        cell = &collision.grid[y][x];
        for (i = 0; i < cell->count; i++) {
            box = cell->boxes[i];
            draw_rect(box->aabb.x, box->aabb.y,
                      box->aabb.width, box->aabb.height,
                      box->layer);  /* Color by layer */
        }
    }
}
```

## Files

| File | Description |
|------|-------------|
| [engine/include/retro/collision_types.h](../engine/include/retro/collision_types.h) | Type definitions (AABB, layers, tile types) |
| [engine/include/retro/collision.h](../engine/include/retro/collision.h) | Main API header with inline docs |
| [engine/src/collision/collision.c](../engine/src/collision/collision.c) | Implementation (~965 lines) |
| [tests/test_collision.c](../tests/test_collision.c) | Unit tests (33 tests) |
| [tests/bench_collision.c](../tests/bench_collision.c) | Performance benchmarks |
| [demos/modex_demo/src/test_tilemap.c](../demos/modex_demo/src/test_tilemap.c) | Reference integration |

## See Also

- [AGENTS.md](../AGENTS.md) - Quick reference in development guidelines
- [MODEX_ARCHITECTURE.md](MODEX_ARCHITECTURE.md) - How collision integrates with scrolling
- [MODEX_GAME_LOOP.md](MODEX_GAME_LOOP.md) - Frame timing and update order
