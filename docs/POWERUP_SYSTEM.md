# Power-Up System

> **Location:** `engine/include/retro/powerup.h`, `engine/src/entity/powerup.c`

The power-up system provides a fixed-capacity pickup pool and tracks permanent,
stacking, timed, and instant effects. It is allocation-free and independent of
the renderer: the engine owns lifecycle state, while each game owns pickup art,
batch submission, sounds, and the gameplay changes applied by callbacks.

## Configuration

Define each power-up type once. Type values are game-defined and must be unique
within a manager.

```c
enum {
    POWERUP_WEAPON = 1,
    POWERUP_SHIELD = 2
};

static const retro_powerup_definition_t powerup_definitions[] = {
    /* type, flags, max level, w, h, vx, vy, lifetime, duration */
    { POWERUP_WEAPON, RETRO_POWERUP_FLAG_STACK_LEVEL,
      3, 14, 14, 0, 1, 360, 0 },
    { POWERUP_SHIELD, RETRO_POWERUP_FLAG_TIMED |
                      RETRO_POWERUP_FLAG_ADD_TIME,
      1, 14, 14, 0, 1, 360, 300 }
};
```

| Flag | Behavior |
|------|----------|
| `RETRO_POWERUP_FLAG_INSTANT` | Calls the collection callback without retaining effect state |
| `RETRO_POWERUP_FLAG_TIMED` | Keeps the effect active for `duration` updates |
| `RETRO_POWERUP_FLAG_STACK_LEVEL` | Raises the effect level up to `max_level` |
| `RETRO_POWERUP_FLAG_ADD_TIME` | Adds `duration` to an active timer instead of replacing it |

A timed definition must have a nonzero duration. A zero lifetime means that a
pickup has no lifetime timeout, although viewport despawning still applies.

## Initialization

```c
retro_powerup_manager_t powerups;

if (retro_powerup_manager_init(
        &powerups,
        powerup_definitions,
        sizeof(powerup_definitions) / sizeof(powerup_definitions[0])) != 0) {
    /* Invalid definitions. */
}

retro_powerup_manager_set_callbacks(
    &powerups, on_powerup_collect, on_powerup_expire, game_state);
retro_powerup_manager_set_despawn_margin(&powerups, 32);
```

Collection callbacks receive the resulting effect level. Use them to update
game-owned state such as weapon patterns, score, audio, and HUD messages. The
expiration callback is called when a timed effect reaches zero or when
`retro_powerup_clear_effect()` requests notification.

## Game Loop

Pickup positions and the collection box use world coordinates.

```c
/* Spawn with movement and lifetime from the definition. */
retro_powerup_spawn(&powerups, POWERUP_WEAPON,
                    defeated_enemy_x, defeated_enemy_y, reward_id);

/* Update once per frame. Timers are measured in update calls. */
retro_powerup_manager_update(&powerups,
                             camera_x, camera_y,
                             viewport_width, viewport_height);

/* Collect every pickup overlapping the player box. */
retro_powerup_manager_collect(&powerups,
                              player_x, player_y,
                              player_width, player_height);
```

Use `retro_powerup_spawn_ex()` when a drop needs per-instance velocity or
lifetime. Use `retro_powerup_grant()` for scripted rewards that should apply
without creating a world pickup.

## Rendering

The manager does not draw or allocate sprite backgrounds. Iterate over
`manager.pickups`, skip inactive slots, convert active pickup positions from
world to screen coordinates, and submit them through the game's normal sprite
batch. This keeps power-up logic usable with page flipping, raster-racing, or a
software renderer without introducing VGA mode changes.

## Queries And Reset

```c
uint8_t level = retro_powerup_get_level(&powerups, POWERUP_WEAPON);
uint16_t shield_time = retro_powerup_get_time(&powerups, POWERUP_SHIELD);
uint8_t shield_active = retro_powerup_is_active(&powerups, POWERUP_SHIELD);
uint8_t drops = retro_powerup_active_pickups(&powerups);

retro_powerup_clear_effect(&powerups, POWERUP_SHIELD, 1);
retro_powerup_manager_reset(&powerups);
```

The manager supports up to `RETRO_POWERUP_MAX_TYPES` definitions and
`RETRO_POWERUP_MAX_PICKUPS` simultaneous world pickups. Reset clears pickups
and effect state while preserving definitions, callbacks, and configuration.