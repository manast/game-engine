# Mode X Scrolling

## Scope

This guide covers the production 320x200x256 Mode X tilemap layouts. The
public API is in `engine/include/retro/modex_tilemap.h`; the two reference
implementations are:

- `demos/modex_demo/src/test_tilemap.c`: horizontal stride-168 scroller.
- `demos/modex_demo/src/shmup_demo2.c`: vertical stride-256 scroller.

The similarly named `retro/tilemap.h` belongs to the separate 16-color Mode
0Dh engine. Its strides, asset formats, and addresses are not interchangeable
with Mode X.

## Hardware Units

Mode X exposes four VGA planes through one 64 KB CPU-visible address space.
At a given address, the four planes hold four adjacent pixels. Consequently:

- one horizontal address step represents four pixels;
- one vertical row step is the configured screen stride;
- coarse X is measured in addresses, while Pel Pan supplies the remaining
  logical offset from 0 through 3;
- VRAM addresses wrap at 64 KB independently of the selected plane.

Callers pass logical Pel Pan values from 0 through 3 to the Mode X APIs. The
VGA layer owns any hardware encoding; game code must not double these values.

## Production Layouts

| Property | Horizontal | Vertical |
|----------|------------|----------|
| Screen stride | 168 bytes | 256 bytes |
| Display region | 84-byte primary plus 84-byte mirror | 96-byte display/slack region |
| Circular extent | 21 tile columns, or 336 pixels | 256 pixel rows, or 16 tile rows |
| Unlimited axis | Horizontal | Vertical |
| Constrained axis | Vertical range chosen by the VRAM plan | Normally a 22-tile map within 24 tile columns |
| Tile cache | Packed | Interleaved in columns 96-255 |
| Reference demo | `test_tilemap.c` | `shmup_demo2.c` |

These are address-space layouts, not allocations made automatically by the
tilemap. The game owns cache, scratch, split-screen, and page addresses and
must prove that they do not overlap.

## Horizontal Layout

Each scanline contains a 21-tile primary row followed by an exact mirror:

```text
168-byte scanline
+------------------------------+------------------------------+
| bytes 0-83: primary          | bytes 84-167: mirror         |
| 21 tiles / 336 pixels        | duplicate of primary         |
+------------------------------+------------------------------+
```

The VGA can therefore read an 80-byte visible window near the end of the
primary circular row without crossing into the next scanline. Tile streaming
updates the newly exposed primary column and its mirror.

A minimal configuration follows. Zero the structure first because optional
fields may be added as the tilemap evolves.

```c
#include <string.h>
#include <retro/modex.h>
#include <retro/modex_tilemap.h>

retro_modex_tilemap_t tilemap;
retro_modex_tilemap_config_t config;

if (retro_modex_init_ex(MODEX_HEIGHT_200, 168, NULL) != RETRO_MODEX_OK) {
    return 1;
}

memset(&config, 0, sizeof(config));
config.map_width = map_width;
config.map_height = map_height;
config.tile_size = 16;
config.screen_width = 320;
config.screen_height = 200;
config.screen_stride = 168;
config.tile_cache_addr = 0xF800;
config.tile_stride = 64;
config.buffer_tiles_x = 21;
config.primary_bytes = 84;
config.map_data = map_data;

retro_modex_tilemap_init(&tilemap, &config);
```

The cache address is only an example. Reserve enough packed 64-address tile
slots for the level and leave room for sprites and background saves before
using it in a game.

## Vertical Layout

The vertical architecture uses the horizontal space that the display never
reads as an interleaved cache:

```text
256-byte scanline
+------------------------------+---------------------------------------+
| bytes 0-95: display + slack  | bytes 96-255: interleaved cache       |
| 384 pixels                   | tile, sprite, and scratch columns     |
+------------------------------+---------------------------------------+
```

Exactly 256 scanlines fill the CPU-visible VGA address space:

$$
256\ \text{bytes per row} \times 256\ \text{rows}
= 65{,}536\ \text{bytes}
$$

This gives natural vertical wrap. Cache rows are also separated by 256 bytes,
so packed and interleaved cache offsets cannot be exchanged.

```c
#include <string.h>
#include <retro/modex.h>
#include <retro/modex_tilemap.h>

retro_modex_tilemap_t tilemap;
retro_modex_tilemap_config_t config;

if (retro_modex_init_ex(MODEX_HEIGHT_200, 256, NULL) != RETRO_MODEX_OK) {
    return 1;
}

memset(&config, 0, sizeof(config));
config.map_width = map_width;       /* Normally 22 tiles. */
config.map_height = map_height;
config.tile_size = 16;
config.screen_width = 320;
config.screen_height = 200;
config.screen_stride = 256;
config.tile_cache_addr = 0x0060;   /* Row 0, column 96. */
config.tile_stride = 64;
config.buffer_tiles_x = 24;
config.primary_bytes = 256;        /* Disable horizontal mirroring. */
config.buffer_pixel_rows = 256;
config.map_data = map_data;

retro_modex_tilemap_init(&tilemap, &config);
```

The tilemap recognizes the stride-256 layout and uploads tiles with one screen
stride between source rows. Use `modex_blit_tile_interleaved()` for direct
VRAM-to-VRAM tile copies in this layout.

## Initial Fill

Upload every logical tile used by the map, then draw the initial buffer:

```c
uint16_t tile_index;

for (tile_index = 0; tile_index < tile_count; ++tile_index) {
    retro_modex_tilemap_upload_tile(&tilemap,
                                    (uint8_t)tile_index,
                                    tiles[tile_index]);
}
retro_modex_tilemap_draw_initial(&tilemap);
```

`retro_modex_tilemap_upload_tile()` accepts row-major 16x16 indexed pixels and
performs the required VGA-plane upload. Do not pass a converter-produced
COLOR0 or masked sprite blob to this function.

## Single-Page Frame Order

The order is part of the rendering contract:

```c
while (running) {
    retro_keyboard_update();
    update_gameplay();

    retro_modex_tilemap_set_scroll(&tilemap, camera_x, camera_y);
    prepare_sprite_addresses();

    retro_vga_wait_vsync();
    retro_modex_tilemap_apply_scroll(&tilemap);
    retro_modex_tilemap_stream_tiles(&tilemap);

    restore_sprite_backgrounds();
    save_sprite_backgrounds();
    draw_sprites();

    retro_modex_tilemap_commit_frame(&tilemap);
}
```

Apply the CRTC start and Pel Pan during VBlank. Stream only afterward so newly
exposed tiles are written outside the current visible window. Sprite restore,
save, and draw order must follow the owning renderer, especially when sprites
overlap.

## Page-Flipped Tilemaps

Scrolling direction and presentation mode are separate choices. A page-flipped
game uses the page-aware tilemap calls and keeps independent tile and sprite
state for both pages:

- `retro_modex_tilemap_draw_initial_page()`
- `retro_modex_tilemap_stream_tiles_page()`
- `retro_modex_tilemap_commit_frame_page()`
- `retro_pageflip_flip()`

Do not reuse one page's background-save addresses or drawn flags on the other
page. Use `demos/modex_demo/src/demo_1942.c` as the complete reference and read
the [Render Pipeline](RENDER_PIPELINE.md) before designing a custom page map.

Top-down rooms use oriented page-flipped rings. A horizontal room keeps its
complete height resident and streams one mirrored tile column. A vertical room
keeps its complete width resident and streams one tile row through the natural
64 KB Y wrap. Use `retro_depth_scene_build_page_window_batch()` with the
room's translated ring scroll so sprite and tile addresses agree. The
top-down depth demo is the reference.

## Choosing a Layout

Choose the room orientation from its bounded axis:

| Orientation | Stride | Page topology | Room bound |
|-------------|--------|---------------|------------|
| Horizontal | 168 | Two stacked 176-row pages; each row is 84-byte primary + 84-byte mirror | Height <= 11 tiles |
| Vertical | 256 | Two side-by-side 80-88-byte pages in a 256-row natural Y ring | Width <= 22 tiles |

The vertical layout spends 2,048 address bytes for each extra 16-pixel column
on both pages. `retro_pageflip_plan_vertical_room()` sizes pages from the room
width, reports managed cache and declared tile/scratch demand, and validates
the asset rectangles with the production shelf allocator. An 18-20-tile room
has 21,504 managed cache bytes; the 22-tile maximum has 17,920. See
[Top-Down 2.5D Depth](DEPTH_SCENE.md#oriented-rpg-room-layouts) for the complete
VRAM maps and formulas.

A room that exceeds both bounds must be divided or reshaped. Do not add a VRAM
rectangle move or a full hidden-window rebuild to simulate a ring; those paths
reintroduce the coarse-scroll hitch this layout is designed to remove.

## Related APIs

- `retro/modex.h`: Mode X initialization and standard page management.
- `retro/modex_tilemap.h`: tilemap state, streaming, and sprite addresses.
- `retro/modex_blit.h`: packed and interleaved tile transfers.
- `retro/vram_assets.h`: sheet and scratch allocation.
- `retro/pageflip.h`: explicit two-page presentation.
- [Dual Scrolling Summary](DUAL_SCROLLING_SUMMARY.md): concise comparison.
- [Mode X Game Loop](MODEX_GAME_LOOP.md): timing and frame ownership.
