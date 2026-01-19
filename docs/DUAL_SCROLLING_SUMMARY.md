# Dual-Architecture Scrolling System - Summary

## Overview

The Retro Game Engine supports **two distinct scrolling architectures**, each optimized for different game genres. The system automatically selects the appropriate mode based on tilemap dimensions and provides clear error messages when dimensions are incompatible.

## Vertical Scroller Mode (Stride 96)

Vertical scrolling exploits the VGA's **circular VRAM addressing** - when Start Address exceeds 64KB, it wraps to 0. The cache is stored in the **stride slack** (extra bytes per row beyond the visible area).

**Quick Calculation Formula:**
```
Scroll Buffer = (320 + H_SLACK×2) × (200 + V_BUFFER) bytes
Cache         = 262,144 - Scroll Buffer bytes
```

**Recommended Configuration (±32 pixel horizontal, 2 tile row buffer):**

| Parameter | Value | Notes |
|-----------|-------|-------|
| Horizontal pixels | 320 + 64 = 384 | ±32 pixel dodge room |
| Vertical pixels | 200 + 32 = 232 | 2 extra tile rows for streaming |
| Scroll buffer | 89,088 bytes | 384 × 232 |
| **Cache available** | **173,056 bytes** | 262,144 - 89,088 |
| Stride | 96 bytes | 384 / 4 planes |
| Cache start addr | 0x5700 | 22,272 bytes into each plane |

## Architecture Comparison

| Feature | Horizontal Mode | Vertical Mode |
|---------|----------------|---------------|
| **CRTC Stride** | 168 bytes (84 with mirroring) | 96 bytes |
| **Visible Width** | 320 pixels | 320 pixels |
| **Cache Location** | Top of VRAM (configurable) | After scroll buffer (0x5700) |
| **Horizontal Scroll** | Unlimited (circular buffer) | Limited (±32 pixels) |
| **Vertical Scroll** | Limited (~48 tile rows) | Unlimited (64KB wrap) |
| **Map Width** | Unlimited tiles | ≤22 tiles (384 pixels visible) |
| **Map Height** | ≤22-47 tiles (cache dependent) | Unlimited tiles |
| **Cache Capacity** | 1KB-32KB (8-256 tiles) | 173KB (675 tiles) |
| **Best For** | Metroid, Castlevania | Shoot 'em ups, vertical arcade |

## Automatic Mode Selection

The engine uses this decision tree:

```
IF map_width ≤ 24 AND map_height > 48:
    → VERTICAL MODE (96-byte stride)

ELSE IF map_width > 24 OR map_height ≤ 48:
    → HORIZONTAL MODE (168-byte stride with mirroring)

ELSE IF map_width ≤ 24 AND map_height ≤ 48:
    → EITHER MODE WORKS (prefer horizontal)

ELSE:
    → ERROR: INCOMPATIBLE
    → "Use width ≤ 24 OR height ≤ 48"
```

## API Design Principles

### 1. Transparent Mode Handling
Users never explicitly choose a mode. The engine:
- Validates dimensions
- Selects optimal mode
- Allocates cache in appropriate location
- Configures CRTC registers automatically

### 2. Early Validation
```c
retro_tilemap_validate_result_t result;
retro_tilemap_validate(width, height, cache_size, &result);

if (!result.is_compatible) {
    printf("Error: %s\n", result.error_message);
    // Clear, actionable error messages
}
```

### 3. Clear Error Messages
Instead of generic errors, users get:
- **What's wrong:** "Width 32 > 24 AND height 100 > 48"
- **Why it matters:** "Incompatible with VGA architecture"
- **How to fix:** "Use width ≤ 24 OR height ≤ 48"

### 4. Runtime Safety
The engine prevents:
- Scrolling beyond map bounds
- Cache overflow
- Invalid mode transitions
- VRAM corruption

## Implementation Status

### Completed
- ✓ Documentation updated in [AGENTS.md](/Users/manuelastudillo/dev/retro/dev/game-engine/AGENTS.md)
- ✓ API header created: [engine/include/retro/tilemap.h](engine/include/retro/tilemap.h)
- ✓ Implementation guide: [docs/TILEMAP_IMPLEMENTATION_GUIDE.md](docs/TILEMAP_IMPLEMENTATION_GUIDE.md)
- ✓ Usage examples documented
- ✓ Validation logic designed

### Pending Implementation
- ⏳ Core tilemap data structures
- ⏳ Validation & mode selection logic
- ⏳ CRTC configuration functions
- ⏳ Cache allocation algorithms
- ⏳ Tile upload functions
- ⏳ Horizontal mode update logic
- ⏳ Vertical mode update logic
- ⏳ Test suite

## Files Changed

1. **AGENTS.md** - Added dual-architecture documentation
   - Replaced single-stride model with dual-mode system
   - Added architecture comparison table
   - Added automatic mode selection logic
   - Added validation rules
   - Added tilemap API usage examples

2. **engine/include/retro/tilemap.h** - New API header
   - `retro_scroll_mode_t` enum
   - `retro_tilemap_config_t` configuration struct
   - `retro_tilemap_validate()` - pre-validation function
   - `retro_tilemap_create()` - auto-selecting constructor
   - `retro_tilemap_set_scroll()` - scroll position API
   - `retro_tilemap_update()` - per-frame update
   - `retro_tilemap_apply_scroll()` - VBLANK sync

3. **docs/TILEMAP_IMPLEMENTATION_GUIDE.md** - New implementation guide
   - Data structure design
   - Validation algorithm pseudocode
   - CRTC configuration details
   - Cache allocation strategies
   - Tile upload procedures
   - Testing strategy
   - Performance targets

## Technical Details

### CRTC Offset Register
```c
/* Horizontal mode: 42 bytes per scanline */
outp(0x3D4, 0x13);  /* Offset register */
outp(0x3D5, 21);    /* 21 words = 42 bytes */

/* Vertical mode: 80 bytes per scanline */
outp(0x3D4, 0x13);  /* Offset register */
outp(0x3D5, 40);    /* 40 words = 80 bytes */
```

### Cache Layouts

**Horizontal Mode:**
```
0x0000-0x1F3F: Visible screen (320×200)
0x1F40-0xFBFF: Scroll buffer (~48 tile rows)
0xFC00-0xFFFF: Tile cache (1KB = 32 tiles)
               Larger cache = fewer vertical rows
```

**Vertical Mode:**
```
Each scanline (80 bytes):
[Bytes 0-47: Visible + Slack] [Bytes 48-79: Cache]

Full 64KB for scrolling, cache doesn't block wrap
Cache capacity: 32 bytes × 819 rows ≈ 26KB
```

### Memory Capacity Calculations

**Horizontal Mode Tradeoffs:**
- 1KB cache (32 tiles) → 95 tile rows vertical
- 8KB cache (64 tiles) → 85 tile rows vertical
- 16KB cache (128 tiles) → 73 tile rows vertical
- 32KB cache (256 tiles) → 48 tile rows vertical

**Vertical Mode:**
- Cache: ~204 tiles (16×16 opaque format) **concurrent**
- Total tiles per level: **Unlimited** (stream during gameplay)
- Vertical range: ~819 pixel rows per cycle
- Natural 64KB wrap enables infinite scrolling
- Example: 1000+ tile variety via dynamic loading

## Use Case Examples

### Horizontal Scroller (256×32 tiles)
- **Mode:** Horizontal (auto-selected)
- **Cache:** 128 tiles (16KB) at 0xC000
- **Vertical capacity:** 73 tile rows (more than needed)
- **Horizontal scrolling:** Unlimited circular buffer
- **Perfect for:** Metroid, Castlevania, Mega Man

### Vertical Shooter (24×200 tiles)
- **Mode:** Vertical (auto-selected)
- **Cache:** 204 tiles (26KB) in right side
- **Vertical capacity:** Unlimited (natural wrap)
- **Horizontal scrolling:** ±32 pixels for dodging
- **Perfect for:** Gradius, 1942, Raiden

### Small Map (16×24 tiles)
- **Mode:** Either works (prefers horizontal)
- **Cache:** Minimal (1KB sufficient)
- **Use case:** Single-screen puzzle games, battle arenas

### Incompatible (64×100 tiles)
- **Mode:** None (error)
- **Error:** "Width 64 > 20 AND height 100 > 48"
- **Solution:** Split into multiple areas with transitions

## Next Steps

1. **Implement validation logic** - Start with `retro_tilemap_validate()`
2. **Test mode selection** - Verify decision tree with various dimensions
3. **Implement CRTC configuration** - Set stride based on mode
4. **Implement cache allocation** - Horizontal top-of-VRAM, vertical right-half
5. **Implement tile upload** - Different layouts for each mode
6. **Port tile_demo** - Update to use new API
7. **Create vertical_demo** - Demonstrate 80-byte stride mode

## Testing Plan

### Unit Tests
- Validation logic with boundary conditions
- Mode selection with various dimensions
- Cache capacity calculations
- VRAM offset calculations

### Integration Tests
- Create horizontal tilemap, scroll continuously
- Create vertical tilemap, scroll continuously
- Test incompatible dimensions error handling
- Test cache overflow detection

### Performance Tests
- Measure tile upload time
- Measure update() performance
- Measure VBLANK timing
- Verify no tearing or glitches

## Documentation

All documentation has been updated to reflect the dual-architecture system:

1. **AGENTS.md** - Primary development guide
   - Comprehensive architecture explanation
   - Automatic mode selection logic
   - Usage examples for both modes
   - Validation rules and error handling

2. **tilemap.h** - API reference
   - Complete function documentation
   - Usage examples in comments
   - Error code explanations

3. **TILEMAP_IMPLEMENTATION_GUIDE.md** - Implementation details
   - Data structure designs
   - Algorithm pseudocode
   - Memory layout diagrams
   - Performance targets

## Conclusion

The dual-architecture system provides:
- **Flexibility:** Supports both horizontal and vertical scrolling
- **Simplicity:** Automatic mode selection, transparent to user
- **Safety:** Clear validation and error messages
- **Performance:** Hardware-optimized for each use case
- **Authenticity:** Uses clever VGA tricks like real DOS games

This design allows developers to focus on game logic rather than hardware constraints, while still achieving authentic 90s-era performance.
