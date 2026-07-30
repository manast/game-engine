# Path System

> **Location:** `engine/include/retro/path.h`, `engine/src/path/path.c`

The path system provides keyframe-based movement for smooth actor animations. Paths are defined as a series of waypoints with timing, and the system handles interpolation automatically.

## Overview

### The Problem

Enemy and object movement in games often requires:
- Smooth curved or linear motion between points
- Precise timing control
- Repeating patterns (looping, back-and-forth)
- Efficient per-frame updates

### The Solution

The path system uses **keyframe interpolation**:

```
Path: Fighter dive-bomb attack
┌─────────────────────────────────────────┐
│  ★ (160, -16) t=0                       │  Keyframe 0: Start above screen
│     \                                   │
│      \                                  │
│       ● (100, 80) t=30                  │  Keyframe 1: Dive toward player
│        \                                │
│         \                               │
│          ★ (80, 200) t=60               │  Keyframe 2: Exit bottom
└─────────────────────────────────────────┘

Between keyframes: Linear interpolation
At t=15: Position is halfway between keyframe 0 and 1
```

## Architecture

### Components

| Component | Purpose |
|-----------|---------|
| `retro_path_keyframe_t` | A single waypoint with position and time |
| `retro_path_t` | Path state with interpolation |
| `retro_path_mode_t` | Playback mode (ONCE, LOOP, PINGPONG) |

### Keyframe Structure

```c
typedef struct {
    int16_t x;      /* X position */
    int16_t y;      /* Y position */
    uint16_t time;  /* Frame number when this position is reached */
} retro_path_keyframe_t;
```

**Key points:**
- Keyframes must be sorted by increasing `time`
- First keyframe typically has `time = 0`
- Time is in frames (60 fps = ~16.67ms per frame)

### Path Modes

| Mode | Behavior | Use Case |
|------|----------|----------|
| `RETRO_PATH_ONCE` | Play once, stop at end | Attack runs, entrances |
| `RETRO_PATH_LOOP` | Jump back to start when finished | Patrol patterns |
| `RETRO_PATH_PINGPONG` | Reverse at ends, oscillate | Hovering, swaying |

### Path States

| State | Meaning |
|-------|---------|
| `RETRO_PATH_PLAYING` | Actively interpolating |
| `RETRO_PATH_FINISHED` | Reached end (ONCE mode only) |
| `RETRO_PATH_PAUSED` | Manually paused |

## API Reference

### Initialization

```c
void retro_path_init(retro_path_t *path,
                     const retro_path_keyframe_t *keyframes,
                     uint8_t count,
                     retro_path_mode_t mode);

void retro_path_reset(retro_path_t *path);
```

### Update

```c
void retro_path_update(retro_path_t *path);
```

Call once per frame. Advances time and recalculates interpolated position.

### Queries

```c
void retro_path_get_position(const retro_path_t *path, int16_t *x, int16_t *y);
uint8_t retro_path_is_finished(const retro_path_t *path);
```

### Control

```c
void retro_path_pause(retro_path_t *path);
void retro_path_resume(retro_path_t *path);
void retro_path_set_time(retro_path_t *path, uint16_t time);
```

## Usage Examples

### Basic Path Following

```c
#include <retro/path.h>

/* Define keyframes (static/const for ROM storage) */
static const retro_path_keyframe_t dive_path[] = {
    { 160, -16, 0 },    /* Start: top center, off screen */
    { 100, 80, 30 },    /* Middle: dive left */
    { 80, 220, 60 }     /* End: exit bottom */
};
#define DIVE_PATH_COUNT 3

retro_path_t enemy_path;

void spawn_enemy(void) {
    retro_path_init(&enemy_path, dive_path, DIVE_PATH_COUNT, RETRO_PATH_ONCE);
}

void update_enemy(void) {
    int16_t x, y;
    
    retro_path_update(&enemy_path);
    retro_path_get_position(&enemy_path, &x, &y);
    
    /* Use x, y as enemy position */
    enemy.screen_x = x;
    enemy.screen_y = y;
    
    /* Check if path finished */
    if (retro_path_is_finished(&enemy_path)) {
        despawn_enemy();
    }
}
```

### Looping Patrol Pattern

```c
/* Square patrol path */
static const retro_path_keyframe_t patrol_path[] = {
    { 50, 50, 0 },      /* Top-left */
    { 250, 50, 60 },    /* Top-right */
    { 250, 150, 120 },  /* Bottom-right */
    { 50, 150, 180 },   /* Bottom-left */
};
#define PATROL_COUNT 4

void init_guard(void) {
    retro_path_init(&guard_path, patrol_path, PATROL_COUNT, RETRO_PATH_LOOP);
}

/* Guard will patrol forever, looping through waypoints */
```

### Hovering Enemy (Pingpong)

```c
/* Vertical hover */
static const retro_path_keyframe_t hover_path[] = {
    { 160, 80, 0 },     /* Up position */
    { 160, 100, 30 }    /* Down position */
};
#define HOVER_COUNT 2

void init_floater(void) {
    retro_path_init(&floater_path, hover_path, HOVER_COUNT, RETRO_PATH_PINGPONG);
}

/* Floater will bob up and down continuously */
```

### Combining with Spawn System

```c
#include <retro/spawn.h>
#include <retro/path.h>

/* Path templates by ID */
static const retro_path_keyframe_t* path_templates[] = {
    dive_path,
    curve_left_path,
    curve_right_path,
    wave_path
};

static retro_path_t enemy_paths[RETRO_SPAWN_MAX_ACTIVE];

int8_t on_spawn(const retro_spawn_def_t *def, int16_t scroll_y, void *ud)
{
    int8_t slot = retro_spawn_manager_find_free_slot(&spawn_mgr);
    if (slot < 0) return -1;
    
    retro_spawn_manager_activate_slot(&spawn_mgr, slot, def, scroll_y);
    
    /* Initialize path for this enemy */
    retro_path_init(&enemy_paths[slot],
                    path_templates[def->path_id],
                    get_path_count(def->path_id),
                    RETRO_PATH_ONCE);
    
    return slot;
}

uint8_t on_update(retro_enemy_slot_t *enemy, int16_t scroll_y, void *ud)
{
    uint8_t slot = enemy - spawn_mgr.enemies;
    retro_path_t *path = &enemy_paths[slot];
    int16_t path_x, path_y;
    
    retro_path_update(path);
    retro_path_get_position(path, &path_x, &path_y);
    
    /* Apply path offset to spawn position */
    if (enemy->flags & SPAWN_FLAG_MIRROR_X) {
        path_x = -path_x;  /* Mirror horizontally */
    }
    
    enemy->screen_x = enemy->world_x + path_x;
    enemy->screen_y = enemy->world_y + path_y - scroll_y;
    
    /* Deactivate when path finished and off-screen */
    if (retro_path_is_finished(path) && 
        retro_enemy_is_offscreen(enemy, 20)) {
        return 0;
    }
    
    return 1;
}
```

### Screen-Relative vs World-Relative Paths

**Screen-relative** (default): Path positions are offsets from spawn point
```c
/* Spawn at (100, -16), path moves relative to that */
static const retro_path_keyframe_t relative_path[] = {
    { 0, 0, 0 },       /* At spawn position */
    { 50, 100, 30 },   /* 50 pixels right, 100 pixels down from spawn */
    { 0, 200, 60 }     /* Back to spawn X, 200 pixels down */
};

enemy->screen_x = spawn_x + path_x;
enemy->screen_y = spawn_y + path_y;
```

**World-relative**: Path positions are absolute world coordinates
```c
/* For stationary turrets or world-anchored objects */
static const retro_path_keyframe_t world_path[] = {
    { 1000, 500, 0 },   /* World position */
    { 1050, 480, 30 },
    { 1000, 500, 60 }   /* Back to start */
};

enemy->screen_x = path_x - scroll_x;
enemy->screen_y = path_y - scroll_y;
```

### Formation Patterns

Create formations by using the same path with different offsets:

```c
/* V-formation: 5 enemies with same dive path, offset positions */
static const int16_t formation_offsets[] = {
    0,      /* Center */
    -40,    /* Left 1 */
    40,     /* Right 1 */
    -80,    /* Left 2 */
    80      /* Right 2 */
};

void spawn_v_formation(void) {
    int i;

    for (i = 0; i < 5; i++) {
        spawn_enemy_with_offset(dive_path, formation_offsets[i], i * 5);
    }
}
```

### Pausing During Events

```c
/* Pause all enemy paths during cutscene */
void on_cutscene_start(void) {
    int i;

    for (i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        if (spawn_mgr.enemies[i].state == ENEMY_STATE_ACTIVE) {
            retro_path_pause(&enemy_paths[i]);
        }
    }
}

void on_cutscene_end(void) {
    int i;

    for (i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        if (spawn_mgr.enemies[i].state == ENEMY_STATE_ACTIVE) {
            retro_path_resume(&enemy_paths[i]);
        }
    }
}
```

## Path Design Tips

### Timing

- 60 frames = 1 second
- For smooth motion: 15-30 frames between keyframes
- For snappy attacks: 5-15 frames between keyframes

### Coordinates

- Screen is 320×200
- Spawn off-screen: Y < 0 (top) or Y > 200 (bottom)
- Exit off-screen: Y > 220 gives margin for sprite height

### Common Patterns

**Dive attack:**
```c
{ 160, -20, 0 },    /* Above center */
{ 160, 100, 30 },   /* Dive to player height */
{ 160, 220, 60 }    /* Exit bottom */
```

**Swooping curve:**
```c
{ 0, -20, 0 },      /* Top left */
{ 160, 80, 40 },    /* Curve to center */
{ 320, -20, 80 }    /* Exit top right */
```

**Figure-8 loop:**
```c
{ 160, 60, 0 },     /* Center top */
{ 100, 100, 30 },   /* Left middle */
{ 160, 140, 60 },   /* Center bottom */
{ 220, 100, 90 },   /* Right middle */
{ 160, 60, 120 }    /* Back to start */
```

**Zigzag descent:**
```c
{ 50, 0, 0 },
{ 270, 50, 20 },
{ 50, 100, 40 },
{ 270, 150, 60 },
{ 50, 200, 80 }
```

## Performance

### Memory Usage

- `retro_path_keyframe_t`: 6 bytes per keyframe
- `retro_path_t`: ~18 bytes per path instance
- Keyframe arrays can be const (ROM/flash)

### CPU Cost

- `retro_path_update()`: ~50-100 cycles
  - One 32-bit multiply for lerp
  - Simple comparisons for segment transitions
- Very lightweight per-frame

### Limits

- `RETRO_PATH_MAX_KEYFRAMES`: 16 (configurable in header)
- Maximum path duration: 65535 frames (~18 minutes at 60fps)
- Coordinate range: -32768 to 32767

## Best Practices

1. **Define paths as `const`** - Saves RAM, allows ROM storage
2. **Keep keyframe count low** - 4-8 keyframes usually sufficient
3. **Reuse path templates** - Same path for mirrored enemies
4. **Use spawn flags** - `SPAWN_FLAG_MIRROR_X` instead of separate paths
5. **Check `is_finished()`** - Clean up after one-shot paths

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/path.h` | Header with API and types |
| `engine/src/path/path.c` | Implementation (~223 lines) |
| `tests/test_path.c` | Unit tests |
| `demos/modex_demo/src/path_test.c` | Visual demo |

## See Also

- [SPAWN_SYSTEM.md](SPAWN_SYSTEM.md) - Trigger-based enemy management
- [ENTITY_SYSTEM.md](ENTITY_SYSTEM.md) - Entity lifecycle
- [CAMERA_SYSTEM.md](CAMERA_SYSTEM.md) - Camera follow modes
