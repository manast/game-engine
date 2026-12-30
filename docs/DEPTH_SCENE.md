# Top-Down 2.5D Depth

## Overview

The depth scene provides persistent painter ordering for top-down games where
actors, scenery, bridges, and foreground pieces overlap. It is designed for a
70 Hz DOS game loop: room loading may rebuild the complete order, while normal
frames repair only an item whose ground depth changed.

The public API is split into two layers:

- `retro/depth_scene.h` owns renderer-independent world ordering and culling.
- `retro/depth_sprite.h` submits that order to a horizontal-mirrored or
  vertical-wrap page-flipped ring.

The [top-down depth demo](../demos/modex_demo/src/topdown_depth.c) combines both
layers with level-owned oriented rooms, moving NPCs,
multipart trees, trunk-only collision, an upper bridge plane, and a
depth-sorted arch.

Build it with:

```bash
./build.sh rpg
```

The result is `build/bin/rpgdepth.exe`. Arrow keys move, Space interacts with
nearby NPCs or the garden chest and advances speech, Enter uses explicit room
exits, and Escape exits. The bridge plane follows the player's position
automatically. A retained gold question mark identifies the NPC that Space
would select. The room NPCs use the [NPC system](NPC_SYSTEM.md) as a feature
tour: the garden demonstrates path and wander behavior, the hall demonstrates
follow and flee behavior, the tower demonstrates guard, melee, and ranged
combat events, and the gallery demonstrates a one-shot courier errand and
custom logic. Repeated Space interactions cycle talk, hint, trade, give, steal,
and quest services where available. Their game-owned consequences appear in
the fixed HUD and update health, gold, or errand state.

Normal play starts in the empty vertical Turn Shaft for a direct topology
test. Hold Down until the vertical camera reaches its authored limit at Y 216,
then move Right at the bottom junction. Right movement itself changes the same
room from its vertical leg to a horizontal continuation through the no-blank
transition bridge; no interaction key or world-room load is involved. The
first horizontal viewport is pixel-identical to the shared shaft viewport and
preserves the player's screen position. Return left until horizontal camera X
reaches zero, then move Up to resume vertical scrolling.

The two render segments share a 5x5-tile overlap, but that does not make the
whole square walkable. The map and collision geometry form an L-shaped route:
the vertical corridor is centered on player X 152 and its side walls end only
at the bottom junction. X 152 is also the first position at which the
horizontal camera would scroll on the next eastward step. The source renderer
presents that complete boundary frame before switching orientation, and the
next held direction scrolls the destination. This geometry is a level-authoring
contract, not a movement clamp manufactured by the renderer.

`rpgdepth -auto` starts in the Garden and runs the four-room content tour. It
verifies all seven NPC behavior modes, every semantic event category, 14 social
service requests, melee and ranged attacks, courier arrival, custom events, the
locked door, five bridge transitions, both VRAM pages after each transition,
and each camera policy. `rpgdepth -seam-auto` separately verifies both Turn
Shaft orientation handoffs, including a forward switch at the vertical camera
limit and an upward return after horizontal camera X has scrolled away and back,
the screen-space transform, completed destination pages, zero world-room
transitions, two bridge presentations, elapsed BIOS-tick budget, and exactly
one startup blank. It also asserts and reports a zero-pixel player screen-space
jump across both orientation changes.

## Oriented RPG Room Layouts

Page flipping is mandatory for the RPG renderer. A room therefore declares one
of two VRAM orientations instead of relying on a universal multidirectional
page cache:

- A horizontal room has unlimited circular X scrolling and at most 11 tile
  rows. Its complete vertical extent remains resident in each page.
- A vertical room has unlimited circular Y scrolling and at most 22 tile
  columns. Its complete horizontal extent remains resident in each page.

"Unlimited" is a VGA topology property; signed world coordinates and the flat
RAM tile layer still impose their normal 16-bit limits. A room that exceeds
both oriented bounds must be divided at a doorway or redesigned. Normal
primary-axis movement overwrites one incoming tile edge in the hidden page.
It never moves VRAM rectangles and never rebuilds the complete viewport.

The five-room demo uses this contract:

| Room | Dimensions | Orientation | Camera behavior |
|------|------------|-------------|-----------------|
| Garden | 48x11 tiles (768x176) | Horizontal | X scrolls; Y has 8 pixels of travel |
| Stone Hall | 18x9 tiles (288x144) | Horizontal | Centered at `(-16, -12)` |
| Narrow Tower | 18x24 tiles (288x384) | Vertical | X centered; Y scrolls through 216 pixels |
| Long Gallery | 40x9 tiles (640x144) | Horizontal | X scrolls; Y centered at `-12` |
| Turn Shaft | 20x24 vertical + 40x11 horizontal tiles | Oriented L with 5x5 overlap | Y hands off to X inside the shared chamber |

The content-tour route is Garden -> Stone Hall -> Narrow Tower -> Long Gallery
-> Garden. The manual topology test remains in Turn Shaft while switching
between two internal render segments at its L-shaped bottom turn. Larger areas
can use either the same internal-segment technique or the `retro_world_t`
entrance/exit graph when they are genuinely separate rooms.

### Horizontal VRAM Map

Horizontal rooms use a 168-byte stride. Each page row consists of an 84-byte
(336-pixel) primary ring followed by its 84-byte mirror. The two pages are
stacked vertically in the 64 KB VGA address aperture:

| VRAM addresses | Ownership |
|----------------|-----------|
| `0x0000-0x14FF` | Fixed HUD address rows 0-31; only columns 0-79 are displayed |
| `0x1500-0x887F` | Page A, 176 rows x 168 bytes |
| `0x8880-0xFBFF` | Page B, 176 rows x 168 bytes |
| `0xFC00-0xFE3F` | Nine packed 16x16 tiles |
| `0xFE40-0xFFFF` | 448 address bytes free |

The HUD-hidden columns 80-167 hold per-page sprite backgrounds. Rows 0-15
belong to page A and rows 16-31 to page B. Five address columns per precise
16x16 background provide 17 slots on each page. This is why horizontal rooms
also have a 17-part depth-scene limit in the demo.

The CRTC X start wraps at 336 pixels. A newly exposed tile column is written at
`world_tile_x mod 21` in both the primary and mirror halves. Mirroring keeps an
80-byte display fetch contiguous even when it begins near the end of the ring.

### Vertical VRAM Map

Vertical rooms use a 256-byte stride and 256 rows, exactly filling the 64 KB
address aperture. The VGA's natural 16-bit address wrap is therefore the Y
ring. Page width is computed from the room rather than fixed at the 22-tile
worst case. For resident room width $w$ in tiles:

$$
w_p = \max(20, w), \qquad p = 4w_p, \qquad c = 256 - 2p
$$

Here $p$ is each page width in address bytes and $c$ is the number of columns
before Page A. Page A begins at $c$ and Page B begins at $c+p$. Because the
320-pixel HUD owns columns 0-79 in rows 0-31, $c$ must be at least 80. Thus
$p \le 88$ and the hard room-width limit remains 22 tiles.

One extra 16-pixel tile column on both 256-row pages costs only:

$$
2 \times \frac{16}{4} \times 256 = 2{,}048
	ext{ address bytes}.
$$

The production shelf allocator manages columns 0 through $c-1$ in rows 32-255:

$$
M = 224c.
$$

When $c>80$, columns 80 through $c-1$ beside the HUD provide another
$32(c-80)$ physically free bytes. They are reported separately because the
current row-bounded shelf allocator does not manage them.

The demo declares nine interleaved tiles and 17 logical precise-background
slots. Their managed-cache demand is:

$$
D = 9(4)(16) + 17(2)(5)(16) = 3{,}296
	ext{ address bytes}.
$$

| Resident width | Page columns | Managed cache | HUD-hidden | Free after declared assets |
|----------------|--------------|---------------|------------|----------------------------|
| Up to 20 tiles | A `96-175`, B `176-255` | 21,504 | 512 | 18,208 |
| 21 tiles | A `88-171`, B `172-255` | 19,712 | 256 | 16,416 |
| 22 tiles | A `80-167`, B `168-255` | 17,920 | 0 | 14,624 |

The 18-tile Tower therefore uses 80-byte pages and retains 18,208 managed free
bytes after its declared assets, rather than reserving the 22-tile layout.
A newly exposed tile row is written at `world_tile_y mod 16` in the hidden
page.

`retro_pageflip_plan_vertical_room()` performs this calculation without
touching VGA state. A room definition supplies its width, tile count, and
logical scratch-slot count. The returned layout includes page columns, page
width, managed and HUD-hidden cache bytes, tile and duplicated per-page scratch
demand, and free bytes. It also runs the declared rectangles through the same
shelf allocator used during loading, so a fragmented or over-wide manifest is
rejected before the room is entered.

### Rooms Smaller Than the Viewport

Room fitting remains independent on each axis. For world size $W$, viewport
size $V$, and desired camera origin $d$, `retro_viewport_fit_axis()` selects:

$$
o =
\begin{cases}
-\left\lfloor\dfrac{V-W}{2}\right\rfloor, & W \le V \\
\min(\max(d, 0), W-V), & W > V.
\end{cases}
$$

The renderer converts that logical negative camera into a nonnegative page
offset. Horizontal rooms place short maps at `pad_y`; vertical rooms place
narrow maps at `pad_x / 4`. Sprites use the same translated page scroll, so
world objects remain aligned. The padding tile uses palette index 0, producing
true-black padding outside the map on every completed page.

Line Compare displays the 168-row playfield first and then restarts display
addressing at zero for the fixed 32-row HUD. A topology-changing room load does
not blank output. Before loading begins, the renderer copies the displayed
playfield and HUD into an immutable, complete 320x200 bridge frame and presents
that frame at VBlank. `retro_modex_vram_copy_rect_unpanned()` materializes a
source using Pel Pan 1-3 into a zero-pan bridge, so the transition does not need
to wait for byte-aligned camera motion.

The bridge scheduler rejects storage that overlaps the displayed source, HUD,
any destination region written before presentation, tile data, or the
planner-reported `cache_end_row` containing the actual scratch shelf. If the
currently displayed page has no safe bridge location, the exit remains pending
until a safe page is displayed. While the bridge remains visible, the loader
configures the destination layout, uploads its assets, and builds destination
Page A and the HUD. It then presents that complete page with the destination
stride, split, and Pel Pan before building hidden Page B. Bridge storage may
overlap Page B because that page is not written until Page A owns scanout. Only
initial startup blanks output and clears the full aperture.

The Turn Shaft uses the same framebuffer bridge for an internal orientation
handoff, but it does not invoke the synchronous room loader. Its maps share a
5x5-tile render overlap while their walkable floor remains L-shaped. The
vertical route reaches camera Y 216 before exposing the east turn. Player X
152 is the common centerline and first-horizontal-scroll boundary. Vertical
player/camera Y `(276, 216)` maps to horizontal `(68, 8)` by subtracting the
same 208-pixel segment offset. The handoff is rejected unless both viewport
policies compute that exact translated camera.

Startup prebuilds only packed and stride-256 interleaved tile-cache images.
While the complete bridge owns scanout, one caller-owned Write Mode 1 session
expands 231 packed tile descriptors or 240 interleaved tile descriptors into
destination Page A. There is no full-page RAM image or per-tile VGA mode
switching. Page A is presented only after tiles, HUD, and sprites are complete;
the renderer then latch-copies its primary pixels to hidden Page B. Horizontal
mirror halves are completed later while each page is hidden, before the camera
can reach them. Player/depth state and the logical room ID survive the handoff.

At deterministic `cpu cycles=1500`, `rpgdepth -seam-auto` completes both
directions in 182 frames with zero screen-space jump, one startup blank, and a
maximum complete handoff of six 18.2 Hz BIOS ticks. `rpgdepth -verify-turn`
additionally reads every destination byte on all four VGA planes and reports
zero mismatches for both tile-batch layouts; verifier time is excluded from the
handoff measurement.

## Ordering Model

Each active item is ordered by this stable tuple:

1. Render plane.
2. World-space ground-anchor Y.
3. Part suborder.
4. Insertion serial.

For an item at `world_y`, its final key is:

$$
\mathit{depth\_y} = \mathit{world\_y} + \mathit{anchor\_y}
$$

The available planes are:

| Plane | Typical content |
|-------|-----------------|
| `RETRO_DEPTH_PLANE_LOWER` | Shadows or effects that must remain below the world |
| `RETRO_DEPTH_PLANE_WORLD` | Characters, trees, furniture, and normal scenery |
| `RETRO_DEPTH_PLANE_UPPER` | Bridges, balconies, roofs, and actors standing on them |
| `RETRO_DEPTH_PLANE_FOREGROUND` | Always-front room framing and overlays |

Do not use screen Y, camera-relative Y, or a VRAM address as a depth key.
Camera movement changes projection and culling, but it does not change world
ordering.

Use the same world-space ground point for both painter depth and render-plane
transitions. An actor entering a bridge, balcony, or platform must test its
feet against that elevated region, not its sprite's top-left corner. Otherwise
a tall actor can remain on the upper plane after its feet leave the platform
and incorrectly bypass occlusion from world-plane scenery.

A walk-through arch belongs on the world plane with its anchor at the lowest
Y coordinate that defines the crossing boundary. It then draws over actors
whose feet are behind that boundary and under actors whose feet have passed
it. Use the foreground plane only when an element must cover actors regardless
of their ground Y.

Planes are compared before ground Y. A strict upper-plane region therefore
must not overlap world-plane scenery that is expected to feet-sort against an
actor standing in that region. Place the scenery on the same elevation, split
it into elevation-specific pieces, or keep its visual footprint outside the
region. The demo places its bridge-adjacent tree on the first row below the
bridge so the player returns to the world plane before their sprites overlap.

## Persistent Scene Setup

All storage is caller-owned and bounded. Handles and order positions are one
byte, so a scene supports at most 255 slots.

```c
#include <retro/depth_scene.h>

#define ROOM_DEPTH_CAPACITY 64

static retro_depth_scene_t depth_scene;
static retro_depth_item_t depth_items[ROOM_DEPTH_CAPACITY];
static uint8_t depth_order[ROOM_DEPTH_CAPACITY];
static uint8_t depth_positions[ROOM_DEPTH_CAPACITY];

retro_depth_scene_init(&depth_scene, depth_items,
                       depth_order, depth_positions,
                       ROOM_DEPTH_CAPACITY);
```

Add room objects with their visual bounds and local ground anchor:

```c
retro_depth_item_def_t definition;
int16_t handle;

memset(&definition, 0, sizeof(definition));
definition.world_x = actor_x;
definition.world_y = actor_y;
definition.width = 16;
definition.height = 32;
definition.anchor_y = 31;
definition.plane = RETRO_DEPTH_PLANE_WORLD;
definition.user_data = actor_render_data;

handle = retro_depth_scene_add(&depth_scene, &definition);
```

Call `retro_depth_scene_rebuild()` after populating a room. A rebuild is a
stable insertion sort and is intentionally paid at the room-loading boundary.

## Steady-State Movement

Use `retro_depth_scene_set_position()` when an actor moves. Horizontal-only
movement performs no comparisons or shifts because it cannot change the key.
When Y changes, the implementation walks only in the required direction until
the retained order is valid again.

```c
retro_depth_scene_set_position(&depth_scene, actor_handle,
                               actor_x, actor_y);
```

`last_comparisons` and `last_shifts` report the most recent repair cost. They
are useful for validating a room's worst actor crossing in DOS.

Use `retro_depth_scene_set_order()` when an actor changes planes or its anchor
changes. Use `retro_depth_scene_set_bounds()` when animation changes the visual
bounds used for culling.

## Multipart Actors and Scenery

The Mode X adapter renders one 16x16 part per depth item. Every part of one
logical object should resolve to the same final ground depth. For a 32x48 tree
whose top-left corner is `(tree_x, tree_y)`:

| Part row | Part `world_y` | `anchor_y` | Final `depth_y` |
|----------|----------------|------------|-----------------|
| Top | `tree_y + 0` | 47 | `tree_y + 47` |
| Middle | `tree_y + 16` | 31 | `tree_y + 47` |
| Bottom | `tree_y + 32` | 15 | `tree_y + 47` |

Add one logical object's pieces consecutively and give them the same
`suborder`. Their stable insertion serials retain the local piece order while
keeping the complete object together when another multipart object has exactly
the same ground Y. Different part suborders can interleave two logical objects
at an equal depth and should be used only when that layering is intentional.

Visual bounds and collision footprints are separate. A large tree can occupy
32x48 visual pixels while collision uses only a small rectangle around the
trunk base. Do not make the canopy block movement merely because it contributes
to culling or depth.

## Sprite Adapters

`retro_depth_sprite_t` binds one scene item to a plane-major 16x16 RAM COLOR0
sprite. Backgrounds may live in RAM or in strided VRAM slots.

For a single-page mirrored tilemap, initialize one RAM background and submit
through the tilemap adapter:

```c
retro_depth_sprite_init_ram(&sprite, sprite_pixels,
              background_ram, NULL);

retro_sprite_batch_clear(&batch);
retro_depth_scene_build_tilemap_batch(&depth_scene, &batch,
  &tilemap, camera_x, camera_y, 320, 168, &stats);
```

The tilemap adapter derives each sprite's address from the same circular X,
Pel Pan, row offset, and camera state as the tile layer.

For page-flipped layouts, initialize independent background state for both
pages. The RPG demo uses strided VRAM slots owned by the active orientation:

```c
retro_depth_sprite_t sprite;

retro_depth_sprite_init_vram(&sprite, sprite_pixels,
                             page0_background_vram,
                             page1_background_vram);
definition.user_data = &sprite;
```

Build the hidden-page batch by iterating the retained scene order:

```c
retro_depth_batch_stats_t stats;
uint8_t page;

page = (uint8_t)retro_pageflip_get_draw_page(&pageflip);
retro_sprite_batch_clear(&batch);
retro_depth_scene_build_sprite_batch(&depth_scene, &batch,
    &pageflip, page, camera_x, camera_y, 320, 200, &stats);
```

For an oriented ring, cull against the real world camera but address sprites
with the translated page scroll used by that room:

```c
retro_depth_scene_build_page_window_batch(
  &depth_scene, &batch, &pageflip, page,
  camera_x, camera_y,
  page_scroll_x, page_scroll_y,
  320, 168, &stats);
```

Every item in one depth-sorted world must use the same RAM COLOR0 draw class.
The general batcher groups different draw classes for speed; mixing opaque,
masked, mirror, precise, and COLOR0 entries would regroup them and break the
global painter order.

## Required Frame Order

The RPG renderer never modifies the displayed playfield page. For each frame,
select the hidden page and compare its primary-axis coarse tile to the current
camera. A one-tile change streams one incoming edge; a large teleport rebuilds
that hidden page and invalidates only its sprite backgrounds:

```c
page = (uint8_t)retro_pageflip_get_draw_page(&pageflip);
delta = primary_camera_tile - page_primary_tile[page];
rebuild = delta < -1 || delta > 1;

if (rebuild) invalidate_sprite_backgrounds(page);
build_page_ring_batch(page);

if (!rebuild) retro_sprite_batch_execute_restore(&batch);
if (rebuild) rebuild_visible_ring_tiles(page);
else if (delta) stream_one_incoming_edge(page, delta);
retro_sprite_batch_execute_save_draw(&batch);
retro_pageflip_flip(&pageflip, page_scroll_x, page_scroll_y);
```

Restore before streaming so an outgoing sprite cannot overwrite the incoming
tile edge. Then save all clean backgrounds, draw in painter order, and present
only the completed page. Never share saved-background state between pages.

## Level-Owned Rooms

Rooms belong to `retro_level_t`; the depth scene is room-local render state,
not a second scene manager. Define immutable room metadata and put game-specific
tilemaps, spawn tables, triggers, and asset manifests behind `content`.

```c
static const retro_level_room_t rooms[] = {
  { 1, 0, 0, 768, 176, 160, 72, &garden_content },
  { 2, 0, 0, 288, 144, 136, 80, &hall_content },
  { 3, 0, 0, 288, 384, 136, 320, &tower_content },
  { 4, 0, 0, 640, 144, 32, 48, &gallery_content },
  { 5, 0, 0, 320, 384, 96, 16, &shaft_content }
};

retro_level_set_rooms(&level, rooms, 5,
                      load_room, unload_room, game_state);
retro_level_enter_room(&level, 5);
```

The transition scheduler and synchronous load callback together must:

1. Plan the target page, cache, tile, and duplicated scratch rectangles before
  changing VGA state.
2. Snapshot and present a complete bridge frame. If no safe bridge exists for
  the displayed page, defer the transition without entering the target room.
3. Populate room entities and depth parts, then rebuild retained depth order.
4. Configure the destination page map without blanking or clearing the active
  aperture.
5. Initialize the tilemap and upload assets only within the planned regions.
6. Build Page A and the fixed HUD while the bridge is visible, then present the
  complete page with its stride, split, and Pel Pan.
7. Build Page B after Page A owns scanout.

Initial startup is the exception: output is blanked once, VRAM is cleared, both
pages are built, and a complete Page A is selected before output is enabled.
Every later room transition must use bridge presentation; neither destination
page may be exposed while incomplete.

The level's goals, timer, and gameplay state survive room transitions. Entering
the current room is a no-op. A failed load leaves the level with no current
room so callers cannot mistake partial state for a loaded room.

The demo models entrances and exits separately. An entrance chooses the player
spawn and facing direction after a load. An exit names its destination entrance
and may require a persistent world flag. Explicit door exits use an interaction
rectangle and Enter. The garden threshold changes from closed stone to an open
wooden tile when the chest sets `WORLD_FLAG_GARDEN_KEY`; Enter then follows that
exit. Interior rooms have paired entrances for reverse travel. The gallery's
east exit completes the showcase loop by targeting a garden-side entrance,
placing the player outside the house instead of retriggering immediately.

The Gallery and Tower also form a directional seam at the pinned east end of
the horizontal room. North movement enters the vertical leg and south movement
returns; Enter is not involved. The Turn Shaft adds the direct L-shaped test:
the authored corridor reaches the vertical camera limit before Right movement
changes the same room to its horizontal continuation. The complete frame at
player X 152 is shown before the switch. After returning left until camera X
reaches zero, the reverse boundary frame restores the vertical leg and the next
Up step resumes vertical scrolling. Corridor footprints prevent entering the
east road early and close the vertical leg below the turn. They are rebuilt for
the active segment so vertical collision cannot leak into horizontal-local
coordinates. There is no Shaft-to-Gallery world exit, so Enter cannot trigger
the old room jump.

Before following a cross-room directional seam, the demo captures the player's
actual camera-relative position and facing. The destination spawn applies the
corresponding screen-space transform, preserving non-center crossings instead
of relying on a spawn tuned for one scripted coordinate. The Turn Shaft instead
translates local Y and camera Y by the same 13 tile rows while preserving the
player's actual screen position. In both cases a complete snapshot remains on
scanout until destination Page A is ready; no blank or partially built
destination framebuffer is presented.

## Performance Rules

- Rebuild once when a room loads; do not fully sort every frame.
- Move X freely; it incurs no depth-order work.
- Repair only actors whose Y, plane, anchor, or suborder changed.
- Cull in world coordinates before calculating tilemap or page-relative VRAM
  addresses.
- Keep static room scenery flagged with `RETRO_DEPTH_FLAG_STATIC` for intent;
  it remains in the same retained order until explicitly changed.
- Size scene and batch capacities from the room's maximum simultaneous parts,
  not its average visible count.
- Measure `last_shifts`, visible submissions, frame time, and capacity drops on
  the target 386 profile before release.

## Files and Tests

| File | Purpose |
|------|---------|
| `engine/include/retro/depth_scene.h` | Persistent ordering and culling API |
| `engine/src/render/depth_scene.c` | Fixed-memory retained-order implementation |
| `engine/include/retro/depth_sprite.h` | Tilemap and page-flipped RAM COLOR0 adapters |
| `engine/src/render/depth_sprite.c` | Ordered batch submission and render state |
| `tests/test_depth_scene.c` | Stability, movement, removal, culling, and capacity tests |
| `tests/test_level_rooms.c` | Level room lifecycle and failure tests |
| `demos/modex_demo/src/topdown_depth.c` | Oriented page-flip demo, Turn Shaft regression, and VGA tile-batch verifier |

Run the focused host tests with:

```bash
./test.sh depth
./test.sh level_rooms
```

Host tests validate ordering and lifecycle behavior. The DOS demo remains the
authority for VGA write modes, page flipping, split-screen ownership, and frame
timing. Run `rpgdepth -seam-auto` for the two-way geometry/timing regression and
`rpgdepth -verify-turn` for plane-by-plane packed/interleaved tile validation.