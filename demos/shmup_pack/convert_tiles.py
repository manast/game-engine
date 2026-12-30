#!/usr/bin/env python3
"""Convert tiles.bin from planar format to row-major format."""

import shutil

# Read planar format tiles.bin
with open('assets/tiles.bin', 'rb') as f:
    data = f.read()

num_tiles = len(data) // 256
print(f'Converting {num_tiles} tiles from planar to row-major format')

output = bytearray()

for tile_idx in range(num_tiles):
    tile_start = tile_idx * 256
    tile_data = data[tile_start:tile_start + 256]
    
    # Convert from planar (plane*64 + row*4 + byte_col) to row-major (row*16 + col)
    new_tile = bytearray(256)
    for row in range(16):
        for col in range(16):
            plane = col % 4
            byte_col = col // 4
            planar_offset = plane * 64 + row * 4 + byte_col
            rowmajor_offset = row * 16 + col
            new_tile[rowmajor_offset] = tile_data[planar_offset]
    
    output.extend(new_tile)

# Backup original and write new
shutil.copy('assets/tiles.bin', 'assets/tiles.bin.planar')
with open('assets/tiles.bin', 'wb') as f:
    f.write(output)

print(f'Converted {num_tiles} tiles, saved backup to tiles.bin.planar')
