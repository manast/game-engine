
# Retro Game Engine for MSDOS.

## Description

This is a modern game engine designed to create 2D retro-style games for the MSDOS
platform. It provides efficient rendering, input handling, and sound capabilities to bring classic gaming experiences for older hardware such as the Intel 286, 386 and 486 processors and VGA graphics.

## Features

- **2D Graphics Rendering**: 
  - sprite-based graphics with hardware acceleration for smooth animations and
  collision detection.
  - tiled based backgrounds for efficient memory usage.
  - hardware scrolling support.
  - palette manipulation for dynamic color effects.
  - copper support for enhanced 64 color per frame on 16 color modes.


## Toolchain

The engine is built using the Open Watcom C/C++ compiler, which is well-suited for
MSDOS development. The toolchain includes various utilities for building, debugging,
and optimizing games for the MSDOS platform.

Low level assembly routines written in Netwide Assembler (NASM) are used for performance-critical sections of the engine, ensuring that games run smoothly even on older hardware.

## Directory Layout

- `engine/include` – Public headers for engine subsystems (sprite cache, engine core, etc.).
- `engine/include/retro/sprite_sheet.h` – Sprite-sheet metadata helpers for grouping animation frames.
- `engine/src` – ANSI C implementations that wrap VGA access and coordinate caching.
- `engine/asm` – NASM sources for the cycle-critical routines (currently the masked blitter stub).
- `demos/sprite_demo` – Minimal DOS test harness that links against the engine library.
- `build/bin|lib|obj` – Generated artifacts created by `wmake`.
- `SPRITE-ENGINE.md` – Design notes that guide the sprite subsystem optimization plan.

## Building

We rely on the Open Watcom `wmake` toolchain. The top-level `makefile` orchestrates both the static library and the demo executables.

```bash
wmake           # builds the engine library and the sprite demo
wmake engine    # library only
wmake sprite_demo
wmake clean
```

Artifacts land in `build/lib` (e.g., `retro_sprite.lib`) and `build/bin` (e.g., `sprite_demo.exe`). Run the demos with DOSBox or real hardware:

```bash
dosbox build/bin/sprite_demo.exe
```

## Sprite Sheets

Modern retro projects still rely on batching multiple animation frames into sprite sheets so assets can be preprocessed and uploaded in chunks. The `retro/sprite_sheet.h` helpers provide a thin abstraction over contiguous planar data: describe the source sheet once, request descriptors for individual frames, then stage them through the cache with `retro_sprite_cache_stage_sheet_frame()`. The `sprite_demo` test now shows two frames from the same sheet rendered side-by-side, which doubles as a template for plugging real production art into the pipeline.

### How to setup the development environment

#### MacOS M1/M2

1. Install Homebrew if you haven't already:
   ```bash
   /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
   ```

2. Install Open Watcom:
   ```bash
    brew install open-watcom
    ```

3. Install Netwide Assembler (NASM):
   ```bash
    brew install nasm
    ```

4. Build the engine using wmake from Open Watcom:
   ```bash
   wmake
   ```

5. Run any of the demo programs (starting with the sprite demo) under DOSBox:
   ```bash
   dosbox build/bin/sprite_demo.exe
   ```
