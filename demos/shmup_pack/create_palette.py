#!/usr/bin/env python3
"""Create a proper space-themed palette for tiles."""

palette = bytearray(768)  # 256 colors * 3 bytes

# Color 0: Black (space background)
palette[0:3] = [0, 0, 2]

# Color 1: Very dark blue
palette[3:6] = [0, 0, 5]

# Color 2: Dark blue
palette[6:9] = [1, 1, 8]

# Color 3: Medium dark blue  
palette[9:12] = [2, 3, 12]

# Color 4: Blue
palette[12:15] = [4, 6, 18]

# Color 5: Medium blue
palette[15:18] = [8, 12, 24]

# Color 6: Light blue
palette[18:21] = [14, 20, 32]

# Color 7: Bright blue/cyan
palette[21:24] = [22, 30, 42]

# Color 8: Light grey (star/highlight)
palette[24:27] = [40, 42, 48]

# Color 9: Bright (star)
palette[27:30] = [55, 58, 60]

# Color 10-15: Additional bright colors
for i in range(10, 16):
    v = 40 + (i - 10) * 4
    palette[i*3:i*3+3] = [v, v, v]

with open('assets/tiles.pal', 'wb') as f:
    f.write(palette)

print('Created tiles.pal with space-themed palette')
print('First 16 colors (48 bytes):')
for i in range(16):
    r, g, b = palette[i*3:i*3+3]
    print(f'  Color {i}: RGB({r},{g},{b})')
