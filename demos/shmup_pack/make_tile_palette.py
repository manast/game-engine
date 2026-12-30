#!/usr/bin/env python3
"""Create palette for Slynyrd Ground_Tile (sci-fi platforms)."""

# Colors 0-12 based on typical sci-fi tileset
palette_rgb = [
    # 0: Transparent/black
    (0, 0, 0),
    # 1-4: Dark blue-gray shadows (dark to less dark)
    (8, 12, 16),
    (12, 16, 22),
    (18, 24, 32),
    (24, 32, 40),
    # 5: Main platform color - blue-gray metal (most used: 1780 pixels)
    (32, 42, 52),
    # 6: Slightly lighter
    (40, 50, 60),
    # 7: Light gray-blue (895 pixels - common)
    (48, 58, 68),
    # 8: Highlight (667 pixels)
    (56, 63, 63),
    # 9-12: Brighter highlights and accent colors
    (44, 54, 62),
    (52, 60, 63),
    (58, 62, 63),
    (63, 63, 63),
    # Pad to 16 colors
    (0, 0, 0),
    (0, 0, 0),
    (0, 0, 0),
]

# Write raw binary palette
with open('assets/tiles.pal', 'wb') as f:
    for r, g, b in palette_rgb:
        f.write(bytes([r, g, b]))

print('Created tiles.pal with sci-fi platform colors (16 colors)')
for i, (r, g, b) in enumerate(palette_rgb[:13]):
    print(f'  Color {i}: RGB({r},{g},{b})')
