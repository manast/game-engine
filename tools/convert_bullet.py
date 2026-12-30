#!/usr/bin/env python3
"""Convert Blue_Ball.png to planar format bullet.bin"""
from PIL import Image
import os

# The player palette - same as used by ship
PLAYER_PALETTE = [
    (0, 0, 0),        # 0: Transparent
    (0, 0, 0),        # 1: Black
    (64, 64, 96),     # 2: Dark blue
    (96, 96, 128),    # 3: Medium blue  
    (128, 128, 160),  # 4: Light blue
    (160, 160, 192),  # 5: Lighter blue
    (192, 192, 224),  # 6: Very light blue
    (224, 224, 255),  # 7: Near white
    (255, 255, 255),  # 8: White
    (255, 200, 100),  # 9: Yellow (flame)
    (255, 128, 64),   # 10: Orange (flame)
    (255, 64, 32),    # 11: Red-orange (flame)
    (200, 32, 32),    # 12: Dark red (flame)
    (128, 0, 0),      # 13: Very dark red
    (192, 192, 192),  # 14: Light gray
    (96, 96, 96),     # 15: Dark gray
]

def find_closest_color(rgb, palette):
    best_idx = 0
    best_dist = float('inf')
    for i, pal_rgb in enumerate(palette):
        dist = sum((a-b)**2 for a, b in zip(rgb, pal_rgb))
        if dist < best_dist:
            best_dist = dist
            best_idx = i
    return best_idx

def main():
    # Load Blue_Ball and extract first 16x16 frame
    img = Image.open('tools/output_spritesheets/Projectiles_Effects/Blue_Ball.png').convert('RGBA')
    frame = img.crop((0, 0, 16, 16))  # First frame
    print(f'Extracted frame: {frame.size}')

    # Convert to indexed palette
    indexed = []
    for y in range(16):
        for x in range(16):
            r, g, b, a = frame.getpixel((x, y))
            if a < 128:
                indexed.append(0)  # Transparent
            else:
                idx = find_closest_color((r, g, b), PLAYER_PALETTE)
                indexed.append(idx)

    # Convert to planar format: [plane0:64][plane1:64][plane2:64][plane3:64]
    # Based on convert_planar_to_strided inverse:
    #   plane = col % 4
    #   byte_col = col / 4
    #   in_plane = row * 4 + byte_col
    #   j = plane * 64 + in_plane
    output = bytearray(256)

    for row in range(16):
        for col in range(16):
            pixel = indexed[row * 16 + col]
            plane = col % 4
            byte_col = col // 4
            in_plane = row * 4 + byte_col
            j = plane * 64 + in_plane
            output[j] = pixel

    # Write output
    os.makedirs('demos/shmup_pack/assets', exist_ok=True)
    with open('demos/shmup_pack/assets/bullet.bin', 'wb') as f:
        f.write(output)
    print(f'Written bullet.bin: {len(output)} bytes')

    # Copy to build assets
    os.makedirs('build/bin/ASSETS', exist_ok=True)
    with open('build/bin/ASSETS/BULLET.BIN', 'wb') as f:
        f.write(output)
    print('Copied to build/bin/ASSETS/BULLET.BIN')

    # Verify by showing non-zero pixels
    print('\nNon-zero indexed pixels:')
    for row in range(16):
        for col in range(16):
            if indexed[row * 16 + col] > 0:
                print(f'  ({col},{row}): index {indexed[row * 16 + col]}')

if __name__ == '__main__':
    main()
