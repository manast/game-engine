# Entity Lifecycle System

The Entity system provides a standardized state machine for game entities (players, enemies, NPCs) with health management, death animations, invincibility frames, and respawn support.

## Overview

Every game entity that can take damage and die should use `retro_entity_t` to manage its lifecycle. This separates **lifecycle logic** (alive, dying, dead) from **rendering logic** (`retro_actor_t`) and **collision logic** (`retro_collision_box_t`).

```
┌─────────────────────────────────────────────────────────────┐
│                      GAME ENTITY                            │
├─────────────────┬─────────────────┬─────────────────────────┤
│ retro_entity_t  │ retro_actor_t   │ retro_collision_box_t   │
│ (lifecycle)     │ (rendering)     │ (collision)             │
├─────────────────┼─────────────────┼─────────────────────────┤
│ • health        │ • world_x/y     │ • aabb                  │
│ • state (alive/ │ • vram_addr     │ • layer/mask            │
│   dying/dead)   │ • visibility    │                         │
│ • death_timer   │                 │                         │
│ • invincibility │                 │                         │
└─────────────────┴─────────────────┴─────────────────────────┘
```

## State Machine

```
                    ┌──────────────┐
                    │    ALIVE     │◄─────────────┐
                    │  (can move,  │              │
                    │  take damage)│              │
                    └──────┬───────┘              │
                           │                      │
                    damage │                      │ respawn()
                    (health│→0)                   │
                           ▼                      │
                    ┌──────────────┐              │
              ┌─────│    DYING     │              │
              │     │  (animation) │              │
              │     └──────┬───────┘              │
              │            │                      │
              │     timer  │ expires              │
              │            ▼                      │
              │     ┌──────────────┐              │
              │     │     DEAD     │──────────────┘
              │     │  (awaiting   │
              │     │   respawn)   │
              │     └──────────────┘
              │
              │ damage (health > 0)
              ▼
       ┌──────────────┐
       │  INVINCIBLE  │───────► ALIVE
       │  (flashing)  │   timer expires
       └──────────────┘
```

## Quick Start

### Player Entity

```c
#include "retro/entity.h"

retro_entity_t player_entity;
retro_actor_t player_actor;

/* Initialize with 3 health, 60-frame death animation */
retro_entity_init(&player_entity, 3, 60);
retro_entity_set_spawn(&player_entity, 160, 100);

/* Game loop */
while (running) {
    /* Update entity timers and state */
    if (retro_entity_update(&player_entity)) {
        /* Entity just died - handle respawn */
        retro_entity_respawn(&player_entity);
        player_actor.world_x = player_entity.spawn_x;
        player_actor.world_y = player_entity.spawn_y;
        retro_camera_snap_to_target(&camera);
    }
    
    /* Only process input if alive */
    if (retro_entity_is_alive(&player_entity)) {
        handle_player_input();
        move_player();
    }
    
    /* Collision handling */
    if (retro_entity_can_take_damage(&player_entity)) {
        if (check_enemy_collision()) {
            retro_entity_damage(&player_entity, 1);
            retro_camera_shake(&camera, 12, 30, SHAKE_TYPE_DECAY);
        }
    }
    
    /* Render - flash during dying/invincibility */
    if (retro_entity_should_draw(&player_entity)) {
        draw_player_sprite();
    }
}
```

### Enemy Entity

```c
typedef struct {
    retro_entity_t entity;
    retro_actor_t actor;
    retro_collision_box_t box;
    int8_t direction;
    int16_t start_x;
} enemy_t;

void spawn_enemy(enemy_t *e, int16_t x, int16_t y)
{
    /* Initialize entity: 1 health, 20-frame death animation */
    retro_entity_config_t config = {
        .max_health = 1,
        .death_timer_frames = 20,
        .invincible_frames = 0,     /* Enemies don't get invincibility */
        .flash_rate = 0,
        .death_mode = ENTITY_DEATH_REMOVE
    };
    retro_entity_init_ex(&e->entity, &config);
    
    retro_actor_init(&e->actor, x, y, 16, 16, 0);
    /* ... collision init ... */
}

void update_enemy(enemy_t *e)
{
    /* Update entity timers */
    if (retro_entity_update(&e->entity)) {
        /* Entity just died - remove from game */
        remove_enemy_from_pool(e);
        return;
    }
    
    /* Only move if alive (not dying/dead) */
    if (retro_entity_is_alive(&e->entity)) {
        patrol_movement(e);
    }
}

void check_bullet_hit(enemy_t *e, projectile_t *bullet)
{
    if (retro_entity_can_take_damage(&e->entity)) {
        if (check_aabb_collision(&e->box, bullet)) {
            retro_entity_kill(&e->entity);  /* Instant kill */
            despawn_bullet(bullet);
        }
    }
}

void draw_enemy(enemy_t *e)
{
    if (retro_entity_is_dead(&e->entity)) {
        return;  /* Don't draw dead enemies */
    }
    
    /* Select sprite based on state */
    uint16_t sprite;
    if (retro_entity_is_dying(&e->entity)) {
        sprite = ENEMY_DEATH_SPRITE;
    } else {
        sprite = ENEMY_NORMAL_SPRITE;
    }
    
    draw_sprite(e->actor.vram_addr, sprite);
}
```

## API Reference

### Initialization

```c
/* Full configuration */
retro_entity_config_t config = {
    .max_health = 3,
    .death_timer_frames = 60,    /* Frames in DYING state */
    .invincible_frames = 90,     /* Frames after taking non-fatal damage */
    .flash_rate = 2,             /* Flash mask (2 = every 4 frames) */
    .death_mode = ENTITY_DEATH_RESPAWN
};
retro_entity_init_ex(&entity, &config);

/* Simple initialization (uses defaults) */
retro_entity_init(&entity, health, death_frames);

/* Set respawn point */
retro_entity_set_spawn(&entity, x, y);
```

### Update (call once per frame)

```c
/* Returns 1 if entity transitioned to DEAD this frame */
int just_died = retro_entity_update(&entity);

if (just_died) {
    /* Handle death:
     * - Enemies: remove from pool
     * - Player: respawn or game over
     */
}
```

### Damage and Death

```c
/* Apply damage (respects invincibility) */
int killed = retro_entity_damage(&entity, 1);

/* Instant kill (ignores health) */
retro_entity_kill(&entity);

/* Heal */
retro_entity_heal(&entity, 1);

/* Respawn (resets to ALIVE with full health) */
retro_entity_respawn(&entity);
```

### State Queries

| Function | Returns true when |
|----------|-------------------|
| `retro_entity_is_alive()` | ALIVE or INVINCIBLE |
| `retro_entity_can_take_damage()` | ALIVE only |
| `retro_entity_is_dying()` | DYING state |
| `retro_entity_is_dead()` | DEAD state |
| `retro_entity_should_draw()` | Should render this frame (handles flash) |

### One-Frame Flags

```c
entity.just_died;      /* 1 for one frame when transitioning to DEAD */
entity.just_respawned; /* 1 for one frame after respawn() */
entity.just_damaged;   /* 1 for one frame when taking any damage */
```

## Flash Effect

The entity system provides automatic flash timing for visual feedback during invincibility and death animations.

**Flash Rate** determines how fast the entity flashes:
- `flash_rate = 1`: Flash every 2 frames (very fast)
- `flash_rate = 2`: Flash every 4 frames (default)
- `flash_rate = 3`: Flash every 8 frames (slow)

```c
/* In render code: */
if (retro_entity_should_draw(&entity)) {
    /* Normal draw */
    draw_sprite(vram_addr, sprite_src);
} else {
    /* Flashing - skip draw, but still update VRAM tracking */
    actor.vram_addr = new_vram;
}
```

## Integration with Other Systems

### With Actor System

```c
/* Actor handles rendering, entity handles lifecycle */
retro_actor_t actor;
retro_entity_t entity;

/* Combine for game object */
typedef struct {
    retro_actor_t actor;
    retro_entity_t entity;
    retro_collision_box_t collision;
} game_object_t;
```

### With Collision System

```c
/* Remove collision when entity starts dying */
if (entity.just_damaged && retro_entity_is_dying(&entity)) {
    retro_collision_remove(&collision_world, &object.collision);
}

/* Or remove immediately in kill function */
void kill_enemy(enemy_t *e) {
    retro_entity_kill(&e->entity);
    retro_collision_remove(&g_collision, &e->box);
}
```

### With Camera System

```c
/* Screen shake on player damage */
if (player.entity.just_damaged) {
    retro_camera_shake(&camera, 8, 15, SHAKE_TYPE_DECAY);
}

/* Big shake on player death */
if (player.entity.just_died) {
    retro_camera_shake(&camera, 12, 30, SHAKE_TYPE_DECAY);
}

/* Snap camera after respawn */
if (player.entity.just_respawned) {
    retro_camera_snap_to_target(&camera);
}
```

## Memory Layout

```c
sizeof(retro_entity_t) = 16 bytes

Offset  Size  Field
------  ----  -----
0       1     state
1       1     health
2       1     max_health
3       1     death_timer
4       1     invincible_timer
5       1     death_timer_frames
6       1     invincible_frames
7       1     flash_rate
8       1     death_mode
9       1     frame_counter
10      1     just_died
11      1     just_respawned
12      1     just_damaged
13      1     (padding)
14      2     spawn_x
16      2     spawn_y
```

## Best Practices

1. **Always check `can_take_damage()` before applying damage** - prevents double-hits
2. **Remove collision on death** - prevents dead entities from blocking
3. **Use `should_draw()` for flash effect** - consistent visual feedback
4. **Set spawn point early** - required for respawn to work correctly
5. **Check `just_died` for death triggers** - camera shake, sound effects, etc.

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/entity.h` | Header with full API |
| `engine/src/entity/entity.c` | Implementation |
