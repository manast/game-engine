# Camera System

## Overview

The Retro Game Engine camera system provides modern, smooth camera behavior for 2D games while remaining fully compatible with DOS 16-bit environments (all integer math, no floating point). The camera sits between game logic and rendering, producing scroll coordinates that feed into the tilemap and viewport systems.

**Key Features:**
- **Multiple follow modes**: Instant, smooth, dead zone, look-ahead
- **Auto-scroll**: Constant velocity scrolling for shmups
- **Screen shake**: Random, sinusoidal, and decay shake effects
- **World bounds**: Automatic clamping to prevent scrolling past map edges
- **Sub-pixel precision**: 8.8 fixed-point for smooth sub-pixel movement
- **DOS compatible**: Pure integer math, static allocation

## Architecture

```
┌─────────────────────────────────────────────────────────────────────────┐
│                         CAMERA SYSTEM FLOW                              │
├─────────────────────────────────────────────────────────────────────────┤
│                                                                         │
│   Game Logic                     Camera System                          │
│   ┌──────────────┐              ┌──────────────────────────────────┐   │
│   │ player.x     │─────────────▶│ retro_camera_t                   │   │
│   │ player.y     │   target     │                                  │   │
│   └──────────────┘   pointer    │  ┌─────────────────────────────┐ │   │
│                                 │  │ Mode Processing:            │ │   │
│   ┌──────────────┐              │  │ • INSTANT: snap to target   │ │   │
│   │ Input/Events │──────────────│  │ • SMOOTH: lerp toward target│ │   │
│   │ (shake, etc) │   triggers   │  │ • DEADZONE: push at edges   │ │   │
│   └──────────────┘              │  │ • LOOKAHEAD: lead target    │ │   │
│                                 │  │ • AUTOSCROLL: constant vel  │ │   │
│                                 │  └─────────────────────────────┘ │   │
│                                 │              ↓                   │   │
│                                 │  ┌─────────────────────────────┐ │   │
│                                 │  │ Bounds Clamping             │ │   │
│                                 │  └─────────────────────────────┘ │   │
│                                 │              ↓                   │   │
│                                 │  ┌─────────────────────────────┐ │   │
│                                 │  │ Shake Processing            │ │   │
│                                 │  └─────────────────────────────┘ │   │
│                                 │              ↓                   │   │
│                                 │  cam.x, cam.y (final output)    │   │
│                                 └──────────────────────────────────┘   │
│                                              ↓                          │
│   Rendering                                                             │
│   ┌──────────────────────────────────────────────────────────────────┐ │
│   │ retro_modex_tilemap_set_scroll(&tilemap, cam.x, cam.y);          │ │
│   │ retro_viewport_set_position(&viewport, cam.x, cam.y);            │ │
│   └──────────────────────────────────────────────────────────────────┘ │
│                                                                         │
└─────────────────────────────────────────────────────────────────────────┘
```

## Quick Start

### 1. Include Header

```c
#include <retro/camera.h>
```

### 2. Initialize Camera

```c
retro_camera_t camera;
retro_camera_init(&camera, SCREEN_WIDTH, SCREEN_HEIGHT);  /* e.g., 320, 200 */

/* Set world bounds (prevents scrolling past map edges) */
retro_camera_set_bounds(&camera, 0, 0, 
                        map_width * TILE_SIZE, 
                        map_height * TILE_SIZE);

/* Set target to follow (pointer to player position) */
retro_camera_set_target(&camera, &player.world_x, &player.world_y);

/* Offset to center sprite (e.g., -8 for 16px sprite) */
retro_camera_set_offset(&camera, -8, -8);

/* Choose follow mode */
retro_camera_set_mode(&camera, CAMERA_MODE_SMOOTH);
retro_camera_set_smooth_speed(&camera, 8);  /* 1=slow, 16=instant */
```

### 3. Game Loop Integration

```c
while (running) {
    /* 1. Update player position (movement, physics, etc.) */
    player.world_x += player_velocity_x;
    player.world_y += player_velocity_y;
    
    /* 2. Update camera (calculates new scroll position) */
    retro_camera_update(&camera);
    
    /* 3. Apply camera position to tilemap and viewport */
    retro_modex_tilemap_set_scroll(&tilemap, camera.x, camera.y);
    retro_viewport_set_position(&viewport, camera.x, camera.y);
    
    /* 4. Render frame... */
}
```

## Camera Modes

### CAMERA_MODE_INSTANT

Classic NES-style camera that instantly snaps to center on the target.

```c
retro_camera_set_mode(&camera, CAMERA_MODE_INSTANT);
```

**Use for:** Retro-style games, precise camera control, cutscenes.

### CAMERA_MODE_SMOOTH

Modern smooth interpolation toward the target position. Creates a "floaty" feel.

```c
retro_camera_set_mode(&camera, CAMERA_MODE_SMOOTH);
retro_camera_set_smooth_speed(&camera, 8);  /* 1-16 */
```

| Speed | Feel |
|-------|------|
| 1-4 | Very floaty, cinematic |
| 5-8 | Balanced, modern platformer |
| 9-12 | Responsive, action games |
| 13-16 | Nearly instant |

**Use for:** Modern platformers, adventure games, any game wanting a polished feel.

### CAMERA_MODE_DEADZONE

Target can move freely within a rectangular "dead zone" without the camera moving. Camera only pushes when target exits the zone.

```c
retro_camera_set_mode(&camera, CAMERA_MODE_DEADZONE);
retro_camera_set_deadzone(&camera, 
    100,   /* left margin (pixels from screen left) */
    100,   /* right margin (pixels from screen right) */
    60,    /* top margin */
    60);   /* bottom margin */
```

**Example for 320x200 screen:**
- Dead zone of 120x80 pixels centered: `set_deadzone(100, 100, 60, 60)`
- Large horizontal freedom: `set_deadzone(40, 40, 80, 80)`

**Use for:** Exploration games, Metroidvania, games with lots of backtracking.

### CAMERA_MODE_LOOKAHEAD

Camera leads in the direction of movement, showing more of what's ahead.

```c
retro_camera_set_mode(&camera, CAMERA_MODE_LOOKAHEAD);
retro_camera_set_lookahead(&camera,
    60,    /* horizontal look-ahead distance */
    30,    /* vertical look-ahead distance */
    4);    /* look-ahead speed (1-16) */
```

**Use for:** Fast-paced platformers, racing games, games where seeing ahead is important.

### CAMERA_MODE_AUTOSCROLL

Camera moves at a constant velocity, ignoring the target. Classic shmup behavior.

```c
retro_camera_set_mode(&camera, CAMERA_MODE_AUTOSCROLL);
retro_camera_set_autoscroll(&camera,
    0,      /* horizontal velocity (8.8 fixed point) */
    -128);  /* vertical velocity: -0.5 pixels/frame (scrolling up) */
```

**Velocity values (8.8 fixed point):**
| Value | Speed |
|-------|-------|
| 64 | 0.25 pixels/frame (15 px/sec at 60fps) |
| 128 | 0.5 pixels/frame (30 px/sec) |
| 256 | 1 pixel/frame (60 px/sec) |
| 512 | 2 pixels/frame (120 px/sec) |

**Use for:** Shoot 'em ups, auto-scrolling levels, endless runners.

### CAMERA_MODE_MANUAL

No target tracking. Full manual control via `retro_camera_set_position()` and `retro_camera_move()`.

```c
retro_camera_set_mode(&camera, CAMERA_MODE_MANUAL);
retro_camera_set_position(&camera, 100, 50);
retro_camera_move(&camera, 2, 0);  /* Move right 2 pixels */
```

**Use for:** Cutscenes, map screens, debugging.

### CAMERA_MODE_PLATFORMER

**Designed for platformers.** Smooth horizontal follow, but vertical tracking only updates when the player is grounded. This prevents the camera from jerking up and down during jumps.

```c
retro_camera_set_mode(&camera, CAMERA_MODE_PLATFORMER);
retro_camera_set_smooth_speed(&camera, 10);

/* In game loop, after collision detection: */
retro_camera_set_grounded(&camera, move_result.on_ground);
```

**Behavior:**
- **X axis:** Smooth follow (uses `smooth_speed`)
- **Y axis:** Only updates target when `grounded=1`, otherwise stays locked to last ground position

**Use for:** Platformers, Metroidvanias, any game with jumping where camera jitter is distracting.

### CAMERA_MODE_SHMUP

**Designed for shoot 'em ups.** Combines auto-scroll on the primary axis with constrained follow on the secondary axis. Perfect for vertical or horizontal scrolling shooters where the player can dodge within a limited range.

```c
retro_camera_set_mode(&camera, CAMERA_MODE_SHMUP);
retro_camera_set_shmup(&camera,
    128,   /* scroll_speed: 0.5 px/frame on primary axis (8.8 fixed) */
    32,    /* horizontal_slack: ±32 pixels (±2 tiles) horizontal follow */
    0,     /* vertical_slack: not used for vertical shmup */
    8,     /* follow_speed: how fast secondary axis follows (1-16) */
    1);    /* scroll_vertical: 1=vertical shmup, 0=horizontal shmup */
```

**Vertical Shmup (scroll_vertical=1):**
- Y axis: Auto-scrolls at `scroll_speed`
- X axis: Follows player within `±horizontal_slack` pixels from center

**Horizontal Shmup (scroll_vertical=0):**
- X axis: Auto-scrolls at `scroll_speed`
- Y axis: Follows player within `±vertical_slack` pixels from center

**Integration with tilemap vertical mode:**
```c
/* Tilemap supports ±2 tiles (32 pixels) horizontal slack */
retro_camera_set_shmup(&camera, 128, 32, 0, 8, 1);
```

**Use for:** Vertical shooters (1942, Raiden), horizontal shooters (Gradius, R-Type).

## Screen Shake

Add impact and feedback with screen shake effects.

### Basic Shake

```c
/* Random shake: intensity 8, duration 20 frames */
retro_camera_shake(&camera, 8, 20, SHAKE_TYPE_RANDOM);
```

### Shake Types

| Type | Behavior | Use For |
|------|----------|---------|
| `SHAKE_TYPE_RANDOM` | Random displacement each frame | Explosions, impacts |
| `SHAKE_TYPE_SINE` | Smooth sinusoidal oscillation | Rumble, engines |
| `SHAKE_TYPE_DECAY` | Starts strong, fades out | Hit reactions |

### Directional Shake

```c
/* Horizontal-only shake (e.g., horizontal hit) */
retro_camera_shake_ex(&camera, 10, 0, 15, SHAKE_TYPE_DECAY);

/* Vertical-only shake (e.g., landing impact) */
retro_camera_shake_ex(&camera, 0, 12, 10, SHAKE_TYPE_RANDOM);
```

### Stopping Shake

```c
retro_camera_shake_stop(&camera);

/* Check if shaking */
if (retro_camera_is_shaking(&camera)) {
    /* Still shaking... */
}
```

## World Bounds

Prevent the camera from scrolling past the map edges.

```c
/* Set bounds to map dimensions */
retro_camera_set_bounds(&camera, 
    0, 0,                                /* min X, min Y */
    map_width * 16, map_height * 16);    /* max X, max Y */

/* Camera will clamp to keep viewport within bounds:
 * - Min scroll = bounds_min
 * - Max scroll = bounds_max - viewport_size
 */
```

### Clearing Bounds

```c
/* Allow camera to scroll anywhere (useful for cutscenes) */
retro_camera_clear_bounds(&camera);
```

## API Reference

### Initialization

| Function | Description |
|----------|-------------|
| `retro_camera_init(cam, width, height)` | Initialize camera with viewport dimensions |
| `retro_camera_reset(cam)` | Reset camera state (keeps configuration) |

### Target Tracking

| Function | Description |
|----------|-------------|
| `retro_camera_set_target(cam, &x, &y)` | Set target position pointers |
| `retro_camera_set_offset(cam, ox, oy)` | Offset from target (for centering sprites) |
| `retro_camera_snap_to_target(cam)` | Instantly center on target |

### Mode Configuration

| Function | Description |
|----------|-------------|
| `retro_camera_set_mode(cam, mode)` | Set follow mode |
| `retro_camera_set_smooth_speed(cam, 1-16)` | Configure smooth interpolation speed |
| `retro_camera_set_deadzone(cam, l, r, t, b)` | Configure dead zone margins |
| `retro_camera_set_lookahead(cam, dx, dy, speed)` | Configure look-ahead distance |
| `retro_camera_set_autoscroll(cam, vx, vy)` | Configure auto-scroll velocity |

### Bounds

| Function | Description |
|----------|-------------|
| `retro_camera_set_bounds(cam, min_x, min_y, max_x, max_y)` | Set world bounds |
| `retro_camera_clear_bounds(cam)` | Disable bounds clamping |

### Shake

| Function | Description |
|----------|-------------|
| `retro_camera_shake(cam, intensity, duration, type)` | Start shake effect |
| `retro_camera_shake_ex(cam, int_x, int_y, duration, type)` | Directional shake |
| `retro_camera_shake_stop(cam)` | Stop shake immediately |
| `retro_camera_is_shaking(cam)` | Check if currently shaking |

### Manual Control

| Function | Description |
|----------|-------------|
| `retro_camera_set_position(cam, x, y)` | Set camera position directly |
| `retro_camera_move(cam, dx, dy)` | Move camera by delta |

### Update

| Function | Description |
|----------|-------------|
| `retro_camera_update(cam)` | Update camera (call once per frame) |

### Utilities

| Function | Description |
|----------|-------------|
| `retro_camera_world_to_screen(cam, wx, wy, &sx, &sy)` | Convert world to screen coords |
| `retro_camera_rect_visible(cam, x, y, w, h)` | Check if rect is on screen |
| `retro_camera_get_center(cam, &cx, &cy)` | Get camera center in world coords |

## Complete Example: Platformer Camera

```c
#include <retro/camera.h>
#include <retro/modex_tilemap.h>
#include <retro/viewport.h>
#include <retro/collision.h>

/* Global state */
retro_camera_t g_camera;
retro_viewport_t g_viewport;
int16_t player_x = 100, player_y = 100;

void game_init(void)
{
    /* Initialize camera */
    retro_camera_init(&g_camera, 320, 200);
    retro_camera_set_bounds(&g_camera, 0, 0, 960, 320);
    retro_camera_set_target(&g_camera, &player_x, &player_y);
    retro_camera_set_offset(&g_camera, -8, -12);  /* Center 16x24 sprite */
    
    /* Use dead zone with smooth follow */
    retro_camera_set_mode(&g_camera, CAMERA_MODE_DEADZONE);
    retro_camera_set_deadzone(&g_camera, 120, 120, 70, 70);
    retro_camera_set_smooth_speed(&g_camera, 10);
    
    /* Snap camera to initial position */
    retro_camera_snap_to_target(&g_camera);
    
    /* Initialize viewport */
    retro_viewport_init(&g_viewport, g_camera.x, g_camera.y, 320, 200);
}

void game_update(void)
{
    /* Update player physics... */
    /* player_x, player_y get updated by collision system */
    
    /* Update camera */
    retro_camera_update(&g_camera);
    
    /* Apply to systems */
    retro_modex_tilemap_set_scroll(&g_tilemap, g_camera.x, g_camera.y);
    retro_viewport_set_position(&g_viewport, g_camera.x, g_camera.y);
}

void on_player_hit(void)
{
    /* Screen shake on damage */
    retro_camera_shake(&g_camera, 6, 12, SHAKE_TYPE_DECAY);
}

void on_explosion(int16_t x, int16_t y)
{
    /* Big shake for explosions */
    retro_camera_shake(&g_camera, 12, 20, SHAKE_TYPE_RANDOM);
}
```

## Complete Example: Vertical Shmup

```c
#include <retro/camera.h>

retro_camera_t g_camera;
int16_t player_x = 160, player_y = 160;

void game_init(void)
{
    retro_camera_init(&g_camera, 320, 200);
    
    /* Long vertical map, narrow horizontal */
    retro_camera_set_bounds(&g_camera, 0, 0, 320, 3200);
    
    /* Auto-scroll upward at 0.5 pixels/frame */
    retro_camera_set_mode(&g_camera, CAMERA_MODE_AUTOSCROLL);
    retro_camera_set_autoscroll(&g_camera, 0, -128);  /* Negative = scroll up */
    
    /* Start at bottom of map */
    retro_camera_set_position(&g_camera, 0, 3000);
}

void game_update(void)
{
    /* Camera auto-scrolls, player moves independently */
    retro_camera_update(&g_camera);
    
    /* Check if player is off-screen (game over condition) */
    int16_t screen_y;
    retro_camera_world_to_screen(&g_camera, player_x, player_y, NULL, &screen_y);
    if (screen_y > 200) {
        /* Player scrolled off bottom! */
        player_died();
    }
}

void on_boss_defeated(void)
{
    /* Big celebration shake! */
    retro_camera_shake(&g_camera, 15, 60, SHAKE_TYPE_RANDOM);
}
```

## Files

| File | Description |
|------|-------------|
| [engine/include/retro/camera.h](../engine/include/retro/camera.h) | Header with full API documentation |
| [engine/src/camera/camera.c](../engine/src/camera/camera.c) | Implementation (~586 lines) |
| [tests/test_camera.c](../tests/test_camera.c) | Unit tests (27 tests) |

## See Also

- [COLLISION_SYSTEM.md](COLLISION_SYSTEM.md) - Physics and collision detection
- [MODEX_ARCHITECTURE.md](MODEX_ARCHITECTURE.md) - Scroll subsystem integration
- [MODEX_GAME_LOOP.md](MODEX_GAME_LOOP.md) - Frame timing and update order
