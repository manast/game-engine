# Spawn System

> **Location:** `engine/include/retro/spawn.h`, `engine/src/spawn/spawn.c`

The spawn system provides trigger-based enemy management for arcade-style games. Enemies "wake up" when the camera scroll reaches their trigger position in the level, mimicking classic shmup and arcade game behavior.

## Overview

### The Problem

In scrolling games, enemies need to appear at specific points in the level:
- **World coordinates**: Where enemies are defined in level data
- **Screen coordinates**: What the player sees (320×200 viewport)
- **Timing**: Enemies should spawn when the player reaches them

### The Solution

The spawn system uses **trigger-based spawning**:

```
Map (scrolling upward):
┌─────────────────────────────┐
│  Enemy C (trigger_y = 1200) │  ← Still sleeping
│                             │
│  Enemy B (trigger_y = 800)  │  ← Still sleeping
│                             │
├─────────────────────────────┤ ← scroll_y = 500 (top of screen)
│                             │
│  Enemy A (trigger_y = 400)  │  ← ACTIVE! (scroll passed trigger)
│                             │
│      [PLAYER]               │
├─────────────────────────────┤ ← scroll_y + 200 (bottom)
└─────────────────────────────┘
```

## Architecture

### Components

| Component | Purpose |
|-----------|---------|
| `retro_spawn_def_t` | Static level data: when/where enemies spawn |
| `retro_enemy_slot_t` | Runtime state for active enemies |
| `retro_spawn_manager_t` | Controls spawning and enemy pool |

### Coordinate Systems

**Screen-relative paths** (default):
- Path coordinates relative to spawn position
- Enemy moves independently of scroll
- Best for: Attack patterns, swooping enemies

**World-relative paths** (`SPAWN_FLAG_WORLD_PATH`):
- Path coordinates in world space
- Enemy position affected by scroll
- Best for: Ground turrets, stationary obstacles

## API Reference

### Spawn Definition

```c
typedef struct {
    int16_t trigger_y;      /* Scroll Y that activates spawn */
    int16_t spawn_x;        /* Screen X where enemy appears (0-319) */
    int16_t spawn_y;        /* Screen Y where enemy appears (usually < 0) */
    uint8_t enemy_type;     /* Enemy type ID (game-specific) */
    uint8_t path_id;        /* Path template to follow */
    uint8_t flags;          /* Spawn flags */
    uint8_t delay;          /* Frames to wait after trigger */
} retro_spawn_def_t;
```

### Spawn Flags

| Flag | Value | Description |
|------|-------|-------------|
| `SPAWN_FLAG_NONE` | 0x00 | No special behavior |
| `SPAWN_FLAG_MIRROR_X` | 0x01 | Mirror path horizontally |
| `SPAWN_FLAG_MIRROR_Y` | 0x02 | Mirror path vertically |
| `SPAWN_FLAG_WORLD_PATH` | 0x04 | Path in world coordinates |
| `SPAWN_FLAG_DELAYED` | 0x08 | Add random delay |
| `SPAWN_FLAG_LOOPING` | 0x10 | Respawn when killed |
| `SPAWN_FLAG_BOSS` | 0x20 | Boss enemy (special handling) |

### Enemy States

```c
typedef enum {
    ENEMY_STATE_INACTIVE,   /* Slot is free */
    ENEMY_STATE_SPAWNING,   /* Delay countdown */
    ENEMY_STATE_ACTIVE,     /* Alive and updating */
    ENEMY_STATE_DYING,      /* Death animation playing */
    ENEMY_STATE_EXITING     /* Leaving screen voluntarily */
} retro_enemy_state_t;
```

### Enemy Slot Structure

```c
typedef struct {
    retro_enemy_state_t state;  /* Current state */
    uint8_t enemy_type;         /* Enemy type ID */
    uint8_t path_id;            /* Path being followed */
    uint8_t flags;              /* Spawn flags */
    uint8_t spawn_delay;        /* Remaining delay frames */
    int16_t screen_x;           /* Current screen X */
    int16_t screen_y;           /* Current screen Y */
    int16_t world_x;            /* World X (for world-relative paths) */
    int16_t world_y;            /* World Y (for world-relative paths) */
    uint16_t path_time;         /* Current time in path */
    uint8_t health;             /* Current health */
    uint8_t fire_timer;         /* Frames until next shot */
    uint8_t death_timer;        /* Death animation countdown */
    uint8_t anim_frame;         /* Current animation frame */
    uint16_t user_data;         /* Game-specific data */
} retro_enemy_slot_t;
```

### Manager Functions

```c
/* Initialization */
void retro_spawn_manager_init(retro_spawn_manager_t *mgr,
                              const retro_spawn_def_t *spawns,
                              uint16_t count);

void retro_spawn_manager_reset(retro_spawn_manager_t *mgr);

/* Configuration */
void retro_spawn_manager_set_spawn_callback(retro_spawn_manager_t *mgr,
                                            retro_spawn_callback_t callback,
                                            void *user_data);

void retro_spawn_manager_set_update_callback(retro_spawn_manager_t *mgr,
                                             retro_enemy_update_callback_t callback);

void retro_spawn_manager_enable(retro_spawn_manager_t *mgr, uint8_t enabled);

/* Per-frame update */
void retro_spawn_manager_update(retro_spawn_manager_t *mgr, int16_t scroll_y);

/* Queries */
uint8_t retro_spawn_manager_active_count(const retro_spawn_manager_t *mgr);
retro_enemy_slot_t *retro_spawn_manager_get_enemies(retro_spawn_manager_t *mgr);

/* Slot management */
int8_t retro_spawn_manager_find_free_slot(retro_spawn_manager_t *mgr);
void retro_spawn_manager_activate_slot(retro_spawn_manager_t *mgr,
                                       uint8_t slot,
                                       const retro_spawn_def_t *def,
                                       int16_t scroll_y);
void retro_spawn_manager_deactivate_slot(retro_spawn_manager_t *mgr, uint8_t slot);
void retro_spawn_manager_kill_enemy(retro_spawn_manager_t *mgr, uint8_t slot);

/* State transition helpers */
void retro_spawn_manager_kill_enemy_ex(retro_spawn_manager_t *mgr, 
                                       uint8_t slot, 
                                       uint8_t death_frames);
void retro_spawn_manager_set_exiting(retro_spawn_manager_t *mgr, uint8_t slot);

/* Query helpers */
uint8_t retro_enemy_death_complete(const retro_enemy_slot_t *enemy);
uint8_t retro_enemy_is_offscreen(const retro_enemy_slot_t *enemy, int16_t margin);
```

## Usage Examples

### Basic Setup

```c
#include <retro/spawn.h>

/* Define level spawn data (sorted by trigger_y!) */
static const retro_spawn_def_t level1_spawns[] = {
    /* trigger_y, spawn_x, spawn_y, type, path, flags, delay */
    { 100, 160, -16, ENEMY_FIGHTER, PATH_DIVE, 0, 0 },
    { 150,  80, -16, ENEMY_FIGHTER, PATH_CURVE_LEFT, 0, 0 },
    { 150, 240, -16, ENEMY_FIGHTER, PATH_CURVE_RIGHT, SPAWN_FLAG_MIRROR_X, 0 },
    { 300, 160, -16, ENEMY_BOMBER, PATH_STRAIGHT, 0, 0 },
    { 500, 100, -16, ENEMY_FIGHTER, PATH_WAVE, 0, 0 },
    { 500, 160, -16, ENEMY_FIGHTER, PATH_WAVE, 0, 10 },  /* 10 frame delay */
    { 500, 220, -16, ENEMY_FIGHTER, PATH_WAVE, 0, 20 },  /* 20 frame delay */
    { 2000, 160, -32, ENEMY_BOSS, PATH_BOSS_INTRO, SPAWN_FLAG_BOSS, 0 },
};
#define LEVEL1_SPAWN_COUNT (sizeof(level1_spawns) / sizeof(level1_spawns[0]))

retro_spawn_manager_t spawn_mgr;

void game_init(void) {
    retro_spawn_manager_init(&spawn_mgr, level1_spawns, LEVEL1_SPAWN_COUNT);
}

void game_update(int16_t scroll_y) {
    retro_spawn_manager_update(&spawn_mgr, scroll_y);
}
```

### Custom Spawn Callback

```c
/* Called when enemy should spawn */
int8_t my_spawn_callback(const retro_spawn_def_t *def, 
                         int16_t scroll_y, 
                         void *user_data)
{
    int8_t slot = retro_spawn_manager_find_free_slot(&spawn_mgr);
    if (slot < 0) return -1;  /* No free slots */
    
    /* Activate enemy */
    retro_spawn_manager_activate_slot(&spawn_mgr, slot, def, scroll_y);
    
    /* Custom initialization */
    retro_enemy_slot_t *enemy = &spawn_mgr.enemies[slot];
    enemy->health = get_enemy_health(def->enemy_type);
    enemy->fire_timer = get_enemy_fire_rate(def->enemy_type);
    
    /* Initialize path system for this enemy */
    init_enemy_path(slot, def->path_id, def->flags);
    
    return slot;
}

void game_init(void) {
    retro_spawn_manager_init(&spawn_mgr, level1_spawns, LEVEL1_SPAWN_COUNT);
    retro_spawn_manager_set_spawn_callback(&spawn_mgr, my_spawn_callback, NULL);
}
```

### Custom Update Callback

```c
/* Called each frame for each active enemy */
uint8_t my_enemy_update(retro_enemy_slot_t *enemy, 
                        int16_t scroll_y, 
                        void *user_data)
{
    /* Update path position */
    update_enemy_path(enemy);
    
    /* Handle shooting */
    if (enemy->fire_timer > 0) {
        enemy->fire_timer--;
    } else {
        fire_enemy_bullet(enemy->screen_x + 8, enemy->screen_y + 16);
        enemy->fire_timer = 60;  /* 1 second between shots */
    }
    
    /* Handle death animation */
    if (enemy->state == ENEMY_STATE_DYING) {
        if (retro_enemy_death_complete(enemy)) {
            return 0;  /* Deactivate after death animation */
        }
    }
    
    /* Check if off-screen */
    if (retro_enemy_is_offscreen(enemy, 20)) {
        return 0;  /* Deactivate */
    }
    
    return 1;  /* Keep active */
}

void game_init(void) {
    retro_spawn_manager_init(&spawn_mgr, level1_spawns, LEVEL1_SPAWN_COUNT);
    retro_spawn_manager_set_update_callback(&spawn_mgr, my_enemy_update);
}
```

### Death and Exit Handling

The spawn system provides dedicated support for death animations and voluntary exits:

#### Enemy Lifecycle

```
INACTIVE ──spawn──► SPAWNING ──delay ends──► ACTIVE
                                               │
                          ┌────────────────────┼────────────────────┐
                          │                    │                    │
                          ▼                    ▼                    ▼
                       DYING              EXITING             (off-screen)
                 (death animation)    (flying off)           (auto-cleanup)
                          │                    │                    │
                          └────────────────────┴────────────────────┘
                                               │
                                               ▼
                                           INACTIVE
                                      (slot available for reuse)
```

#### When to Use Each State

| Scenario | Action | Notes |
|----------|--------|-------|
| Player shoots enemy | `kill_enemy(slot)` | Plays death animation, drops powerups |
| Enemy completes attack pattern | `set_exiting(slot)` | Enemy flies off gracefully |
| Enemy leaves screen on its own | `return 0` from callback | Immediate cleanup |
| Boss defeated | `kill_enemy_ex(slot, 120)` | Extended 2-second death sequence |

#### Death Animation Pattern

```c
#define DEATH_ANIM_FRAMES 4    /* 4 explosion frames */
#define DEATH_FRAME_DELAY 8    /* 8 ticks per frame */
#define DEATH_TOTAL_TIME  (DEATH_ANIM_FRAMES * DEATH_FRAME_DELAY)  /* 32 frames */

/* In collision detection */
void check_player_bullet_hit(uint8_t enemy_slot) {
    retro_enemy_slot_t *enemy = &spawn_mgr.enemies[enemy_slot];
    
    if (enemy->health > 0) {
        enemy->health--;
        
        if (enemy->health == 0) {
            /* Start death animation with 32-frame duration */
            retro_spawn_manager_kill_enemy_ex(&spawn_mgr, enemy_slot, DEATH_TOTAL_TIME);
            
            /* Spawn explosion effect, drop powerup, add score, etc. */
            spawn_explosion(enemy->screen_x, enemy->screen_y);
            maybe_drop_powerup(enemy->screen_x, enemy->screen_y);
            add_score(get_enemy_score(enemy->enemy_type));
        }
    }
}

/* In update callback */
uint8_t update_enemy(retro_enemy_slot_t *enemy, int16_t scroll_y, void *ud)
{
    switch (enemy->state) {
        case ENEMY_STATE_ACTIVE:
            /* Normal gameplay: move, shoot, etc. */
            update_enemy_ai(enemy);
            update_enemy_position(enemy);
            break;
            
        case ENEMY_STATE_DYING:
            /* Death animation progress */
            if (enemy->death_timer > 0) {
                enemy->death_timer--;
                /* Calculate animation frame from remaining time */
                enemy->anim_frame = (DEATH_TOTAL_TIME - enemy->death_timer) / DEATH_FRAME_DELAY;
            }
            
            /* Check if death animation complete */
            if (retro_enemy_death_complete(enemy)) {
                return 0;  /* Deactivate - slot now free */
            }
            break;
            
        case ENEMY_STATE_EXITING:
            /* Enemy is flying off - accelerate exit */
            enemy->screen_y += 4;  /* Move down quickly */
            if (retro_enemy_is_offscreen(enemy, 16)) {
                return 0;  /* Deactivate when fully off-screen */
            }
            break;
    }
    
    return 1;  /* Keep active */
}
```

#### Exit Pattern (Enemy Leaves Voluntarily)

For enemies that complete their attack pattern and fly off:

```c
/* Path finished, start exit sequence */
if (retro_path_is_finished(&paths[slot])) {
    retro_spawn_manager_set_exiting(&spawn_mgr, slot);
}

/* In update callback */
case ENEMY_STATE_EXITING:
    /* Exit behavior varies by enemy type */
    switch (enemy->enemy_type) {
        case ENEMY_FIGHTER:
            /* Fighters accelerate downward */
            enemy->screen_y += 4 + enemy->anim_frame;
            enemy->anim_frame++;  /* Accelerating exit */
            break;
            
        case ENEMY_BOMBER:
            /* Bombers exit slowly, still dangerous */
            enemy->screen_y += 2;
            break;
            
        case ENEMY_SWOOPER:
            /* Swoopers curve off to the side */
            enemy->screen_x += (enemy->flags & SPAWN_FLAG_MIRROR_X) ? -3 : 3;
            enemy->screen_y -= 2;  /* Exit upward */
            break;
    }
    
    if (retro_enemy_is_offscreen(enemy, 20)) {
        return 0;  /* Fully gone */
    }
    break;
```

#### Boss Death Sequence

Bosses typically have elaborate death sequences:

```c
#define BOSS_DEATH_DURATION  180   /* 3 seconds at 60fps */
#define BOSS_EXPLOSION_COUNT 12    /* Multiple explosions */

void boss_defeated(uint8_t slot) {
    retro_spawn_manager_kill_enemy_ex(&spawn_mgr, slot, BOSS_DEATH_DURATION);
    
    /* Disable boss from attacking during death */
    spawn_mgr.enemies[slot].fire_timer = 255;  /* Won't shoot */
    
    /* Schedule explosion effects throughout death sequence */
    schedule_boss_explosions(slot, BOSS_EXPLOSION_COUNT);
}

/* In update callback */
case ENEMY_STATE_DYING:
    if (enemy->flags & SPAWN_FLAG_BOSS) {
        /* Boss shakes and spawns explosions */
        enemy->screen_x += (enemy->death_timer & 1) ? 2 : -2;
        
        /* Spawn explosions at random positions on boss */
        if ((enemy->death_timer % 15) == 0) {
            int16_t ex = enemy->screen_x + (rand() % 48) - 8;
            int16_t ey = enemy->screen_y + (rand() % 48) - 8;
            spawn_explosion(ex, ey);
        }
    }
    
    if (retro_enemy_death_complete(enemy)) {
        /* Final big explosion */
        spawn_big_explosion(enemy->screen_x + 16, enemy->screen_y + 16);
        trigger_level_complete();
        return 0;
    }
    break;
```

#### Rendering by State

```c
void render_enemies(void) {
    uint8_t i;
    
    for (i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        retro_enemy_slot_t *enemy = &spawn_mgr.enemies[i];
        
        switch (enemy->state) {
            case ENEMY_STATE_INACTIVE:
            case ENEMY_STATE_SPAWNING:
                /* Don't render */
                break;
                
            case ENEMY_STATE_ACTIVE:
            case ENEMY_STATE_EXITING:
                /* Render normal enemy sprite */
                render_enemy_sprite(enemy->enemy_type, 
                                   enemy->screen_x, enemy->screen_y,
                                   enemy->anim_frame);
                break;
                
            case ENEMY_STATE_DYING:
                /* Render explosion animation */
                render_explosion(enemy->screen_x, enemy->screen_y,
                                enemy->anim_frame);
                break;
        }
    }
}
```

### Formation Patterns

Create formations by using the same trigger_y with different delays:

```c
/* V-formation of 5 fighters */
static const retro_spawn_def_t v_formation[] = {
    { 100, 160, -16, ENEMY_FIGHTER, PATH_DIVE, 0, 0 },   /* Center */
    { 100, 120, -16, ENEMY_FIGHTER, PATH_DIVE, 0, 5 },   /* Left 1 */
    { 100, 200, -16, ENEMY_FIGHTER, PATH_DIVE, 0, 5 },   /* Right 1 */
    { 100,  80, -16, ENEMY_FIGHTER, PATH_DIVE, 0, 10 },  /* Left 2 */
    { 100, 240, -16, ENEMY_FIGHTER, PATH_DIVE, 0, 10 },  /* Right 2 */
};

/* Mirrored pair using MIRROR_X flag */
static const retro_spawn_def_t mirror_pair[] = {
    { 200, 100, -16, ENEMY_SWOOPER, PATH_CURVE_IN, 0, 0 },
    { 200, 220, -16, ENEMY_SWOOPER, PATH_CURVE_IN, SPAWN_FLAG_MIRROR_X, 0 },
};
```

### Integration with Path System

```c
#include <retro/spawn.h>
#include <retro/path.h>

/* Path templates */
static const retro_path_keyframe_t path_dive[] = {
    { 0, 0, 0 },
    { 0, 100, 60 },
    { 0, 220, 120 }
};

static retro_path_t enemy_paths[RETRO_SPAWN_MAX_ACTIVE];

int8_t spawn_with_path(const retro_spawn_def_t *def, int16_t scroll_y, void *ud)
{
    int8_t slot = retro_spawn_manager_find_free_slot(&spawn_mgr);
    if (slot < 0) return -1;
    
    retro_spawn_manager_activate_slot(&spawn_mgr, slot, def, scroll_y);
    
    /* Initialize path for this enemy */
    retro_path_init(&enemy_paths[slot], 
                    get_path_keyframes(def->path_id),
                    get_path_keyframe_count(def->path_id),
                    RETRO_PATH_ONCE);
    
    return slot;
}

uint8_t update_with_path(retro_enemy_slot_t *enemy, int16_t scroll_y, void *ud)
{
    uint8_t slot = enemy - spawn_mgr.enemies;  /* Calculate slot index */
    retro_path_t *path = &enemy_paths[slot];
    
    /* Update path */
    retro_path_update(path);
    
    /* Apply path position to enemy */
    int16_t path_x, path_y;
    retro_path_get_position(path, &path_x, &path_y);
    
    if (enemy->flags & SPAWN_FLAG_MIRROR_X) {
        path_x = -path_x;  /* Mirror horizontally */
    }
    
    /* Screen-relative: add to spawn position */
    enemy->screen_x = enemy->world_x + path_x;
    enemy->screen_y = enemy->world_y + path_y - scroll_y;
    
    /* Deactivate when path finished and off-screen */
    if (retro_path_is_finished(path) && enemy->screen_y > 200) {
        return 0;
    }
    
    return 1;
}
```

## Best Practices

### Level Data Organization

1. **Sort spawns by trigger_y** - Required for efficient scanning
2. **Use defines for enemy types** - `#define ENEMY_FIGHTER 0`
3. **Use defines for path IDs** - `#define PATH_DIVE 0`
4. **Group formations together** - Same trigger_y, different delays

### Memory Efficiency

- `RETRO_SPAWN_MAX_ACTIVE` defaults to 16 slots
- Each slot is ~20 bytes
- Total pool: ~320 bytes
- Adjust in header if needed

### Performance

- Spawns are checked sequentially until trigger_y exceeds scroll_y
- Once an enemy is inactive, its slot is immediately reusable
- Update callback runs for all active enemies every frame

### Typical Flow

```c
/* Game loop */
while (running) {
    /* 1. Update scroll */
    scroll_y += auto_scroll_speed;
    
    /* 2. Update spawn manager (triggers spawns, updates enemies) */
    retro_spawn_manager_update(&spawn_mgr, scroll_y);
    
    /* 3. Check collisions with active enemies */
    for (i = 0; i < RETRO_SPAWN_MAX_ACTIVE; i++) {
        if (spawn_mgr.enemies[i].state == ENEMY_STATE_ACTIVE) {
            check_bullet_collision(&spawn_mgr.enemies[i]);
        }
    }
    
    /* 4. Render enemies */
    /* ... */
}
```

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/spawn.h` | Header with all types and API |
| `engine/src/spawn/spawn.c` | Implementation |
| `tests/test_spawn.c` | Unit tests |

## See Also

- [PATH_SYSTEM.md](PATH_SYSTEM.md) - Keyframe-based movement
- [ENTITY_SYSTEM.md](ENTITY_SYSTEM.md) - Entity lifecycle management
- [COLLISION_SYSTEM.md](COLLISION_SYSTEM.md) - Collision detection
