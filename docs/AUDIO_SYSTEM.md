# Audio System Architecture

## Overview

The Retro Game Engine provides three native DOS audio paths. The recommended
game configuration combines RAD FM music with Sound Blaster sampled effects;
the MOD player can alternatively use Gravis Ultrasound hardware voices for
low-CPU sampled music.

| Component | Hardware | Format | Interrupt | CPU Cost |
|-----------|----------|--------|-----------|----------|
| **RAD Player** (Music) | OPL2/OPL3 FM chip | .RAD files | INT 08h (PIT timer) | Near zero (register writes only) |
| **MOD Player** (Music) | Gravis Ultrasound GF1 | .MOD files | GUS IRQ | Low (tracker and register updates) |
| **MOD/SFX Mixer** | Sound Blaster DAC | .MOD + raw 8-bit PCM | SB IRQ | ~8-12% per active channel at 22050 Hz (286) |

RAD and Sound Blaster run on completely separate interrupt sources and coexist
without conflict. This is the same approach used by many classic DOS games:
OPL for music and the SB DAC for effects. GUS MOD playback is a separate output
choice; its current backend does not implement the SFX API.

## Hardware Architecture

```
                                 8088/286 CPU
                          /         |          \
                  PIT INT 08h   SB IRQ      GUS IRQ
                        |           |            |
                    RAD ISR     publish      publish
                    OPL writes  DMA half     timer tick
                        |           |            |
                        |       retro_mod_service()
                        |        /              \
                 OPL2/OPL3   SB mixer       tracker updates
                                     |            GF1 registers
                                 SB DAC              |
                                                        GF1 voices
```

### Why No Conflict

| Resource | RAD Player | SB MOD/SFX | GUS MOD |
|----------|------------|------------|---------|
| **Timer** | PIT channel 0 | Not used | GF1 timer 2 |
| **IRQ** | INT 08h | SB IRQ 5 or 7 | `ULTRASND` IRQ |
| **I/O Ports** | 388h-38Bh | SB base, usually 220h | GF1 base, usually 240h |
| **DMA** | Not used | Usually channel 1 | Sample upload only; no runtime stream |
| **Memory** | ~3 KB state + shadow regs | Player + DMA buffer + samples | Player + samples + up to 1 MB GF1 DRAM |

The PIT timer is reprogrammed by RAD to fire at the song's BPM rate (~50 Hz).
The Sound Blaster fires its own IRQ when each DMA half completes. That short ISR
publishes the free half; `retro_mod_service()` performs MOD/SFX mixing from the
foreground with interrupts enabled.

The GUS timer IRQ similarly publishes tracker ticks. Foreground service applies
effects and updates direct GF1 voices; the card performs sample stepping,
looping, panning, and mixing at 44.1 kHz with the driver's 14-voice setting.
The steady-state cost is therefore close to FM, but a MOD row can retrigger
several sampled voices at once and requires more GF1 address/control writes than
an OPL update. The driver batches simultaneous note starts in 286 assembly to
keep that short control burst within low-cycle budgets.

## Quick Start

### Music + SFX (Recommended Setup)

```c
#include <retro/rad_player.h>
#include <retro/mod_player.h>

mod_config_t sfx_cfg = {0};
mod_sfx_def_t jump_sfx = {
    .data = jump_sample_data,           /* far pointer to PCM data */
    .length = 2048,
    .loop_start = 0xFFFF,               /* No loop (one-shot) */
    .loop_end = 0xFFFF,
    .default_freq = 11025,              /* Playback rate */
    .default_vol = 64                   /* Max volume */
};
mod_sfx_def_t shoot_sfx = {
    .data = shoot_sample_data,
    .length = 1024,
    .loop_start = 0xFFFF,
    .loop_end = 0xFFFF,
    .default_freq = 22050,
    .default_vol = 48
};

/* --- Music: OPL FM via RAD --- */
retro_rad_init(0);                      /* 0 = auto-detect port */
retro_rad_load("MUSIC.RAD");
retro_rad_play();

/* --- SFX: Sound Blaster DAC via MOD --- */
sfx_cfg.backend = MOD_BACKEND_SB;       /* SFX API is SB-only */
sfx_cfg.mix_freq = 11025;              /* Low rate for XT compatibility */
retro_mod_init(&sfx_cfg);              /* Auto-detect SB from BLASTER env */

/* Register sound effects (raw 8-bit signed PCM samples) */
retro_sfx_register(0, &jump_sfx);

retro_sfx_register(1, &shoot_sfx);

/* Finish blocking prompts and asset loading before starting DMA. */
retro_mod_play_sfx_only();

/* --- Game Loop --- */
while (running) {
    retro_keyboard_update();

    if (retro_key_pressed(KEY_SPACE)) {
        retro_sfx_play_simple(0, 10);   /* Jump SFX, priority 10 */
    }
    if (retro_key_pressed(KEY_FIRE)) {
        retro_sfx_play(1, 64, 5, 128);  /* Shoot SFX, vol 64, pri 5, center */
    }

    /* ... game logic ... */
    retro_mod_service();             /* Before a long render phase */
    /* ... hidden-page rendering and presentation ... */
    retro_mod_service();             /* After retrace-critical work */
}

/* --- Shutdown audio before keyboard/video teardown --- */
retro_rad_stop();
retro_rad_unload();
retro_rad_shutdown();

retro_sfx_stop_all();
retro_mod_shutdown();
```

Always force `MOD_BACKEND_SB` for this arrangement. `MOD_BACKEND_AUTO` prefers
GUS when `ULTRASND` is valid, but GUS SFX voices are not implemented. The
page-flipped 1942 demo follows this contract explicitly: RAD provides music and
the MOD subsystem is pinned to SB for effects.

### Music Only (No Sound Blaster Required)

```c
#include <retro/rad_player.h>

retro_rad_init(0);
retro_rad_load("MUSIC.RAD");
retro_rad_play();

while (running) {
    /* Music plays automatically via PIT timer ISR */
}

retro_rad_stop();
retro_rad_shutdown();
```

### Native GUS MOD Music

```c
#include <retro/mod_player.h>

mod_config_t cfg = {0};
mod_error_t error;

cfg.backend = MOD_BACKEND_GUS;
cfg.master_volume = 64;
error = retro_mod_init(&cfg);
if (error == MOD_OK && retro_mod_load("MUSIC.MOD") == MOD_OK) {
    retro_mod_play();
}

while (running) {
    /* ... game logic ... */
    retro_mod_service();       /* Consume pending GF1 tracker ticks */
    /* ... rendering and presentation ... */
    retro_mod_service();
}

retro_mod_stop();
retro_mod_unload();
retro_mod_shutdown();
```

Use `MOD_BACKEND_AUTO` instead to try GUS first and fall back to Sound Blaster.
The native GUS path reads routing from `ULTRASND`, uploads samples to GF1 DRAM
before playback using 8-bit ISA DMA with a PIO fallback, and does not use the
software mix-rate, interpolation, stereo, or DMA-buffer settings.

### SFX Only (No Music)

```c
#include <retro/mod_player.h>

mod_config_t cfg = {0};
cfg.backend = MOD_BACKEND_SB;
cfg.mix_freq = 22050;
retro_mod_init(&cfg);

/* Register effects, play them — no MOD song loaded */
retro_sfx_register(0, &explosion_def);
retro_mod_play_sfx_only();
retro_sfx_play_simple(0, 10);

while (running) {
    retro_mod_service();
    /* ... game loop ... */
    retro_mod_service();
}

retro_mod_shutdown();
```

## Initialization Order

Recommended initialization sequence for a game:

```c
retro_game_state_t state;

/* 1. Game engine (sets up Mode X and keyboard INT 9h) */
retro_game_init_default(RETRO_GAME_SCROLL_VERTICAL, &state);

/* 2. Music (hooks PIT INT 08h) */
retro_rad_init(0);

/* 3. SFX (hooks SB IRQ, starts DMA) */
{
    mod_config_t sfx_config = {0};
    sfx_config.backend = MOD_BACKEND_SB;
    retro_mod_init(&sfx_config);
}

/* Load assets */
retro_rad_load("LEVEL1.RAD");
retro_sfx_register(SFX_JUMP,    &jump_def);
retro_sfx_register(SFX_SHOOT,   &shoot_def);
retro_sfx_register(SFX_EXPLODE, &explode_def);
retro_sfx_register(SFX_PICKUP,  &pickup_def);

/* Start music */
retro_rad_play();

/* Start the Sound Blaster mixer without loading a MOD song. */
retro_mod_play_sfx_only();
```

Shutdown in reverse order:

```c
/* Stop music first (restores PIT to BIOS rate) */
retro_rad_stop();
retro_rad_unload();
retro_rad_shutdown();

/* Stop SFX (unhooks SB IRQ, stops DMA) */
retro_sfx_stop_all();
retro_mod_shutdown();

/* Game engine last (restores text mode, keyboard) */
retro_game_shutdown();
```

## SFX System Details

The `retro_sfx_*()` API currently requires `MOD_BACKEND_SB`.

### Channels

The MOD player provides **4 dedicated SFX channels** that mix alongside (but independently from) any MOD song. When no MOD song is loaded, only the SFX channels are active.

### Priority System

When all 4 SFX channels are busy, `retro_sfx_play()` steals the channel with the **lowest priority** value:

```c
/* Priority examples */
#define PRI_AMBIENT   1     /* Background sounds — easily stolen */
#define PRI_FOOTSTEP  3
#define PRI_WEAPON    5
#define PRI_EXPLOSION 8
#define PRI_UI        10    /* Menu sounds — never stolen */
```

### Stereo Panning

On Sound Blaster Pro and later, SFX support stereo positioning:

```c
retro_sfx_play(SFX_SHOOT, 64, 5, 0);     /* Hard left */
retro_sfx_play(SFX_SHOOT, 64, 5, 128);   /* Center */
retro_sfx_play(SFX_SHOOT, 64, 5, 255);   /* Hard right */
```

### Sample Format

SFX samples are **raw 8-bit signed PCM** — the same format as MOD instrument data. No headers, no compression. Tools like SOX or Audacity can export in this format.

### CPU Budget

Each active SFX channel adds approximately:

| CPU | Mix Rate | Cost per SFX Channel |
|-----|----------|---------------------|
| 8088 (4.77 MHz) | 11025 Hz | ~15-20% |
| 286 (12 MHz) | 22050 Hz | ~8-12% |
| 386 (33 MHz) | 22050 Hz | ~3-4% |

On an XT, use 11025 Hz and limit to 1-2 simultaneous effects. On 286+, 22050 Hz with all 4 channels is comfortable.

## Level Transitions

### Changing Music

```c
/* Crossfade-style transition */
retro_rad_stop();
retro_rad_unload();
retro_rad_load("LEVEL2.RAD");
retro_rad_play();
```

### Changing SFX Sets

SFX registrations persist across level loads. Re-register slots to swap effects:

```c
/* Level 2: replace ambient sounds, keep weapon sounds */
retro_sfx_register(SFX_AMBIENT, &cave_ambient_def);  /* Overwrite slot */
/* SFX_SHOOT, SFX_EXPLODE etc. remain registered */
```

## Game Sync

Both players expose position queries for synchronizing game events with music:

```c
/* Sync with RAD music */
if (retro_rad_get_order() == 8 && retro_rad_get_line() == 0) {
    trigger_boss_entrance();
}

/* Sync with MOD music (if using MOD for music instead) */
if (retro_mod_get_position() == 4 && retro_mod_get_row() == 0) {
    trigger_cutscene();
}
```

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/rad_player.h` | RAD player API |
| `engine/src/audio/rad_player.c` | RAD player implementation (~1640 lines) |
| `engine/include/retro/mod_player.h` | MOD player + SFX API |
| `engine/src/audio/mod_player.c` | Shared MOD tracker, GUS integration, SB mixer/SFX engine |
| `engine/include/retro/gus.h` | Native GF1 API |
| `engine/src/audio/gus.c` | GF1 hardware driver |
| `engine/asm/audio/gus_update.asm` | Batched GF1 note-start, pitch, and volume I/O |
| `engine/src/audio/mod_mixer.c` | C fallback mixer |
| `engine/asm/audio/mod_mixer.asm` | ASM optimized mixer |
| `engine/src/audio/opl.c` | Low-level OPL2/OPL3 driver |
| `engine/include/retro/opl.h` | OPL driver API |
| `docs/RAD_PLAYER.md` | RAD player detailed documentation |
| `docs/MOD_PLAYER.md` | MOD player detailed documentation |

## Hardware Requirements

| Feature | Minimum Hardware | Notes |
|---------|-----------------|-------|
| FM Music (RAD) | Any OPL2 card (Ad Lib, SB 1.x+) | Works on XT 4.77 MHz |
| Native MOD music | Gravis Ultrasound | 256 KB minimum; up to 1 MB detected |
| Sampled SFX | Sound Blaster 1.x+ | Needs DMA; GUS SFX not implemented |
| SB MOD music | Sound Blaster 1.x+ | Software mixed through DMA |
| Stereo SFX | Sound Blaster Pro+ | LRRL panning |
| OPL3 Music | Sound Blaster 16, Pro 2 | 4-op FM, wider stereo |
| Both simultaneously | OPL + SB DAC on same card | Standard on all SB cards |

## Alternative Configurations

| Setup | Music | SFX | When to Use |
|-------|-------|-----|-------------|
| **RAD + SB SFX** | OPL FM | SB DAC | Recommended; force `MOD_BACKEND_SB` |
| **RAD only** | OPL FM | None | Ad Lib only (no SB), or XT with tight CPU budget |
| **GUS MOD music** | GF1 voices | None | High-quality MODs with low 286 CPU cost |
| **SB MOD only** | SB DAC | None | Sampled music without GUS |
| **SB MOD + SFX** | SB DAC | SB DAC | Single-card setup, all sampled |
