


- Future ideas:
  - Palette cycling animations (can be used for tiles, sprites, bullets, etc.)
  - 8x8 both aligned and unaligned sprites
  - 4x4 sprites, useful for particle effects and small objects, projectiles, etc.
  - ModeX font support (blit text to ModeX VRAM with masking)
  - Hardware Splits-screen ModeX support. Modex gives us the possibility to add hardware splitscreen for free, by specifying the CRTC registers to change at a specific scanline, the limitation is that this part will always be at the bottom. There are several things this can be used for, such as:
    - Status bars (bottom)
    - Minimap overlays
    - Parallax scrolling layers
    - etc.

  - Ultrafast Scanline software scroller. This is idea is the following:
    - Use the VRAM to VRAM copy mode (write mode 1) to shift the entire scanline left or right (aligned to modex planes, so I think it would be 4px increments, so we can have some scanlines moving at 4px, 8px, 12px, etc. speeds, this allows use to create parallax scrolling effects with very low CPU usage).
    - The new 4px that enters the scanline are copied from the corresponding tile.
    - This would allow for extremely fast horizontal scrolling with minimal CPU usage.
    - This would be limited to horizontal scrolling only, and would require careful management of the VRAM contents to ensure that the correct data is present for every scanline. 
    - We should be able to perform this scrolling for full tiles or per tile scanline, to create parallax effects similar to the floor effect of street fighter II, or the parallax scroller of Shadow of the Beast in Amiga.

- Masks for tiles. Currently, tiles are drawn directly to VRAM without any masking, which means that if a tile has transparent areas, those areas will be overwritten with whatever data is in the tile graphics. Adding support for masks would allow for more complex tile designs, where certain parts of the tile can be transparent, allowing the background or other tiles to show through. This would be particularly useful for tiles that represent objects like trees, bushes, ramps, or other scenery elements that have irregular shapes. As this tiles would be much slower to render tha normal tiles, we must use a separate rendering path for masked tiles, and use them sparingly to avoid performance issues.

- Complex sprites (Actors?). It should be possible to define larger sprites or sprites composed of multiple smaller sprites. This would allow for more detailed characters or objects, as well as the ability to create animations by swapping out the smaller sprites that make up the larger sprite. This would require additional logic in the sprite engine to manage the composition and rendering of these complex sprites, but would greatly enhance the visual capabilities of the engine.
The complex sprites do not need to be rectangular they could have irregular shapes as long as they are constructed from the available sprite sizes (16x16, 8x8 or 4x4). Also this composed sprites could have different animations for each part of the sprite, allowing for more dynamic and interesting characters.

- Sprite effects:
 - Laser beams: support for drawing laser beams that can extend from a sprite in a specified direction and length. This could be used for weapons or special effects. This
 could be implemented by letting a sprite not restoring the background and instead leave a trail of pixels that represent tha laser beam and then restore the background as the laser beam dissapers (so basically restoring the background but maybe with 60 fps delay or something like that, will require some large scratch pad area for this). Another alternative is that the laser beam works in multiples of tile heights (16px), and then we could just re-render the background tiles that are covered by the laser beam, this would be much faster but would limit the laser beam to multiples of 16px in height. Another alternative is to use a special tile for the laser beam, and then we could just render the laser beam tile instead of restoring the background, this would be much faster but would limit the laser beam to multiples of 16px in height and would require a special tile for the laser beam.
  - Shadows: simple shadow rendering beneath sprites to give a sense of depth. shadows could be implemented by generating a darkened version of the sprite shape with a checkered mask pattern, and rendering it slightly offset beneath the sprite.


- Viewport enhancements:
 - Define initial viewport position at level start. 
 - Smooth viewport movement (e.g., easing in/out).

- Sprite enhancements:
 - easing functions for sprite movement (e.g., ease-in, ease-out, bounce).
 - trajectory paths (e.g., circular, zigzag). 
 - tracking behavior (e.g., follow player, avoid player).
 - zoom support, allow sprites to scale up or down (e.g., for depth effects, power-ups).

- Animated tiles:
 - support for animated tiles (e.g., water, lava, flickering lights, enemies shooting, static effects).
 - define animation sequences and frame durations.

- Sprite rendering optimizations:
  - batch rendering of sprites to minimize modex plane changes: first render all backgrounds of plane 0, then save the new backgrounds of plane 0, then render all sprites that use plane 0, then repeat for planes 1, 2 and 3.
  - For every frame sort the sprites by their Y coordinate before rendering, this will help us to ride the beam a little bit. However for sprites that overlap in Y coordinate we must keep their priority order to avoid visual glitches. We may need to use a super fast overlap detaction algorithm (lets reuse the one for collisions detection if suitable), and a super fast sorting algorithm, maybe radix sort or bucket sort, considerig we can decide a maximum number of sprites per frame and thus eliminate the need for dynamic memory allocation.
  - Sprite culling based on viewport I think we already have but obviously it is the first thing to do before any rendering (maybe after the Y sorting as that would be more efficient?).

- Cut scenes support:
 - scripted sequences with predefined sprite movements and actions.
 - camera control for cutscenes (e.g., panning, zooming).
 - dialogue boxes and text rendering for storytelling.


- Sound engine integration:
 - basic sound effects support (e.g., play, stop, loop).
 - background music support (e.g., MIDI, MOD files).
 - volume control and sound mixing capabilities.
