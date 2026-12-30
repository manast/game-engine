# RAD Music Player

## Overview

Reality Adlib Tracker (RAD) music player for OPL2/OPL3 FM synthesis. Plays .RAD v1.0 and v2.1 files through the Ad Lib / Sound Blaster FM chip. Fully interrupt-driven — once `retro_rad_play()` is called, music plays in the background with near-zero CPU cost.

### Why RAD?

- **Tiny file sizes**: RAD files are typically 2-10 KB (vs 50-500 KB for MOD)
- **Zero mixing CPU cost**: OPL hardware generates audio — no software mixing
- **XT compatible**: Runs on 4.77 MHz 8088 with cycles to spare
- **Rich FM sound**: 9 melodic channels, instrument riffs, portamento, vibrato
- **OPL3 support**: 4-operator instruments, stereo panning on compatible hardware

## Features

- **RAD v1.0 and v2.1** format support
- **OPL2** (Ad Lib, SB 1.x) and **OPL3** (SB16, SB Pro 2) hardware
- **9-channel** melodic FM synthesis
- **Instrument riffs**: Per-instrument mini-sequences that modify operator params
- **Channel riffs**: Pattern-level riff references with transposition
- **Full effects**: Portamento up/down, tone slide, volume slide, speed change, pattern jump
- **PIT timer ISR**: Interrupt-driven at song BPM rate (~50 Hz typical)
- **Shadow registers**: Skips I/O when OPL register already has the desired value
- **Inline ASM I/O**: `#pragma aux` eliminates all function-call overhead for OPL writes

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/rad_player.h` | Public API header |
| `engine/src/audio/rad_player.c` | Player implementation (~1640 lines) |
| `engine/src/audio/opl.c` | OPL2/OPL3 hardware driver (init/detect) |
| `engine/include/retro/opl.h` | OPL driver API |
| `demos/rad_demo/src/main.c` | Command-line demo player |

## Quick Start

```c
#include <retro/rad_player.h>

/* Initialize (auto-detect OPL port) */
int err = retro_rad_init(0);
if (err != RAD_OK) {
    printf("No OPL hardware found!\n");
    return 1;
}

/* Load RAD file */
err = retro_rad_load("MUSIC.RAD");
if (err != RAD_OK) {
    printf("Failed to load: error %d\n", err);
    retro_rad_shutdown();
    return 1;
}

/* Start playback */
retro_rad_play();

/* Game loop — music plays automatically */
while (game_running) {
    /* ... game logic, rendering ... */
}

/* Cleanup */
retro_rad_stop();
retro_rad_unload();
retro_rad_shutdown();
```

## API Reference

### Lifecycle

| Function | Description |
|----------|-------------|
| `retro_rad_init(port)` | Initialize OPL hardware. 0 = auto-detect (0x388). |
| `retro_rad_shutdown()` | Shutdown OPL, free resources. |

### Loading

| Function | Description |
|----------|-------------|
| `retro_rad_load(filename)` | Load RAD file from disk. |
| `retro_rad_load_mem(data, size)` | Load RAD from memory buffer. |
| `retro_rad_unload()` | Free loaded song data. |

### Playback Control

| Function | Description |
|----------|-------------|
| `retro_rad_play()` | Start playback (hooks PIT timer ISR). |
| `retro_rad_stop()` | Stop playback (restores BIOS timer). |
| `retro_rad_set_paused(p)` | Pause (1) or resume (0) playback. |
| `retro_rad_set_looping(l)` | Enable (1) or disable (0) looping. |
| `retro_rad_set_position(order, line)` | Jump to specific position. |
| `retro_rad_tick()` | Manual tick (for non-ISR usage). |

### Queries

| Function | Returns |
|----------|---------|
| `retro_rad_is_playing()` | 1 if playing |
| `retro_rad_is_paused()` | 1 if paused |
| `retro_rad_is_loaded()` | 1 if song loaded |
| `retro_rad_get_opl_type()` | `OPL_TYPE_OPL2` or `OPL_TYPE_OPL3` |
| `retro_rad_get_description()` | Song description string (or NULL) |
| `retro_rad_get_speed()` | Current speed value |
| `retro_rad_get_order()` | Current order position |
| `retro_rad_get_order_count()` | Total orders in song |
| `retro_rad_get_line()` | Current line (0-63) |
| `retro_rad_get_pattern()` | Current pattern number |
| `retro_rad_get_hertz()` | Playback rate in Hz |

### Volume

| Function | Description |
|----------|-------------|
| `retro_rad_set_volume(vol)` | Set master volume (0-64). |
| `retro_rad_get_volume()` | Get current master volume. |

### Error Codes

| Code | Name | Meaning |
|------|------|---------|
| 0 | `RAD_OK` | Success |
| 1 | `RAD_ERR_NO_OPL` | No OPL hardware detected |
| 2 | `RAD_ERR_FILE_NOT_FOUND` | File not found |
| 3 | `RAD_ERR_BAD_FORMAT` | Not a RAD file |
| 4 | `RAD_ERR_BAD_VERSION` | Unsupported RAD version |
| 5 | `RAD_ERR_BAD_DATA` | Corrupt data |
| 6 | `RAD_ERR_NO_MEMORY` | Allocation failed |
| 7 | `RAD_ERR_ALREADY_INIT` | Already initialized |
| 8 | `RAD_ERR_NOT_INIT` | Not initialized |
| 9 | `RAD_ERR_NOT_LOADED` | No song loaded |

## Architecture

```
retro_rad_play()
      │
      ▼
  Hook INT 08h ──► PIT Timer fires at BPM rate (~50 Hz)
      │                    │
      │             ┌──────▼──────────┐
      │             │ rad_timer_isr() │
      │             │                 │
      │             │  rad_update()   │
      │             │   ├─ tick riffs │
      │             │   ├─ play line  │
      │             │   ├─ continue FX│
      │             │   └─ OPL writes │ ◄── #pragma aux inline ASM
      │             │                 │
      │             │  chain to BIOS  │ ◄── Maintains system clock
      │             └─────────────────┘
      │
retro_rad_stop()
      │
      ▼
  Restore INT 08h, silence OPL
```

### Timer Management

The player reprograms PIT channel 0 to fire at the song's BPM-derived rate. A tick accumulator chains to the original BIOS INT 08h handler at the correct 18.2 Hz rate, so the system clock stays accurate.

### Shadow Registers

A 512-byte array (`g_opl3_regs[]`) mirrors the OPL register state. Every write checks the shadow first — if the register already holds the desired value, no I/O is performed. This is the single biggest optimization: most ticks only change 2-5 registers out of ~100.

### Inline ASM OPL Writes

OPL register writes use Watcom `#pragma aux` to emit OUT/IN instructions directly at every call site, with zero function-call overhead:

```
OUT reg → 3×IN (index delay 5µs) → OUT val → 15×IN (data delay 25µs)
```

This saves ~48 cycles per write compared to a C function call on 8088.

## Performance

### CPU Cost per Tick

| Scenario | OPL Writes | Time (8088 4.77 MHz) |
|----------|-----------|---------------------|
| Quiet tick (effects only) | 2-5 | ~200 µs |
| Normal note change | 8-15 | ~600 µs |
| Dense pattern (all channels) | 20-30 | ~1200 µs |
| Tick budget at 50 Hz | — | 20000 µs |

Even the worst case uses only ~6% of the tick budget on a 4.77 MHz XT.

### Optimizations Applied

1. **Shadow register caching** — skips I/O when register unchanged
2. **`#pragma aux` inline ASM** — zero-overhead OPL I/O (no CALL/RET)
3. **Inactive riff/effect skip** — skips dormant channels entirely
4. **Same-instrument skip** — avoids re-loading unchanged instruments
5. **`cmd == 0` early exit** — bypasses switch for notes without effects
6. **Integer-only math** — no floating point anywhere (no FP emulation linked)
7. **Multiply-shift division** — `RAD_DIV10`/`RAD_MOD10` replace 8086 DIV
8. **`-ot` compiler flag** — speed-optimized codegen for the player

## RAD File Format

### Header

```
Offset  Size  Description
0       16    Signature: "RAD by REALiTY!!"
16      1     Version (0x10 = v1.0, 0x21 = v2.1)
```

### Structure

- **Instruments** (up to 127): OPL operator parameters, algorithm, feedback, optional riff
- **Order list**: Sequence of pattern indices
- **Patterns**: Up to 100 patterns, each with 64 lines
- **Riffs**: Mini-patterns referenced by instruments and channels

### Supported Effects

| Effect | Name |
|--------|------|
| 1 | Portamento Up |
| 2 | Portamento Down |
| 3 | Tone Slide |
| 5 | Tone Slide + Volume Slide |
| A | Volume Slide |
| C | Set Volume |
| D | Jump to Line |
| F | Set Speed |
| I | Ignore (no effect) |
| M | Set Multiplier (iriff) |
| R | Channel Riff |
| T | Transpose Riff |
| U | Set Feedback (iriff) |
| V | Set Volume (iriff) |

## Demo Player

Build and run the demo:

```bash
./build.sh rad
```

Usage on DOS:

```
RADTEST [filename.rad]

    filename.rad   RAD file to play (default: ASSETS\Grid.rad)

Controls:
  ESC            Quit
  +/-            Volume up/down
    P              Pause/resume
    L              Toggle looping
    R              Restart from the beginning
```

## Integration with Game Engine

See [docs/AUDIO_SYSTEM.md](AUDIO_SYSTEM.md) for the recommended RAD music + MOD SFX architecture.

```c
#include <retro/modex.h>
#include <retro/keyboard.h>
#include <retro/rad_player.h>

retro_modex_init(MODEX_HEIGHT_200, NULL);
retro_keyboard_init();

retro_rad_init(0);
retro_rad_load("LEVEL1.RAD");
retro_rad_play();

while (running) {
    retro_keyboard_update();

    /* Sync game events to music */
    if (retro_rad_get_order() == 8 && retro_rad_get_line() == 0) {
        trigger_boss();
    }

    /* ... game logic, rendering ... */
}

retro_rad_stop();
retro_rad_unload();
retro_rad_shutdown();
retro_keyboard_shutdown();
retro_modex_shutdown();
```

## Hardware Compatibility

| Card | OPL Type | Channels | Status |
|------|----------|----------|--------|
| Ad Lib | OPL2 | 9 (2-op) | ✓ Fully supported |
| Sound Blaster 1.x | OPL2 | 9 (2-op) | ✓ Fully supported |
| Sound Blaster 2.0 | OPL2 | 9 (2-op) | ✓ Fully supported |
| Sound Blaster Pro | Dual OPL2 | 9 (2-op) | ✓ Supported as OPL2 |
| Sound Blaster Pro 2 | OPL3 | 9 (4-op) | ✓ Full OPL3 support |
| Sound Blaster 16 | OPL3 | 9 (4-op) | ✓ Full OPL3 support |
| DOSBox | OPL3 emulation | 9 (4-op) | ✓ Works perfectly |
| 86Box | OPL2/OPL3 emulation | 9 (2/4-op) | ✓ Works perfectly |
