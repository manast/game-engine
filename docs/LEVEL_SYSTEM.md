# Level and Goal System

## Overview

The level system provides structured game progression with flexible goal tracking. Key features:

- **Multiple goal types**: Kill, collect, reach, survive, destroy, protect, custom
- **Flexible completion**: "Complete X of Y goals" or "all required goals"
- **Required vs optional goals**: Bonus objectives don't block progression
- **Time-based goals**: Survive/protect with automatic frame counting
- **Hidden goals**: Discover during gameplay
- **Callbacks**: React to goal/level completion events

## Quick Start

```c
#include <retro/level.h>

/* Define goals */
retro_goal_t goals[3];
retro_level_t level;

/* Initialize goals */
retro_goal_init_kill(&goals[0], 10);          /* Kill 10 enemies */
retro_goal_set_id(&goals[0], 1);
retro_goal_set_description(&goals[0], "Defeat 10 slimes");

retro_goal_init_collect(&goals[1], 5);        /* Collect 5 coins */
retro_goal_set_id(&goals[1], 2);
retro_goal_set_required(&goals[1], 0);        /* Optional bonus */
retro_goal_set_description(&goals[1], "Collect 5 coins (bonus)");

retro_goal_init_reach(&goals[2], 900, 50, 32, 64);  /* Reach exit */
retro_goal_set_id(&goals[2], 3);
retro_goal_set_description(&goals[2], "Reach the exit");

/* Initialize level: need 2 of 3 goals to complete */
retro_level_init(&level, goals, 3, 2);
retro_level_set_id(&level, 1);
retro_level_start(&level);

/* Game loop */
while (retro_level_is_playing(&level)) {
    /* Update input, physics, etc. */
    
    /* When enemy dies */
    if (enemy_killed) {
        retro_goal_add_progress(&goals[0], 1);
    }
    
    /* When coin collected */
    if (coin_collected) {
        retro_goal_add_progress(&goals[1], 1);
    }
    
    /* Check if player reached exit */
    retro_level_check_reach_goals(&level, 
        player_x, player_y, player_w, player_h);
    
    /* Update level (checks completion, updates survive goals) */
    if (retro_level_update(&level)) {
        if (retro_level_is_complete(&level)) {
            printf("Level complete! %d/%d goals\n",
                   retro_level_get_goals_completed(&level),
                   level.goal_count);
        }
    }
}
```

## Goal Types

| Type | Init Function | Progress | Description |
|------|---------------|----------|-------------|
| `GOAL_TYPE_KILL` | `retro_goal_init_kill(goal, N)` | Manual | Kill N enemies |
| `GOAL_TYPE_COLLECT` | `retro_goal_init_collect(goal, N)` | Manual | Collect N items |
| `GOAL_TYPE_REACH` | `retro_goal_init_reach(goal, x,y,w,h)` | Auto | Reach zone |
| `GOAL_TYPE_SURVIVE` | `retro_goal_init_survive(goal, frames)` | Auto | Survive N frames |
| `GOAL_TYPE_DESTROY` | `retro_goal_init_destroy(goal, N)` | Manual | Destroy N objects |
| `GOAL_TYPE_PROTECT` | `retro_goal_init_protect(goal, frames)` | Auto | Keep entity alive |
| `GOAL_TYPE_CUSTOM` | `retro_goal_init_custom(goal, target)` | Manual | Custom logic |

### Manual vs Auto Progress

**Manual progress** goals (kill, collect, destroy, custom) require explicit calls:
```c
retro_goal_add_progress(&goal, 1);  /* Add 1 to progress */
retro_goal_set_progress(&goal, 5);  /* Set progress to 5 */
```

**Auto progress** goals (survive, protect) increment automatically in `retro_level_update()`.

**Reach goals** are checked with `retro_level_check_reach_goals()` or manually with `retro_goal_check_reach()`.

## Goal Configuration

```c
retro_goal_t goal;
retro_goal_init_kill(&goal, 10);

/* Set unique ID for lookup */
retro_goal_set_id(&goal, 42);

/* Make goal optional (bonus objective) */
retro_goal_set_required(&goal, 0);

/* Hide until discovered */
retro_goal_set_hidden(&goal, 1);

/* UI description */
retro_goal_set_description(&goal, "Defeat all enemies");
```

## Level Configuration

### Simple Initialization

```c
retro_level_t level;
retro_goal_t goals[5];

/* Need 3 of 5 goals to complete */
retro_level_init(&level, goals, 5, 3);
```

### Advanced Configuration

```c
retro_level_config_t config = {
    .goals_required = 3,
    .allow_fail_optional = 1,       /* Can complete if optional goals fail */
    .time_limit_frames = 60 * 120,  /* 2 minutes at 60fps */
    .on_complete = on_level_complete,
    .on_goal_complete = on_goal_complete
};

retro_level_init_ex(&level, goals, 5, &config);
```

### Time Limit

```c
/* Set 90 second time limit (at 60fps) */
retro_level_set_time_limit(&level, 60 * 90);

/* In game loop */
uint16_t remaining = retro_level_get_time_remaining(&level);
uint16_t seconds = remaining / 60;
printf("Time: %d:%02d\n", seconds / 60, seconds % 60);
```

## Callbacks

```c
void on_level_complete(uint8_t level_id, uint8_t success)
{
    if (success) {
        printf("Level %d complete!\n", level_id);
        /* Load next level */
    } else {
        printf("Level %d failed!\n", level_id);
        /* Show retry screen */
    }
}

void on_goal_complete(uint8_t goal_id, uint8_t success)
{
    if (success) {
        /* Play goal complete sound/animation */
        printf("Goal %d complete!\n", goal_id);
    } else {
        /* Player failed a goal (protect target died, etc.) */
        printf("Goal %d failed!\n", goal_id);
    }
}

retro_level_set_complete_callback(&level, on_level_complete);
retro_level_set_goal_callback(&level, on_goal_complete);
```

## Level States

```
LOADING → INTRO → PLAYING ←→ PAUSED
                     ↓
              COMPLETE / FAILED
                     ↓
                  EXITING
```

| State | Description |
|-------|-------------|
| `LEVEL_STATE_LOADING` | Initial state, loading assets |
| `LEVEL_STATE_INTRO` | Playing intro cutscene/text |
| `LEVEL_STATE_PLAYING` | Active gameplay |
| `LEVEL_STATE_PAUSED` | Paused (menu open) |
| `LEVEL_STATE_COMPLETE` | All required goals met |
| `LEVEL_STATE_FAILED` | Time ran out or required goal failed |
| `LEVEL_STATE_EXITING` | Transitioning to next level |

### State Transitions

```c
retro_level_start(&level);   /* LOADING/INTRO → PLAYING */
retro_level_pause(&level);   /* PLAYING → PAUSED */
retro_level_resume(&level);  /* PAUSED → PLAYING */
retro_level_reset(&level);   /* Any → LOADING (reset goals) */
```

## Goal States

| State | Description |
|-------|-------------|
| `GOAL_STATE_INACTIVE` | Hidden/not yet activated |
| `GOAL_STATE_ACTIVE` | In progress |
| `GOAL_STATE_COMPLETE` | Successfully completed |
| `GOAL_STATE_FAILED` | Failed (for time-limited goals) |

## Example: Shmup Level

```c
/* Boss level: survive waves, kill boss, optional high score */
retro_goal_t goals[3];
retro_level_t level;

/* Survive 30 seconds of waves */
retro_goal_init_survive(&goals[0], 60 * 30);
retro_goal_set_id(&goals[0], 1);
retro_goal_set_description(&goals[0], "Survive the waves");

/* Kill the boss */
retro_goal_init_kill(&goals[1], 1);
retro_goal_set_id(&goals[1], 2);
retro_goal_set_description(&goals[1], "Defeat the boss");

/* Bonus: kill 50 enemies total */
retro_goal_init_kill(&goals[2], 50);
retro_goal_set_id(&goals[2], 3);
retro_goal_set_required(&goals[2], 0);  /* Optional */
retro_goal_set_description(&goals[2], "Kill 50 enemies (bonus)");

/* Need survive + boss kill (2 required goals) */
retro_level_init(&level, goals, 3, 2);

/* In game loop */
if (enemy_killed) {
    retro_goal_add_progress(&goals[1], enemy_is_boss ? 1 : 0);
    retro_goal_add_progress(&goals[2], 1);  /* Count for bonus */
}
```

## Example: Platformer Level

```c
/* Multi-objective level */
retro_goal_t goals[5];

retro_goal_init_collect(&goals[0], 3);
retro_goal_set_description(&goals[0], "Find 3 keys");

retro_goal_init_kill(&goals[1], 5);
retro_goal_set_description(&goals[1], "Defeat 5 enemies");

retro_goal_init_reach(&goals[2], 900, 50, 32, 64);
retro_goal_set_description(&goals[2], "Reach the exit");

retro_goal_init_collect(&goals[3], 100);
retro_goal_set_required(&goals[3], 0);  /* Bonus */
retro_goal_set_description(&goals[3], "Collect 100 coins");

retro_goal_init_survive(&goals[4], 60 * 180);
retro_goal_set_required(&goals[4], 0);  /* Bonus: speedrun */
retro_goal_set_description(&goals[4], "Complete in under 3 minutes");

/* Need 3 goals, but there are 5 available */
retro_level_init(&level, goals, 5, 3);
```

## API Reference

### Goal Functions

| Function | Description |
|----------|-------------|
| `retro_goal_init(goal)` | Initialize empty goal |
| `retro_goal_init_kill(goal, count)` | Kill N enemies |
| `retro_goal_init_collect(goal, count)` | Collect N items |
| `retro_goal_init_reach(goal, x,y,w,h)` | Reach zone |
| `retro_goal_init_survive(goal, frames)` | Survive N frames |
| `retro_goal_init_destroy(goal, count)` | Destroy N objects |
| `retro_goal_init_protect(goal, frames)` | Protect for N frames |
| `retro_goal_init_custom(goal, target)` | Custom goal |
| `retro_goal_add_progress(goal, amount)` | Add to progress |
| `retro_goal_set_progress(goal, value)` | Set progress directly |
| `retro_goal_check_reach(goal, x,y,w,h)` | Check reach zone |
| `retro_goal_complete(goal)` | Mark complete |
| `retro_goal_fail(goal)` | Mark failed |
| `retro_goal_activate(goal)` | Activate hidden goal |

### Level Functions

| Function | Description |
|----------|-------------|
| `retro_level_init(level, goals, count, required)` | Simple init |
| `retro_level_init_ex(level, goals, count, config)` | Full config |
| `retro_level_start(level)` | Begin gameplay |
| `retro_level_pause(level)` | Pause level |
| `retro_level_resume(level)` | Resume from pause |
| `retro_level_update(level)` | Update each frame |
| `retro_level_check_reach_goals(level, x,y,w,h)` | Check reach goals |
| `retro_level_reset(level)` | Reset to initial state |
| `retro_level_find_goal(level, id)` | Find goal by ID |
| `retro_level_is_complete(level)` | Check if complete |
| `retro_level_is_failed(level)` | Check if failed |
| `retro_level_get_goals_completed(level)` | Count completed |
| `retro_level_get_time_remaining(level)` | Time left (frames) |

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/level.h` | API header |
| `engine/src/level/level.c` | Implementation |

## Memory Usage

- `retro_goal_t`: 24 bytes
- `retro_level_t`: 26 bytes + pointer to goals array
- Goals array: 24 × N bytes (user-allocated)

Total for 8-goal level: ~220 bytes
