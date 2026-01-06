# Test Asset Sources

This document lists free/CC0 sprite sheet resources suitable for testing the retro game engine.

## Recommended Sources

### OpenGameArt.org
- **URL**: https://opengameart.org
- Search for: "16 color", "EGA", "VGA retro", "pixel art 16x16"
- Good packs:
  - Kenney's assets (many CC0)
  - "Tiny 16" series
  - "8-bit / 16-bit" tagged content

### itch.io
- **URL**: https://itch.io/game-assets/free/tag-sprites
- Filter by: Free, Sprites, Pixel Art
- Look for:
  - Character sprite sheets with walk cycles
  - Enemy/monster packs
  - Tile sets for backgrounds

### Lospec
- **URL**: https://lospec.com
- Great for:
  - Curated 16-color palettes (EGA, custom)
  - Sprite tutorials
  - Community sprite jams

### The Spriters Resource
- **URL**: https://www.spriters-resource.com
- Classic game rips (for reference/learning only)
- Study animation frame counts and timing

## Conversion Notes

Our engine expects sprites in planar VGA format:
1. **4 separate bitplanes** (one bit per pixel per plane)
2. **Pre-shifted variants** (0-7 pixel offsets) for smooth horizontal movement
3. **AND mask** for transparency

### Conversion Pipeline (TODO)

```
PNG/BMP (indexed 16-color)
    ↓
spriteconv tool (future)
    ↓
.SPR file (planar + mask + preshifts)
    ↓
C header or binary blob
```

## Placeholder Test Sprites

The engine includes procedural test sprites in:
- `demos/sprite_demo/src/test_sprites.h` - Animated pulsing ball (16x16, 4 frames)

These are sufficient for testing animation, movement, and scrolling without external assets.

## License Compliance

When using assets from external sources:
- Verify CC0/public domain status
- Keep attribution files if required (CC-BY)
- Never use copyrighted game sprites in released projects
