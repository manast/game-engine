# Mode X Band Scroller

The band scroller manages one to four contiguous, horizontally scrolling Mode X
bands in a fixed VRAM region. Each band repeats a configurable tile strip and
has its own average speed. The scheduler supports 8-pixel height increments,
while descriptor-driven assembly keeps all shifts in one VGA Write Mode 1 batch
and all exposed-edge streams in a second batch.

The public API is in `engine/include/retro/modex_band_scroller.h`. The parallax
showcase in `demos/modex_demo/src/parallax_demo.c` is the reference integration.

## Constraints

| Setting | Supported value |
| --- | --- |
| Band count | 1 to 4 |
| Band height | Nonzero multiple of 8 pixels |
| Aggregate height | Up to 200 pixels |
| Visible width | 320 pixels / 80 Mode X address bytes |
| Average speed | 0 to 16 pixels per nonzero update |
| Source format | Packed 16x16 Mode X tiles, 4 bytes per row |
| Direction | `1` shifts pixels left, `-1` shifts pixels right |

The configured `screen_stride` must be at least 80 bytes. Bands are placed
contiguously from `base_offset`; each row uses its first 80 bytes for visible
pixels. The caller owns the remaining stride bytes and must reserve the complete
destination range in its VRAM layout.

The subsystem does not configure Mode X, Line Compare, page flipping, or the
tile cache. Those remain responsibilities of the owning renderer.

## Tile Strip Layout

A band strip is a row-major array of 8-bit tile IDs. Each tile row contains
`strip_columns` IDs. The required source-row count is:

$$
\left\lceil \frac{\text{height}}{16} \right\rceil
$$

For example, a 24-pixel-high band with four repeating columns needs eight IDs:

```c
static const uint8_t hill_strip[] = {
    HILL_TOP_A, HILL_TOP_B, HILL_TOP_A, HILL_TOP_C,
    HILL_BASE_A, HILL_BASE_B, HILL_BASE_A, HILL_BASE_C
};

static const retro_modex_band_def_t hill_band = {
    24,             /* height */
    6,              /* average pixels per update */
    4,              /* repeating tile columns */
    hill_strip
};
```

The final 8-pixel destination row uses the upper eight rows of its source tiles.
Use a 16-pixel height when the complete final tile row should be visible.

Tile IDs can resolve through either cache layout:

- With `tile_offsets == NULL`, source tile `id` begins at
  `tile_cache_addr + id * tile_stride`.
- With `tile_offsets != NULL`, source tile `id` begins at `tile_offsets[id]`.

Every source must be a packed 16x16 tile occupying 64 address bytes.

## Configuration

This is the four-band layout used by the parallax demo:

```c
static const retro_modex_band_def_t bands[] = {
    {  8,  4, 8, meadow_strip },
    {  8,  6, 8, hill_strip },
    { 16,  8, 8, tree_strip },
    { 16, 10, 8, foreground_strip }
};

retro_modex_band_scroller_t band_scroller;
retro_modex_band_scroller_config_t config;
retro_modex_band_result_t result;

memset(&config, 0, sizeof(config));
config.base_offset = 0x0000;
config.screen_stride = 168;
config.tile_cache_addr = 0xE700;
config.tile_stride = 64;
config.tile_offsets = NULL;
config.band_count = 4;
config.bands = bands;

result = retro_modex_band_scroller_init(&band_scroller, &config);
if (result != RETRO_MODEX_BAND_OK) {
    /* Reject the renderer configuration before entering graphics mode. */
}
```

These bands occupy 48 rows (`0x0000-0x1F7F`). The parallax demo reserves the
next 16 rows (`0x1F80-0x29FF`) for its fixed HUD; that range is not managed by
the band scroller.

`retro_modex_band_scroller_init()` validates and copies the layout but does not
touch VGA state. The strip arrays and optional `tile_offsets` array must remain
alive for the lifetime of the scroller.

After entering Mode X and uploading the referenced packed tiles, draw the fixed
buffer once:

```c
result = retro_modex_band_scroller_draw_initial(&band_scroller);
```

## Frame Order

Band movement has a prepare/apply split so source lookup and cadence arithmetic
stay outside the critical retrace interval:

```c
/* Input, physics, camera update. */
direction = camera_delta > 0 ? 1 : (camera_delta < 0 ? -1 : 0);

if (direction != 0) {
    result = retro_modex_band_scroller_prepare(
        &band_scroller, direction);
}

/* Render the complete hidden upper page here. */
retro_pageflip_flip(&pageflip, wrapped_camera_x, 0);

/* flip() returns during VBlank; update the fixed split immediately. */
if (direction != 0 && result == RETRO_MODEX_BAND_OK) {
    result = retro_modex_band_scroller_apply(&band_scroller);
}
```

A successful nonzero `prepare()` must be followed by exactly one `apply()`.
Calling `prepare()` again while work is pending returns
`RETRO_MODEX_BAND_ERROR_PENDING`. Direction zero is a no-op and does not create
work for `apply()`.

For a Line Compare split, call `apply()` immediately after the page flip returns
in VBlank. Applying while the lower region is visible can expose an incomplete
shift or newly streamed edge.

## Fractional Cadence

Mode X addresses groups of four horizontal pixels, so physical shifts occur in
4-pixel units. The C scheduler retains a per-band remainder and distributes
rates that are not divisible by four across updates. A 6-pixel rate, for
example, alternates 4- and 8-pixel shifts; a 10-pixel rate alternates 8 and 12.
Direction reversal preserves the accumulated remainder, so the long-run signed
motion remains correct.

The parallax demo's 4/6/8/10 rates therefore produce these two phases:

| Band | Phase A | Phase B | Average |
| --- | ---: | ---: | ---: |
| 0 | 4 px | 4 px | 4 px |
| 1 | 4 px | 8 px | 6 px |
| 2 | 8 px | 8 px | 8 px |
| 3 | 8 px | 12 px | 10 px |

Speed is measured per nonzero `prepare()` call. It is not multiplied by the
camera delta; renderers with variable-size world steps should normalize their
update cadence before preparing the bands.

## Performance Contract

`retro_modex_band_scroller_apply()` invokes two generic assembly batches:

1. `modex_band_shift_batch()` shifts all active bands in one Write Mode 1
   setup/teardown session.
2. `modex_band_stream_edges_batch()` fills all exposed columns in one second
   Write Mode 1 session.

Left shifts copy overlapping spans forward. Right shifts copy backward with the
direction flag set, then restore it before returning. Both assembly paths leave
VGA Graphics Controller Mode in Mode X Write Mode 0.

Run the focused host tests with:

```bash
./test.sh band_scroller
```

The deterministic hardware-path smoke test is:

```bash
./build.sh parallax
# In DOSBox-X: parallax.exe -auto-wrap
```

It exercises 840 frames, repeated 336-pixel page-buffer wraps, strip wrapping,
and movement in both directions.
