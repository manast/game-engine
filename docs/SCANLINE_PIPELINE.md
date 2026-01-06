# Scanline-Oriented Render Pipeline (Future Work)

This note captures the idea we discussed about rendering the entire scene scanline-by-scanline so that we can "race the beam" instead of waiting for the full vertical blank interval. Once the initial sprite/tile renderer is stable, we can revisit this plan and decide how aggressive we want to get.

## Motivation

* **Use the whole frame time.** Standard approaches cram all drawing into the ~1.6 ms vertical blank window. By rendering just ahead of the raster, we effectively gain the entire 16 ms frame budget.
* **Avoid tearing deterministically.** If we never touch a scanline the CRTC has already scanned, we can update the visible buffer continuously without needing double buffering.
* **Better layering control.** Sorting work by scanline naturally unifies sprites, tile overlays, HUD elements, and any parallax layers into a single compositing order.

## High-Level Flow

1. Wait for the start of vertical retrace (as we already do) to ensure the beam is at the top of the frame.
2. Divide the screen into scanlines (or small bands). For each scanline, gather every primitive that overlaps it:
   * Hardware-scrolled background tiles
   * Parallax/overlay tile layers
   * Sprites (already preshifted to byte boundaries)
   * HUD widgets or text
3. Process scanlines from top to bottom:
   * Restore any backgrounds that need to be cleared on that scanline.
   * Composite the primitives that cover the scanline in front-to-back order.
   * Save backgrounds and emit sprite/tile pixels exactly for the rows being processed.
   * Once a scanline is complete, we know the hardware beam is still below us, so the data is safe.
4. Repeat until the entire visible frame is covered. When we reach the bottom we should still be comfortably ahead of the beam; if not, we can reduce per-scanline work or precompute more data.

## Required Building Blocks

* **Scanline bucketing.** Each sprite/tile must be able to tell us which scanlines it touches, so we can schedule it quickly without resorting to per-pixel tests during the frame.
* **Fast VRAM copies per row.** Our current planar helpers (`retro_vga_copy_rect_vram`, masked blitter, etc.) already operate row-by-row, which will map well to per-scanline processing.
* **Background management.** The VRAM scratch allocator we just prototyped will need to expose row-level helpers so we can save/restore only the rows we touch during the current scanline.
* **Global scheduling.** All draw layers (base tiles, parallax, sprites, HUD) must submit their work to the scanline scheduler; nothing can write directly to VRAM outside this pipeline or we risk the beam catching up.

## Expected Benefits

* Reclaims time outside vertical blank, giving us several extra milliseconds of headroom.
* Lets us add more visual layers (extra parallax, HUD, sprite density) without worrying about hitting the VBlank deadline.
* Provides a clean path for more advanced tricks (mid-frame palette changes, row-dependent effects, etc.) because we know exactly when each scanline is finalized.

## Next Steps (after current milestones)

1. Finish the sprite/tile renderer with proper masking + background restore (in progress).
2. Move the VRAM background allocator into the engine core so all renderable objects can use it.
3. Prototype a scanline scheduler that simply walks sprites per row while still using a single buffer; measure timing.
4. Once stable, expand the scheduler to include tile layers and HUD so the whole scene is raster-driven.

Keeping this document handy will let us revisit the idea once the base renderer is feature-complete.