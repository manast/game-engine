# Mode X Parallax Technical Demo

`parallax.exe` combines sparse cloud tiles and seven independently moving cloud
sprites with a hardware-scrolled playfield at 2 pixels and four
software-scrolled bands averaging 4, 6, 8, and 10 pixels per camera step. A
fixed 16-pixel HUD shows lives, time, powerups, and distance-based points.

## Build and Run

```bash
./build.sh parallax
```

The DOS executable is written to `build/bin/parallax.exe`.

For a deterministic emulator smoke test, `parallax.exe -auto` runs right, jumps,
reverses left, jumps again, and exits normally after 240 frames.
`parallax.exe -auto-wrap` runs 840 frames and crosses the 336-pixel mirrored
buffer boundary multiple times in both directions.

Controls:

- Left/Right or A/D: run
- Space, W, or Up: jump
- Esc: exit

## Display Architecture

VGA Line Compare splits the display at logical row 136:

- Rows 0-135: dual-page mirrored tilemap using CRTC Start Address and Pel Pan
- Rows 136-183: four parallax bands restarting at VRAM offset 0
- Rows 184-199: fixed two-row HUD in the same unpaged lower split

The upper region is rendered completely on the hidden page before its CRTC
start address is presented. The lower region cannot alternate with the upper
page because Line Compare restarts display addressing at zero. Its four bands
remain in a fixed shared buffer and are updated immediately after each flip
while the beam is in vertical retrace. The HUD is also fixed and is redrawn
only when a displayed value changes.

The upper playfield camera is capped at 2 pixels per frame. Its sky is a static
80-pixel ordered-dither gradient with two sparse 32x16 cloud motifs stamped
into selected map tiles. It terminates in a seamless 128x48 mountain sheet with
slope-aware highlights, shadow stipple, and sparse rock striations. These
effects are generated once as tiles and add no per-frame sprite work or
per-scanline copper work. Seven live cloud sprites use independent fixed-point
rates to add motion at depths separate from the baked hardware layer.

Mountains and baked clouds exist only on the distant 2-pixel hardware layer.
The four lower bands are foreground layers in depth order: an 8-line meadow
embankment at 4 pixels, 8 lines of rolling vegetation at 6, 16 lines of trees
at 8, and 16 lines of close grass at 10 on average. The runner and floor remain
together on the hardware layer;
placing them between split bands would require moving gameplay into the
software-scrolled split buffer.

Both regions share the 168-byte CRTC stride. The lower region therefore stores
each 320-pixel band scanline in the first 80 address bytes and leaves bytes
80-167 unused.

## VRAM Layout

| Address | Owner |
| --- | --- |
| `0x0000-0x1F7F` | Four parallax bands, 48 rows at 168-byte stride |
| `0x1F80-0x29FF` | Fixed 16-row HUD, two BIOS 8x8 text lines |
| `0x2A00-0x887F` | Upper playfield page A, 144 rows at 168-byte stride |
| `0x8880-0xE6FF` | Upper playfield page B, 144 rows at 168-byte stride |
| `0xE700-0xF17F` | 42 packed 16x16 tiles, including four baked-cloud variants |
| `0xF180-0xF67F` | Four cached runner frames, including precise left-facing frames |
| `0xF680-0xF71F` | Two per-page runner background slots |
| `0xF720-0xFF9F` | Packed per-page background slots for seven live clouds |

The pageflip context uses logical page bases `0x0000` and `0x5E80`, then adds
the tilemap's 64-row VRAM offset (`0x2A00`) when calculating display and draw
addresses. The CRTC X coordinate is wrapped to the 336-pixel mirrored buffer;
passing unwrapped world X to the generic pageflip helper would leave the tile
and sprite address spaces after the first buffer boundary.

## Cloud Sprite Path

Five cloud profiles range from 12x16 to 64x16 and use one to five 16x16 parts.
Each profile has four pre-shifted phases converted once to the RAM batch
renderer's plane-major format. This turns every subpixel phase into aligned VGA
writes. All new backgrounds for a cloud are captured before any of its parts
are drawn, so adjacent pieces cannot capture one another.

For the complete 64-pixel profile, `modex_restore_bg_80x16()` and
`modex_save_bg_80x16()` move its five-part canvas with unrolled Write Mode 1
copies. Smaller, clipped, or wrapped spans use descriptor batches. The restore
and save operations remain separate so fresh tiles can be streamed between
stale-background restoration and new-background capture. Drawing uses
`modex_batch_draw_color0_ram_clipped()`, which selects each destination plane
once for all visible parts and uses its unrolled aligned 16-row path.

Each page has independent cloud addresses, drawn flags, and scratch spans.
Stale sprites are restored before tile streaming, then new backgrounds are
saved from the refreshed hidden page. A partially visible left-edge piece is
remapped into the horizontal slack tile instead of disappearing at its 16-pixel
part boundary. The RAM phase cache also frees about 6.4 KB of VRAM previously
used for shifted cloud sprites.

## Measured Optimization

PIT timings from the deterministic 240-frame DOSBox-X workload:

| Path | Cloud maximum | Approximate time |
| --- | ---: | ---: |
| Precise masked pieces | 16,226 ticks | 13.60 ms |
| Four aligned VRAM phases | 6,170 ticks | 5.17 ms |
| RAM batch + 80x16 background span | 5,820 ticks | 4.88 ms |

The optimized single-page path was about 64.1% faster than the precise
implementation and 5.7% faster than aligned VRAM pieces. Its maximum
VBlank-to-upper-cloud completion was 12,352 ticks (10.35 ms) on tile-stream
frames and 8,916 ticks (7.47 ms) on non-stream frames. Page flipping now
protects presentation from incomplete upper frames, while the same ASM hot
paths keep the renderer likely to complete within one refresh.

## Parallax Hot Path

The demo configures four `retro_modex_band_def_t` entries with 8/8/16/16-pixel
heights, eight-tile repeating strips, and 4/6/8/10-pixel average rates. The reusable
`retro_modex_band_scroller_prepare()` and
`retro_modex_band_scroller_apply()` calls convert those rates into alternating
1/1/2/2 and 1/2/2/3 Mode X address-byte shifts. Those phases equal 4/4/8/8 and
4/8/8/12 screen pixels because one address selects one pixel from each VGA
plane. See [MODEX_BAND_SCROLLER.md](MODEX_BAND_SCROLLER.md) for configuration,
multirow strips, and lifecycle details.

The shift copies:

$$
8(79 + 79) + 16(78 + 78) + 8(1 + 1) + 16(2 + 2) = 3{,}840
$$

address bytes in phase A. Phase B likewise copies
$8(79 + 78) + 16(78 + 77) + 8(1 + 2) + 16(2 + 3) = 3{,}840$ address bytes. The first
term shifts existing pixels and the second streams exposed columns from packed
VRAM tiles. Each read/write pair moves all four planes through the VGA latches,
so both phases have equal work. `retro_modex_band_scroller_apply()` performs one
generic descriptor batch for all shifts and one for all exposed edges, retaining
only two Write Mode setup/teardown pairs regardless of configured band count.

Left shifts copy forward. Right shifts copy backward with `std` so overlapping
source data is not overwritten before it is read. The routine always restores
the direction flag and VGA Write Mode 0 before returning.

## Frame Order

1. Poll input and update runner physics.
2. Advance the 2-pixel camera and independent cloud rates, then call
	`retro_modex_band_scroller_prepare()` for nonzero camera motion.
3. Select the hidden upper page and calculate its new sprite addresses.
4. Restore the runner, then clouds in reverse draw order on that hidden page.
5. Stream newly exposed tilemap columns to the hidden page.
6. Save backgrounds and draw all seven clouds with the plane-major ASM batch.
7. Save and draw the runner, then commit that page's tile state.
8. Queue the hidden page's wrapped CRTC start address and wait one VBlank for it
	to latch; set Pel Pan and swap page ownership.
9. During that same retrace, call `retro_modex_band_scroller_apply()` to shift
	and edge-stream the four fixed lower bands.
10. Redraw changed HUD values; the HUD lies outside band-scroller ownership.

`retro_vga_flip_to_page()` must queue the CRTC start before its VBlank wait.
Waiting once before programming and again for the latch consumes two refreshes,
halves motion cadence, and moves lower-band work out of its intended retrace.

The main tilemap remains the authoritative world-coordinate surface. The lower
bands move only when the camera moves, and reverse correctly when the runner
travels left.