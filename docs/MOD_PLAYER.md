# MOD Music Player

## Overview

ProTracker MOD file player for in-game music, ported from SarPlayer (1996 x86
assembly) to C. It supports two native DOS output backends:

- **Gravis Ultrasound**: samples live in GF1 DRAM and MOD channels use hardware
    voices, avoiding software mixing.
- **Sound Blaster**: MOD and SFX channels are mixed in software into a
    double-buffered DMA stream.

Both backends keep their interrupt handlers short. Hardware IRQs only publish
pending work; the game loop consumes it with `retro_mod_service()` outside VGA,
keyboard, and timer interrupt contexts.

## Features

- **4/6/8 channel MOD** files (M.K., 4CHN, 6CHN, 8CHN, FLT4, FLT8)
- **Native Gravis Ultrasound playback** — one GF1 voice per MOD channel
- **GUS-first automatic selection** with transparent Sound Blaster fallback
- **GF1 hardware mixing at 44.1 kHz** with 14 active voices
- **DMA-assisted sample upload** to as much as 1 MB of detected GF1 DRAM
- **Sound Blaster** 1.x, 2.0, Pro, 16 — auto-detect base/IRQ/DMA
- **Software mixing** with optional linear interpolation
- **DMA double-buffering** — auto-init mode, seamless playback
- **Full ProTracker effects**: portamento, vibrato, tremolo, volume slide, arpeggio, sample offset, pattern break, position jump, set speed/BPM, extended E-commands
- **Amiga-style stereo** panning (LRRL) on SB Pro+
- **Song sync API** — query position/row/pattern for game synchronization
- **Short SB ISR** — acknowledgement and refill publication only
- **Foreground mixing** — predictable service points outside VBlank work
- **Overrun diagnostics** — missed refill deadlines are counted

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/mod_player.h` | Public API header |
| `engine/src/audio/mod_player.c` | Shared loader/tracker, GF1 integration, SB mixer |
| `engine/asm/audio/mod_tracker.asm` | Shared 286 continuous-effect channel loop |
| `engine/asm/audio/mod_mixer.asm` | SB all-channel PCM mixer and stereo conversion |
| `engine/include/retro/gus.h` | Low-level GF1 API |
| `engine/src/audio/gus.c` | GF1 reset, DRAM, voices, routing, and timer IRQ |
| `engine/asm/audio/gus_update.asm` | Batched GF1 note-start, pitch, and volume updates |

## Quick Start

```c
#include <retro/mod_player.h>

mod_config_t config = {0};
mod_error_t err;

/* Try native GUS first, then fall back to Sound Blaster. */
config.backend = MOD_BACKEND_AUTO;
config.master_volume = 64;
err = retro_mod_init(&config);
if (err != MOD_OK) {
    printf("No supported sound card found!\n");
    return 1;
}

/* Load and play */
retro_mod_load("MUSIC.MOD");
retro_mod_play();

/* Game loop — service each completed DMA half before its 20 ms deadline. */
while (game_running) {
    /* Optional: sync game events to music position */
    if (retro_mod_get_position() == 4 && retro_mod_get_row() == 0) {
        trigger_boss_entrance();
    }

    /* ... game logic ... */
    retro_mod_service();       /* Refill SB DMA or consume GF1 ticks */
                               /* before a long hidden-page render */
    /* ... rendering and presentation ... */
    retro_mod_service();       /* After retrace-critical work */
}

/* Cleanup */
retro_mod_stop();
retro_mod_unload();
retro_mod_shutdown();
```

## Native Sound Blaster Demo

Build the forced-SB listener and its generated fallback module:

```bash
./build.sh sbdemo
```

Mount `build/bin` as the DOS C drive, set `BLASTER` to match the card, and run:

```dos
SET BLASTER=A220 I7 D1 H5 T6
SBDEMO
```

The listener uses the same authored and generated MOD files as `GUSDEMO`.
It defaults to SB Pro/SB16 stereo and benchmarks the mixer to select a safe
rate. Use `-MONO` for a lower-cost path or `-Q XT|LOWEST|LOW|MED|HIGH|BEST`
to request a specific quality. `-AUTO -QUIET` performs a bounded playback
check and fails when tracker advancement stalls or a DMA refill overruns.

## Native GUS Demo

Build the forced-GF1 player and its generated fallback module:

```bash
./build.sh gusdemo
```

Mount `build/bin` as the DOS C drive, configure a classic GUS, and set the
matching environment variable before running it:

```dos
SET ULTRASND=240,3,3,5,5
GUSDEMO
```

The demo first tries `ASSETS\STARDSTM.MOD`, then uses the generated
`ASSETS\MODTEST.MOD` when that authored song is absent. Pass another MOD path
to play it instead. `GUSDEMO -AUTO` exits after 24 tracker row changes and
returns a failing DOS errorlevel if playback does not advance or the GF1 timer
queue overruns. Add `-QUIET` when measuring low-cycle performance; it suppresses
periodic meters and all console output between timer start and final results.

## Configuration

```c
mod_config_t config = {0};

config.backend = MOD_BACKEND_AUTO;
config.sb_base = 0x220;       /* 0 = auto-detect */
config.sb_irq = 5;            /* 0 = default (5) */
config.sb_dma = 1;            /* 0 = default (1) */
config.mix_freq = 22050;      /* SB only: 11025-44100, 0 = benchmark */
config.stereo = 1;            /* SB only: 1 = stereo on SB Pro+ */
config.interpolation = 1;     /* SB only: linear interpolation */
config.master_volume = 64;    /* 0-64 */
retro_mod_init(&config);
```

Backend choices are:

| Value | Behavior |
|-------|----------|
| `MOD_BACKEND_AUTO` | Parse `ULTRASND` and probe GUS; fall back to SB |
| `MOD_BACKEND_GUS` | Require a native GF1; fail if it is unavailable |
| `MOD_BACKEND_SB` | Require Sound Blaster and retain MOD/SFX mixing |

Use `retro_mod_get_backend()` after initialization to discover the selected
backend. `retro_mod_init(NULL)` also uses `MOD_BACKEND_AUTO`.

## API Reference

### Lifecycle

| Function | Description |
|----------|-------------|
| `retro_mod_init(config)` | Select and initialize GUS or SB output |
| `retro_mod_shutdown()` | Restore hardware and free all resources |
| `retro_mod_load(filename)` | Load MOD data; upload samples to GF1 when selected |
| `retro_mod_unload()` | Free song data and sample memory |

### Playback Control

| Function | Description |
|----------|-------------|
| `retro_mod_play()` | Start the selected backend and its IRQ source |
| `retro_mod_play_sfx_only()` | Start SB SFX output; unsupported on GUS |
| `retro_mod_stop()` | Stop voices/DMA and restore the playback IRQ |
| `retro_mod_is_playing()` | Returns 1 if playing |
| `retro_mod_get_backend()` | Return the active GUS or SB backend |
| `retro_mod_service()` | Consume pending GF1 ticks or refill an SB DMA half |
| `retro_mod_get_refill_overruns()` | Count GF1 tick queue or SB refill overruns |
| `retro_mod_set_volume(vol)` | Set master volume (0-64) |
| `retro_mod_set_position(pos)` | Jump to order position |

### Song Synchronization

| Function | Description |
|----------|-------------|
| `retro_mod_get_position()` | Current order position (0-127) |
| `retro_mod_get_row()` | Current pattern row (0-63) |
| `retro_mod_get_pattern()` | Current pattern number |
| `retro_mod_get_song_info(info)` | Song name, channels, length, orders |
| `retro_mod_get_channel_info(ch, info)` | Channel volume, period, instrument |

## Architecture

```
Game foreground              Sound Blaster IRQ       GF1 timer IRQ
---------------              -----------------       -------------
retro_mod_play()             acknowledge DMA         acknowledge timer
                             publish free half        publish tracker tick
while (game_running) {
    game logic
    retro_mod_service()
        SB: claim half, advance tracker, mix PCM
        GUS: claim ticks, advance tracker, update voices
    hidden-page rendering
    VBlank presentation
    retro_mod_service()
}
retro_mod_stop()
```

Start playback only after blocking prompts, asset loading, and graphics setup
are complete, immediately before a loop that calls `retro_mod_service()`
regularly. A title-screen `getch()` or a long load after `retro_mod_play()` can
overflow either the SB refill publication or the GF1 tick queue.

### Sound Blaster Mixing Pipeline

1. **DMA auto-init** splits buffer into two halves (ping-pong)
2. SB fires IRQ when each half completes playback
3. ISR records which half is now safe to write and returns
4. `retro_mod_service()` processes as many tracker ticks as that half spans:
   - On tick 0: read pattern row, apply first-tick effects
    - Every tick: the shared 286 ASM loop applies continuous effects and
      derives channel frequency and the SB fixed-point mixer step
5. Software mixer fills the completed buffer half with interrupts enabled:
    - One all-channel ASM call owns both the channel loop and sample loop
    - For each active channel: step through sample at calculated frequency
   - 8.8 fixed-point sample position (integer + fractional parts)
   - Optional linear interpolation between adjacent samples
   - Volume scaling (channel volume × master volume)
   - Additive mixing with saturation clamping
   - Convert signed to unsigned for SB DAC

Each SB DMA half contains 20 ms of output.

### Gravis Ultrasound Pipeline

1. `retro_mod_init()` parses `ULTRASND`, resets the GF1, programs routing,
    detects onboard DRAM in 256 KB banks, and selects 14 active voices.
2. `retro_mod_load()` uploads each instrument to 32-byte-aligned GF1 DRAM via
    synchronous ISA DMA on 8-bit channels 1 or 3. Transfers are split at ISA
    64 KB physical boundaries, and PIO remains the fallback. Samples never
    cross a 256 KB GF1 bank boundary.
3. MOD channels 0-7 map directly to GF1 voices 0-7. The GF1 handles sample
    stepping, loops, volume, panning, and final mixing at 44.1 kHz.
4. GF1 timer 2 generates tracker-rate IRQs. Its ISR only acknowledges hardware
    and publishes pending ticks.
5. `retro_mod_service()` consumes those ticks and runs the same shared 286 ASM
    continuous-effect loop used by Sound Blaster.
6. Simultaneous new notes are validated, pre-encoded, and emitted by one 286 ASM
    batch. Each voice retains its own interrupt critical section so timer IRQs
    can run between voices. Changed pitch and volume use a second compact ASM
    batch.

There is no runtime PCM mixing or DMA stream on this backend. DMA is used only
while loading samples, before playback starts. The loader also batches pattern
and sample reads to reduce DOS file-I/O overhead on slow CPUs.

### Memory Usage

| Component | Size | Notes |
|-----------|------|-------|
| Player state | ~2.5 KB | Song struct + channels |
| SB DMA buffer | ~1.8 KB | 22050/50 × 2 (double) |
| Pattern data | ~5 KB per pattern | num_channels × 5 × 64 rows |
| Sample data | Varies | Far heap on SB; far heap plus GF1 DRAM during GUS load |

The native GUS driver detects up to 1 MB of onboard RAM. A MOD load fails when
its aligned sample set does not fit. GUS SFX is not implemented; use
`MOD_BACKEND_SB` whenever the game needs `retro_sfx_*()`.

## Supported Effects

| Effect | Name | Tick 0 | Continuous |
|--------|------|--------|------------|
| 0 | Arpeggio | — | — |
| 1 | Portamento Up | — | ✓ |
| 2 | Portamento Down | — | ✓ |
| 3 | Tone Portamento | Setup | ✓ |
| 4 | Vibrato | Setup | ✓ |
| 5 | Tone Porta + Vol Slide | Setup | ✓ |
| 6 | Vibrato + Vol Slide | Setup | ✓ |
| 7 | Tremolo | Setup | ✓ |
| 9 | Sample Offset | ✓ | — |
| A | Volume Slide | — | ✓ |
| B | Position Jump | ✓ | — |
| C | Set Volume | ✓ | — |
| D | Pattern Break | ✓ | — |
| E1 | Fine Porta Up | ✓ | — |
| E2 | Fine Porta Down | ✓ | — |
| E9 | Retrigger Note | ✓ | ✓ |
| EA | Fine Vol Slide Up | ✓ | — |
| EB | Fine Vol Slide Down | ✓ | — |
| EE | Pattern Delay | ✓ | — |
| F | Set Speed/Tempo | ✓ | — |

## Integration with Game Engine

The MOD player is designed to work alongside the game engine's other interrupt-driven system (keyboard INT 9h). Both can coexist since they use different IRQ lines.

```c
#include <retro/modex.h>
#include <retro/keyboard.h>
#include <retro/mod_player.h>

mod_config_t mod_config = {0};
retro_modex_init(MODEX_HEIGHT_200, NULL);
retro_keyboard_init();

mod_config.backend = MOD_BACKEND_AUTO;
mod_config.master_volume = 64;
retro_mod_init(&mod_config);
retro_mod_load("LEVEL1.MOD");
/* Finish blocking prompts and asset loading before starting DMA. */
retro_mod_play();

/* Game loop */
while (running) {
    retro_keyboard_update();
    /* ... game logic ... */
    retro_mod_service();
    /* ... hidden-page rendering ... */
    retro_vga_wait_vsync();
    /* ... presentation-critical work ... */
    retro_mod_service();
}

if (retro_mod_get_refill_overruns() != 0) {
    /* Service more often; on SB, lowering the mix rate can also help. */
}

retro_mod_stop();
retro_mod_unload();
retro_mod_shutdown();
retro_keyboard_shutdown();
retro_modex_shutdown();
```

## Validation

Build the dedicated audio harness. This generates a deterministic four-channel
MOD with known notes and a looping waveform, then links `MODTEST.EXE`:

```bash
./build.sh modtest
```

Run the strict host-side GF1 core checks and the shared MOD loader/tracker
checks:

```bash
./test.sh gus
./test.sh mod
```

These validate `ULTRASND` parsing, GF1 address/rate/volume math, DRAM allocation,
the generated file's header, instruments, patterns, samples, reload/error
paths, and deferred work publication. They do not emulate either sound card.

### DOSBox-X GUS Setup

Use a cold classic GF1 configuration so the driver must perform its own reset
and initialization:

```ini
[gus]
gus=true
gustype=classic
gusbase=240
gusirq=5
gusdma=3
gusmemsize=1024
startup initialized=false
```

Mount `build/bin` as the DOS C drive, then set the standard five-field GUS
environment before running the listener. The base address is hexadecimal; the
remaining fields are decimal DMA1, DMA2, IRQ1, and IRQ2 values.

```dos
SET ULTRASND=240,3,3,5,5
MODTEST -GUS -AUTO
MODTEST -AUTO
GUSDEMO -AUTO -QUIET
```

`-GUS` requires native GF1 playback. With no backend flag, `-AUTO` tests GUS
first and falls back to Sound Blaster if `ULTRASND` is absent, invalid, or the
GF1 probe fails. The bounded GUS run checks timer IRQ delivery, tracker row
advancement, known-note voice state, and a zero overrun count. The quiet GUS
demo additionally reports peak pending ticks and BIOS-clock duration without
console rendering perturbing the measurement.

Do not launch this test with DOSBox-X's command-line `-silent` option. DOSBox-X
intentionally skips GUS device creation in that mode even when `gus=true`; use
`-nogui -nomenu -exit` for an automated run instead.

For DOS hardware validation, run the bounded automatic mode in DOSBox-X:

```dos
MODTEST -SB -AUTO
```

On SB Pro or SB16, also run the stereo path explicitly:

```dos
MODTEST -SB -AUTO -STEREO
```

The Sound Blaster run returns errorlevel 0 only when all of its checks pass:

- Sound Blaster DSP reset and DMA startup
- DMA-half IRQ delivery and foreground servicing
- MOD tracker row advancement and known-note channel state
- PCM SFX allocation, mixing, and one-shot completion
- Deterministic one-shot duration of about ten 20 ms DMA refills, including
    center-panned stereo playback
- Four-channel SFX allocation, priority rejection/stealing, and stop-all
- SFX-only DMA playback
- Clean MOD-to-SFX-only DMA stop and restart
- Zero unexpected refill overruns
- Positive overrun detection during deliberate service starvation

Automated checks cannot establish subjective sound quality. Run each backend in
interactive mode and listen for a stable repeating chord progression:

```dos
MODTEST -GUS
MODTEST -SB
```

Interactive mode also accepts a MOD filename. The authored modules currently
available under the DOSBox `ASSETS` directory can be played with:

```dos
MODTEST ASSETS\STARDSTM.MOD -MONO -Q LOW
MODTEST ASSETS\ZALT1.MOD -MONO -Q LOW
MODTEST ASSETS\STARDSTM.MOD -GUS
MODTEST ASSETS\ZALT1.MOD -GUS
```

Mono at 11.025 kHz is the recommended starting point for a 286/25 MHz. It uses
one output mix pass and stays below the 16 kHz interpolation threshold. If the
session ends with zero refill overruns, try stereo or raise the quality one step
at a time. Custom files are intentionally rejected with `-AUTO`, because its
known-note assertions require the generated `MODTEST.MOD` fixture.

Press `1`, `2`, and `3` for the same decaying PCM cue on the left, center, and
right. Listen for correct pitch, clean decay, stereo placement, and no clicks,
distortion, dropouts, or tempo wobble. Press Escape to exit; `RESULT: PASS` and
`Timing overruns: 0` confirm the listening session met its deadlines. These SFX
keys and `MODTEST -SFX` are Sound Blaster-only. In GUS mode, listen for correct
notes, loops, panning, effects, and steady tempo; `-Q`, `-MONO`, and `-STEREO`
only affect the SB mixer.

## Future Enhancements

- **16-bit GUS DMA upload**: Extend the DMA path to channels 5-7
- **GUS SFX voices**: Add a hardware-voice implementation of `retro_sfx_*()`
- **Arpeggio effect**: Currently unimplemented (effect 0)
- **Finetune**: Per-instrument pitch adjustment
- **S3M/XM support**: Extended module formats

### 80286 Delta-LUT Interpolation Hypothesis

For Sound Blaster channels with `add_int == 0`, replace the exact recurrence
initializer's multiplies with a 64-phase delta lookup table. The hypothesis is
that moving interpolation can approach the cost of stationary recurrence by
moving delta scaling to a 16 KB table while retaining the existing fused final
channel and 16-bit accumulator paths.

The proposed table has 64 phase blocks of 256 bytes:

```text
phase = fraction >> 2
quantized_fraction = fraction & 0xFC
LUT[phase][delta_low] = floor(delta_low * phase / 64)
```

Subtract the signed endpoints after biasing both by `0x80`. This produces the
low byte of the delta and a borrow `b`, preserving the full signed range through
`delta = delta_low - 256*b`. The correction for the quantized phase is then:

```text
correction = LUT[phase][delta_low]
                         - (b ? quantized_fraction : 0)
```

This is exact for the selected 64-level phase. Compared with full 8-bit linear
interpolation, phase truncation can change the raw sample by at most three
levels. A 16-phase, 4 KB table is also possible, but its error can approach 15
levels and is unlikely to be an acceptable default.

Implementation constraints for a future prototype:

- Keep `SI` as the full 16-bit source cursor and `DL`/`DH` as fractional state;
    do not reduce the sample position to the 8-bit `AH` register.
- The 80286 has no `FS` register. Prefer a `CS:`-resident LUT after verifying
    the linked code segment remains below 64 KB, or preload another standard
    segment outside the hot loop.
- Preserve `BX` for the existing `SS:XLAT` volume table. A specialized path may
    use `BP` as the LUT index only after saving the stack-frame pointer.
- Preserve the 9-bit signed delta correction, sample-end guard, loop wrapping,
    output tail, clipping, and playback-position updates.
- Start with at most four-sample unrolling and retain it only if PIT timing
    improves. Replacing `LOOP` with `SUB`/`JG` is not inherently faster on a 286.
- Keep the exact multiply path as the fallback for `add_int != 0` and as the
    output-quality reference.

Development measurements motivating the experiment used four mono channels and
256 output frames under fixed 286 emulation. Nearest mixing took about 3,190 PIT
ticks, stationary recurrence about 3,700 ticks (115-116%), and moving exact
recurrence about 5,400-5,500 ticks (169-172%). A safety-dispatch-heavy four-way
unroll regressed to about 5,690 ticks (178%), indicating that source-interval
setup is a more important target than loop control alone.

Accept the LUT path only if the DOS byte/state oracle still passes, its output
differs from exact interpolation by no more than three raw sample levels, and
the fixed-286 four-channel benchmark reaches roughly 125% of nearest-neighbor
cost or better without regressing stereo or non-interpolated playback.
