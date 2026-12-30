#!/usr/bin/env python3
"""
Generate test PNG images for png2modex converter testing.

Creates sample indexed PNG files for tiles and sprites.
"""

import sys
try:
    from PIL import Image
except ImportError:
    print("Error: Pillow required. Install with: pip install Pillow")
    sys.exit(1)


def create_test_palette():
    """Create a standard 256-color test palette."""
    palette = []
    
    # Color 0: Transparent (magenta for visibility)
    palette.extend([255, 0, 255])
    
    # Colors 1-15: Basic colors
    basic = [
        (0, 0, 0),       # 1: Black
        (255, 255, 255), # 2: White
        (255, 0, 0),     # 3: Red
        (0, 255, 0),     # 4: Green
        (0, 0, 255),     # 5: Blue
        (255, 255, 0),   # 6: Yellow
        (255, 0, 255),   # 7: Magenta (non-transparent)
        (0, 255, 255),   # 8: Cyan
        (128, 128, 128), # 9: Gray
        (128, 0, 0),     # 10: Dark Red
        (0, 128, 0),     # 11: Dark Green
        (0, 0, 128),     # 12: Dark Blue
        (255, 128, 0),   # 13: Orange
        (128, 0, 255),   # 14: Purple
        (0, 128, 255),   # 15: Light Blue
    ]
    for r, g, b in basic:
        palette.extend([r, g, b])
    
    # Fill remaining colors with grayscale ramp
    for i in range(16, 256):
        v = (i - 16) % 240
        palette.extend([v, v, v])
    
    return palette


def create_16x16_sprite():
    """Create a test 16x16 sprite with transparency."""
    img = Image.new('P', (16, 16))
    img.putpalette(create_test_palette())
    
    pixels = img.load()
    
    # Fill with transparent
    for y in range(16):
        for x in range(16):
            pixels[x, y] = 0  # Transparent
    
    # Draw a simple character (stick figure-ish)
    # Head
    for y in range(2, 6):
        for x in range(5, 11):
            if (x - 8)**2 + (y - 4)**2 <= 9:
                pixels[x, y] = 2  # White
    
    # Body
    for y in range(6, 12):
        pixels[7, y] = 2
        pixels[8, y] = 2
    
    # Arms
    for x in range(4, 12):
        pixels[x, 8] = 2
    
    # Legs
    for y in range(12, 16):
        pixels[6, y] = 2
        pixels[9, y] = 2
    
    return img


def create_16x16_sprite_rgba():
    """Create a test 16x16 sprite as RGBA with alpha channel transparency."""
    img = Image.new('RGBA', (16, 16), (0, 0, 0, 0))  # Fully transparent
    
    pixels = img.load()
    
    # Draw a simple character (stick figure-ish) with full opacity
    # Head - white circle
    for y in range(2, 6):
        for x in range(5, 11):
            if (x - 8)**2 + (y - 4)**2 <= 9:
                pixels[x, y] = (255, 255, 255, 255)  # White, fully opaque
    
    # Body - blue
    for y in range(6, 12):
        pixels[7, y] = (0, 0, 255, 255)  # Blue
        pixels[8, y] = (0, 0, 255, 255)
    
    # Arms - red
    for x in range(4, 12):
        pixels[x, 8] = (255, 0, 0, 255)  # Red
    
    # Legs - green
    for y in range(12, 16):
        pixels[6, y] = (0, 255, 0, 255)  # Green
        pixels[9, y] = (0, 255, 0, 255)
    
    # Add some semi-transparent glow around the head
    for y in range(1, 7):
        for x in range(4, 12):
            if pixels[x, y][3] == 0:  # Only if currently transparent
                dist = ((x - 8)**2 + (y - 4)**2) ** 0.5
                if dist < 5:
                    alpha = int(max(0, 128 - dist * 25))
                    if alpha > 0:
                        pixels[x, y] = (200, 200, 255, alpha)  # Light blue glow
    
    return img


def create_16x16_tile():
    """Create a test 16x16 opaque tile (brick pattern)."""
    img = Image.new('P', (16, 16))
    img.putpalette(create_test_palette())
    
    pixels = img.load()
    
    # Brick background
    for y in range(16):
        for x in range(16):
            pixels[x, y] = 10  # Dark red (brick)
    
    # Mortar lines (horizontal)
    for x in range(16):
        pixels[x, 0] = 9   # Gray
        pixels[x, 7] = 9
        pixels[x, 15] = 9
    
    # Mortar lines (vertical, offset)
    for y in range(1, 7):
        pixels[0, y] = 9
        pixels[8, y] = 9
    for y in range(8, 15):
        pixels[4, y] = 9
        pixels[12, y] = 9
    
    return img


def create_sprite_sheet(cols=4, rows=2):
    """Create a test sprite sheet with multiple frames."""
    size = 16
    img = Image.new('P', (cols * size, rows * size))
    img.putpalette(create_test_palette())
    
    pixels = img.load()
    
    # Fill with transparent
    for y in range(rows * size):
        for x in range(cols * size):
            pixels[x, y] = 0
    
    # Create animation frames (simple ball in different positions)
    frame = 0
    for row in range(rows):
        for col in range(cols):
            # Ball position varies per frame
            bx = 8 + (frame % 4) - 2
            by = 8 + (frame // 4) - 1
            
            # Draw ball
            for y in range(size):
                for x in range(size):
                    px = col * size + x
                    py = row * size + y
                    
                    dx = x - bx
                    dy = y - by
                    dist = dx*dx + dy*dy
                    
                    if dist < 16:
                        pixels[px, py] = 3 + (frame % 6)  # Different colors
                    elif dist < 25:
                        pixels[px, py] = 1  # Black outline
            
            frame += 1
    
    return img


def create_tile_sheet(cols=4, rows=4):
    """Create a test tile sheet."""
    size = 16
    img = Image.new('P', (cols * size, rows * size))
    img.putpalette(create_test_palette())
    
    pixels = img.load()
    
    tile = 0
    for row in range(rows):
        for col in range(cols):
            # Different patterns per tile
            base_color = (tile % 8) + 3
            
            for y in range(size):
                for x in range(size):
                    px = col * size + x
                    py = row * size + y
                    
                    # Checkerboard variants
                    if tile < 4:
                        if (x + y) % 2 == 0:
                            pixels[px, py] = base_color
                        else:
                            pixels[px, py] = base_color + 1
                    # Striped
                    elif tile < 8:
                        if x % 4 == 0:
                            pixels[px, py] = 9
                        else:
                            pixels[px, py] = base_color
                    # Solid with border
                    elif tile < 12:
                        if x == 0 or x == 15 or y == 0 or y == 15:
                            pixels[px, py] = 1
                        else:
                            pixels[px, py] = base_color
                    # Gradient
                    else:
                        pixels[px, py] = (x + y) % 16 + 1
            
            tile += 1
    
    return img


def main():
    print("Generating test images...")
    
    # Single sprite (indexed with color 0 = transparent)
    sprite = create_16x16_sprite()
    sprite.save('test_sprite.png')
    print("  Created: test_sprite.png (16x16 indexed sprite, color 0 = transparent)")
    
    # Single sprite (RGBA with alpha channel)
    sprite_rgba = create_16x16_sprite_rgba()
    sprite_rgba.save('test_sprite_rgba.png')
    print("  Created: test_sprite_rgba.png (16x16 RGBA sprite with alpha channel)")
    
    # Single tile
    tile = create_16x16_tile()
    tile.save('test_tile.png')
    print("  Created: test_tile.png (16x16 tile)")
    
    # Sprite sheet
    sheet = create_sprite_sheet(4, 2)
    sheet.save('test_sprite_sheet.png')
    print("  Created: test_sprite_sheet.png (4x2 sprite sheet)")
    
    # Tile sheet
    tiles = create_tile_sheet(4, 4)
    tiles.save('test_tile_sheet.png')
    print("  Created: test_tile_sheet.png (4x4 tile sheet)")
    
    print("\nTest commands:")
    print("  python png2modex.py test_sprite.png test_sprite.bin --type sprite -v")
    print("  python png2modex.py test_sprite_rgba.png test_rgba.bin --type sprite -v  # Uses alpha!")
    print("  python png2modex.py test_tile.png test_tile.bin --type tile -v")
    print("  python png2modex.py test_sprite_sheet.png sprites.bin --type sprite --sheet -v")
    print("  python png2modex.py test_tile_sheet.png tiles.bin --type tile --sheet -v")
    print("  python png2modex.py test_sprite.png sprite.bin --type sprite --header sprite.h --palette sprite.pal")


if __name__ == '__main__':
    main()