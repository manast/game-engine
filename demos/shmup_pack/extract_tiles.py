#!/usr/bin/env python3
"""
Extract tile data from tiles.h header file and create tiles.bin.

Since we don't have the original PNG file, this script extracts the
hex values from the C header and creates a binary file with the
same format that the game expects (row-major).
"""

import re
import sys

def extract_tiles_from_header(header_path, output_path):
    """Extract tile data from C header and write binary file."""
    
    with open(header_path, 'r') as f:
        content = f.read()
    
    # Find all hex values in the data array
    hex_pattern = r'0x([0-9A-Fa-f]{2})'
    hex_values = re.findall(hex_pattern, content)
    
    # Convert to bytes
    data = bytearray(int(v, 16) for v in hex_values)
    
    print(f"Extracted {len(data)} bytes from {header_path}")
    print(f"  = {len(data) // 256} tiles × 256 bytes")
    
    # Write binary file
    with open(output_path, 'wb') as f:
        f.write(data)
    
    print(f"Written to {output_path}")
    
    # Verify first tile matches expected data
    print(f"\nFirst 16 bytes (row 0 of tile 0):")
    print("  ", " ".join(f"{b:02X}" for b in data[:16]))
    
    return data

if __name__ == "__main__":
    header_path = "assets/tiles.h"
    output_path = "assets/tiles.bin"
    
    extract_tiles_from_header(header_path, output_path)
