# Engine Architecture Overview

The codebase is partitioned into small, testable modules so we can iterate on VGA-era optimizations without rewriting the entire stack.

## Sprite Pipeline (Current Focus)

Our baseline target is mode 0x12 tweaked for 320x240 in 16 colors, which gives us 256 KiB of VRAM with enough slack for four-directional hardware scrolling. The design keeps that slack explicit so later Mode X (256-color) support can slot in without disrupting the cache.

1. **CPU-Side Assets** – Sprites are authored offline as planar data plus bit masks. A future converter will emit preshifted variants (0-7 pixel offsets) so runtime blits stay byte-aligned.
2. **RAM Cache** – `retro_sprite_cache.c` stages descriptors and metadata, enforcing a configurable entry count and VRAM budget.
3. **Sprite Sheets** – `retro_sprite_sheet.h/.c` translate contiguous planar data (multiple animation frames) into per-frame descriptors so the cache can stage dozens of variants without duplicating memory. The helpers intentionally mirror modern content pipelines where each character ships as one sheet with preshifted variants.
4. **VRAM Residency** – Handles are marked as uploaded once the DMA/CPU copy into VRAM completes. At that point the blitter references VRAM offsets directly. This is where background preloading (e.g., prepping enemy sprites) will live.
5. **Blitter** – `masked_blit.asm` now implements the two-pass AND/OR routine leveraging VGA write modes and latches as described in `SPRITE-ENGINE.md`, plus the VRAM-to-VRAM copy path for ultra-fast transfers (next on the list).
6. **Frame Orchestration** – `sprite_engine.c` keeps per-frame offsets/pitches so demos can select the active page and reserve slack for hardware scrolling.

`masked_blit.asm` now performs the AND/OR passes in NASM, accepting segmented destination addresses so we can target any 64 KiB page inside the 256 KiB VRAM window. Future iterations will add the VRAM-to-VRAM copy helper (write mode 1) and optional preshift batching once the asset toolchain is in place.

## Near-Term Tasks

- Fill in the NASM blitter with the optimized AND/OR pipeline plus optional VRAM-to-VRAM copies.
- Add a preprocessing tool (likely a host-side utility) that emits planar + mask blobs with preshifts.
- Expand the demo suite with background scrolling tests and VRAM residency stress cases.
- Provide automated regression tests that can run under emulation (e.g., DOSBox + scripts).
