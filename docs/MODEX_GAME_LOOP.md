# Mode X Game Loop

## One Engine, Several Frame Contracts

The engine does not impose one universal render loop. Pick the loop that owns
the game's VRAM layout and preserve its order:

| Renderer | Presentation rule | Reference |
|----------|-------------------|-----------|
| Standard page flip | Finish the built-in hidden page, then present it | `demos/starter_game/src/main.c` |
| Single-page scrolling | Apply scroll in VBlank, then update off-screen data and race the raster | `demos/modex_demo/src/test_tilemap.c` |
| Explicit page-aware rendering | Restore, stream, save, and draw one hidden page before presenting it | `demos/modex_demo/src/demo_1942.c` |
| Oriented RPG page flip | Stream one primary-axis edge into the hidden room page, redraw depth sprites, then present | `demos/modex_demo/src/topdown_depth.c` |
| Hybrid page and split | Present the hidden upper page, then update fixed lower bands in the same retrace | `demos/modex_demo/src/parallax_demo.c` |

VBlank is the synchronization point for display start, Pel Pan, and page
presentation. It is not a requirement that every sprite operation fit inside
the retrace interval.

## Common Update Phase

All architectures begin with non-blocking input and world simulation:

```c
retro_keyboard_update();

handle_input();
update_entities();
update_collision();
update_camera();
update_animation();
```

After gameplay is final for the frame, calculate visibility, screen positions,
VRAM addresses, clipping, and batch descriptors. Do not change actor positions
halfway through rendering a page.

## Standard Page Flip

`retro_modex_init()` configures two standard pages for 320x200 or 320x240.
Drawing primitives target the current hidden page; `retro_modex_flip()` waits
for VBlank, presents that page, and swaps draw/display ownership.

```c
while (running) {
    retro_keyboard_update();
    update_gameplay();

    retro_modex_clear(background_color);
    draw_background();
    draw_sprites();
    draw_overlay();

    retro_modex_flip();
}
```

Because the next draw page was displayed two frames earlier, clear it or redraw
every pixel that must not persist. This loop is the simplest starting point for
a static-screen game.

## Single-Page Scrolling

The horizontal stride-168 and vertical stride-256 tilemap demos can render into
one visible circular buffer. Their required core order is:

```c
while (running) {
    retro_keyboard_update();
    update_gameplay();
    update_camera();

    retro_modex_tilemap_set_scroll(&tilemap, camera_x, camera_y);
    prepare_sprite_actions();

    retro_vga_wait_vsync();
    retro_modex_tilemap_apply_scroll(&tilemap);
    retro_modex_tilemap_stream_tiles(&tilemap);

    restore_sprite_backgrounds();
    save_sprite_backgrounds();
    draw_sprites();

    commit_sprite_state();
    retro_modex_tilemap_commit_frame(&tilemap);
}
```

The order is deliberate:

1. `retro_modex_tilemap_set_scroll()` computes the new CRTC start and logical
   Pel Pan before the timing-critical section.
2. `retro_vga_wait_vsync()` enters vertical retrace.
3. `retro_modex_tilemap_apply_scroll()` changes display addressing while the
   screen is blanked.
4. `retro_modex_tilemap_stream_tiles()` writes the newly exposed circular-buffer
   edge after the scroll has moved it outside the visible window.
5. Background saves therefore capture fresh tile data.
6. All backgrounds are saved before any overlapping sprites are drawn.

The renderer must stay ahead of the raster. Process visible work top to bottom
when the owning demo relies on beam timing, and keep hot sprite paths batched.

## Explicit Page-Aware Rendering

A custom page-flipped scroller keeps independent tile trackers, sprite drawn
flags, old VRAM addresses, and background slots for both pages. On each frame,
render the page returned by `retro_pageflip_get_draw_page()`:

```c
while (running) {
    int render_page;

    retro_keyboard_update();
    update_gameplay();
    update_camera();

    render_page = retro_pageflip_get_draw_page(&pageflip);
    retro_modex_tilemap_set_scroll(&tilemap, scroll_x, scroll_y);
    build_sprite_batch(render_page);

    retro_sprite_batch_execute_restore(&batch);
    retro_modex_tilemap_stream_tiles_page(&tilemap,
                                           render_page,
                                           &pageflip);
    retro_sprite_batch_execute_save_draw(&batch);

    retro_modex_tilemap_commit_frame_page(&tilemap, render_page);
    retro_pageflip_flip(&pageflip, scroll_x, scroll_y);
}
```

The optimized demos may split the batch further and share one Write Mode 1
session with tile streaming:

```c
retro_sprite_batch_execute_restore_ram(&batch);
modex_set_write_mode_1();
retro_sprite_batch_execute_restore_no_mode(&batch);
retro_modex_tilemap_stream_tiles_page_no_mode(&tilemap,
                                               render_page,
                                               &pageflip);
retro_sprite_batch_execute_save_no_mode(&batch);
modex_restore_write_mode_0();
retro_sprite_batch_execute_save_ram(&batch);
retro_sprite_batch_execute_draw(&batch);
```

Use the split form only when you understand the mode preconditions. The
high-level invariant remains restore, stream, save all, draw all, present.

The generic `retro_render_pipeline_end_frame()` implements that invariant for
callback-driven page-flipped sprites. The production demos also use the lower
level page, tilemap, composite, and sprite-batch APIs directly when they need a
custom layout or fewer register transitions.

## Oriented RPG Page Flip

The top-down RPG chooses its VRAM topology per room:

- Horizontal rooms use two stacked stride-168 pages. Each page row contains a
   336-pixel primary X ring and an equal mirror.
- Vertical rooms use two side-by-side 320-352-pixel pages at stride 256. The
   room definition's computed VRAM plan chooses the narrowest fitting pages and
   reports the remaining tile/scratch budget. The 256 rows form a natural
   64 KB Y ring.

The hidden-page frame order is:

1. Compare the hidden page's coarse primary-axis tile with the camera.
2. If the delta is one tile, build the depth batch and restore old sprite
    backgrounds.
3. Stream exactly one incoming mirrored column or one incoming row.
4. Save all new backgrounds and draw all depth parts in retained order.
5. Present the completed page with the translated ring scroll.

A teleport larger than one tile invalidates that hidden page's sprite
backgrounds and rebuilds only its currently visible ring cells. This is a
recovery path, not normal scrolling. Ordinary primary-axis movement must never
move a VRAM rectangle or redraw the full viewport.

Horizontal and vertical rooms reuse the same 64 KB aperture. During a room
orientation change, present an immutable bridge containing the completed
playfield and HUD; materialize nonzero Pel Pan into its zero-pan snapshot. If
the displayed page has no safe bridge region, defer the transition. Build
destination Page A and the HUD while the bridge owns scanout, present Page A
with the new stride, split, and Pel Pan, then build hidden Page B. Only initial
startup blanks output and clears the aperture. Line Compare continues to
restart the 32-row HUD at address zero.

## Restore and Draw Order

For overlapping sprites, restore in reverse draw order and draw in forward
layer order. More importantly, save every new background before drawing any
sprite that could overlap it:

```text
restore top layer ... restore bottom layer
stream fresh tiles
save bottom layer ... save top layer
draw bottom layer ... draw top layer
```

Interleaving `save A, draw A, save B, draw B` lets B capture A's pixels. When
the sprites separate, those captured pixels return as trails.

## Hybrid Split-Screen Loop

The parallax demo page-flips only its upper playfield. Line Compare restarts
display addressing for fixed lower bands and the HUD. Its frame contract is:

1. Prepare lower-band cadence and edge descriptors before VBlank.
2. Restore upper-page sprites in reverse draw order.
3. Stream upper-page tiles.
4. Save all upper-page sprite backgrounds.
5. Draw all upper-page sprites in layer order.
6. Commit upper-page state.
7. Queue and present that page through `retro_pageflip_flip()`.
8. Immediately call `retro_modex_band_scroller_apply()` for the fixed lower
   region during the same retrace.

Never add the page column to the lower region. Line Compare resets its display
address to zero.

## Palette, Audio, and HUD Work

- Call `retro_palette_update()` during VBlank when palette effects are active.
- Keep fixed HUD updates inside the region and timing contract owned by the
  split-screen renderer.
- RAD and A2M advance through their timer handlers. For Sound Blaster MOD/SFX,
   call `retro_mod_service()` after presentation-critical work and again before
   a long hidden-page render. Check `retro_mod_get_refill_overruns()` while
   tuning the frame budget.
- Do not poll blocking BIOS input in a real-time frame loop.

## Frame Completion

Commit state only after its render work succeeds. For a page-aware renderer,
commit the page that was just drawn, not the page currently displayed. On
shutdown, stop audio and interrupt-driven input before restoring text mode.

## Diagnostics

When a frame flickers or tears, check these in order:

1. Was CRTC/Pel Pan or page presentation performed during VBlank?
2. Did a restore overwrite tiles that were streamed too early?
3. Were all backgrounds saved before any overlapping draw?
4. Is state independent for both pages?
5. Do page, cache, scratch, split, and HUD regions overlap?
6. Did a low-level routine leave the wrong VGA write mode or plane mask?
7. Did rendering miss the raster deadline even though isolated pixel output is
   correct?

Continue with [Mode X Scrolling](MODE_X_SCROLLING.md),
[Render Pipeline](RENDER_PIPELINE.md), and
[Scanline Pipeline](SCANLINE_PIPELINE.md).
