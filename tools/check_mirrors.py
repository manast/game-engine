#!/usr/bin/env python3
"""Check if L/R sprite variants are mirrors of each other."""

from PIL import Image
import numpy as np
from pathlib import Path

def compare_mirror(left_path, right_path, threshold=5):
    """
    Compare two images to see if one is a horizontal mirror of the other.
    
    Returns (is_mirror, difference_percentage)
    """
    l = Image.open(left_path).convert('RGBA')
    r = Image.open(right_path).convert('RGBA')
    
    if l.size != r.size:
        return False, 100.0
    
    r_flipped = r.transpose(Image.FLIP_LEFT_RIGHT)
    
    # Use numpy for comparison
    l_arr = np.array(l)
    r_arr = np.array(r_flipped)
    
    # Check alpha channel to focus on visible pixels only
    l_visible = l_arr[:,:,3] > 0
    r_visible = r_arr[:,:,3] > 0
    visible = l_visible | r_visible
    
    # Compare only visible pixels
    if visible.sum() > 0:
        diff = np.abs(l_arr.astype(int) - r_arr.astype(int))
        # Significant difference if any channel differs by >10
        significant_diff = (diff[:,:,:3].max(axis=2) > 10) & visible
        pct = 100 * significant_diff.sum() / visible.sum()
    else:
        pct = 0
    
    return pct < threshold, pct


def find_lr_pairs(directory):
    """Find all L/R sprite pairs in a directory."""
    dir_path = Path(directory)
    pairs = []
    
    # Find all files with _L_ or _L. in name
    for l_file in dir_path.glob("*_L_*.png"):
        # Try to find matching R file
        r_file = Path(str(l_file).replace("_L_", "_R_"))
        if r_file.exists():
            pairs.append((l_file, r_file))
    
    # Also check for _L. pattern (no number after)
    for l_file in dir_path.glob("*_L.png"):
        r_file = Path(str(l_file).replace("_L.", "_R."))
        if r_file.exists():
            pairs.append((l_file, r_file))
    
    return pairs


def main():
    import sys
    
    if len(sys.argv) < 2:
        directory = "Space_Shooter_Assets_Pack/Player_Ships"
    else:
        directory = sys.argv[1]
    
    print(f"Scanning: {directory}")
    print("=" * 70)
    
    pairs = find_lr_pairs(directory)
    
    if not pairs:
        print("No L/R pairs found")
        return
    
    mirrors = []
    unique = []
    
    for l_path, r_path in pairs:
        is_mirror, diff_pct = compare_mirror(l_path, r_path)
        
        status = "MIRROR" if is_mirror else "UNIQUE"
        print(f"{l_path.name} <-> {r_path.name}: {diff_pct:.1f}% diff -> {status}")
        
        if is_mirror:
            mirrors.append((l_path, r_path))
        else:
            unique.append((l_path, r_path, diff_pct))
    
    print()
    print("=" * 70)
    print(f"Summary: {len(mirrors)} mirror pairs, {len(unique)} unique pairs")
    
    if mirrors:
        print("\nMirror pairs (can use engine's mirror blitter):")
        for l, r in mirrors:
            print(f"  - Keep {r.name}, mirror for {l.name}")
    
    if unique:
        print("\nUnique pairs (need both sprites):")
        for l, r, diff in unique:
            print(f"  - {l.name} / {r.name} ({diff:.1f}% different)")


if __name__ == "__main__":
    main()
