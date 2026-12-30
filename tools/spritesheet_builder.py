#!/usr/bin/env python3
"""
Spritesheet Builder for Mode X Engine
=====================================

Processes individual PNG sprite files and combines them into spritesheets
suitable for the Mode X converter. Handles:

1. Scanning directories for related PNG files (by naming pattern)
2. Padding sprites to 16×16-aligned sizes (centered)
3. Combining frames into horizontal spritesheets
4. Generating metadata JSON for the converter

Usage:
    python spritesheet_builder.py <input_dir> <output_dir> [options]

Examples:
    # Process all sprites in a directory
    python spritesheet_builder.py Space_Shooter_Assets_Pack/Player_Ships output/

    # Process with specific target size
    python spritesheet_builder.py Space_Shooter_Assets_Pack/Items output/ --target-size 16

    # Keep 8x8 tiles at native size
    python spritesheet_builder.py Space_Shooter_Assets_Pack/ output/ --min-size 8

    # Generate only metadata (dry run)
    python spritesheet_builder.py Space_Shooter_Assets_Pack/ output/ --dry-run
"""

import os
import sys
import json
import re
import argparse
from pathlib import Path
from collections import defaultdict
from typing import Dict, List, Tuple, Optional, NamedTuple

try:
    from PIL import Image
except ImportError:
    print("Error: Pillow library required. Install with: pip install Pillow")
    sys.exit(1)


class SpriteInfo(NamedTuple):
    """Information about a single sprite file."""
    path: Path
    width: int
    height: int
    base_name: str
    frame_index: int
    variant: str  # e.g., "L_1", "R_2", "Center", "Idle"


class SpriteGroup(NamedTuple):
    """A group of related sprites (animation frames or variants)."""
    name: str
    sprites: List[SpriteInfo]
    max_width: int
    max_height: int
    target_width: int
    target_height: int


def round_up_to_multiple(value: int, multiple: int) -> int:
    """Round up to the nearest multiple."""
    return ((value + multiple - 1) // multiple) * multiple


def parse_sprite_name(filename: str) -> Tuple[str, str, int]:
    """
    Parse a sprite filename to extract base name, variant, and frame index.
    
    Examples:
        Player_Ship_1_Center.png -> ("Player_Ship_1", "Center", 0)
        Player_Ship_1_L_1.png -> ("Player_Ship_1_L", "", 1)
        Explosion_1.png -> ("Explosion", "", 1)
        Coin_Idle_1.png -> ("Coin_Idle", "", 1)
        Air_Unit_1_Thrust_2.png -> ("Air_Unit_1_Thrust", "", 2)
        Ground_Unit_3_1.png -> ("Ground_Unit_3", "", 1)
    """
    stem = Path(filename).stem
    
    # Special case: ends with _Number
    match = re.match(r'^(.+?)_(\d+)$', stem)
    if match:
        base = match.group(1)
        num = int(match.group(2))
        return base, "", num
    
    # Special case: ends with _Variant (no number)
    # These are single-frame variants
    match = re.match(r'^(.+?)_(Center|Shadow|Piece)$', stem, re.IGNORECASE)
    if match:
        base = match.group(1)
        variant = match.group(2)
        return base, variant, 0
    
    # Fallback: use whole name as base
    return stem, "", 0


def scan_directory(directory: Path, group_variants: bool = True) -> Dict[str, List[SpriteInfo]]:
    """
    Scan a directory for PNG files and group them by base name.
    
    Args:
        directory: Directory to scan
        group_variants: If True, group variants like _L_1, _R_1 together
    
    Returns a dictionary mapping base names to lists of SpriteInfo.
    """
    groups: Dict[str, List[SpriteInfo]] = defaultdict(list)
    
    for png_file in sorted(directory.glob("*.png")):
        try:
            with Image.open(png_file) as img:
                width, height = img.size
        except Exception as e:
            print(f"Warning: Could not read {png_file}: {e}")
            continue
        
        base_name, variant, frame_index = parse_sprite_name(png_file.name)
        
        sprite_info = SpriteInfo(
            path=png_file,
            width=width,
            height=height,
            base_name=base_name,
            frame_index=frame_index,
            variant=variant
        )
        
        # Use base_name as group key (variants with same base go together)
        # But if variant is specified, create separate group
        if variant and not group_variants:
            group_key = f"{base_name}_{variant}"
        else:
            group_key = base_name
            
        groups[group_key].append(sprite_info)
    
    # Sort each group by frame index
    for key in groups:
        groups[key].sort(key=lambda s: (s.variant, s.frame_index))
    
    return dict(groups)


def calculate_target_size(width: int, height: int, 
                          min_size: int = 16, 
                          force_size: Optional[int] = None,
                          alignment: int = 16) -> Tuple[int, int]:
    """
    Calculate the target size for a sprite, rounded up to alignment boundary.
    
    Args:
        width: Original width
        height: Original height
        min_size: Minimum dimension (default 16, use 8 for tiles)
        force_size: Force specific size (e.g., 16 or 32)
        alignment: Alignment boundary (default 16)
    
    Returns:
        (target_width, target_height) rounded to alignment boundaries
    """
    if force_size:
        return force_size, force_size
    
    # For sizes at or below min_size, use min_size
    if width <= min_size and height <= min_size:
        # Keep native size if it's already aligned
        if width % alignment == 0 and height % alignment == 0:
            return width, height
        return min_size, min_size
    
    target_w = max(min_size, round_up_to_multiple(width, alignment))
    target_h = max(min_size, round_up_to_multiple(height, alignment))
    
    return target_w, target_h


def create_sprite_group(name: str, sprites: List[SpriteInfo], 
                        force_size: Optional[int] = None,
                        min_size: int = 16,
                        alignment: int = 16) -> SpriteGroup:
    """
    Create a SpriteGroup with calculated target dimensions.
    """
    max_width = max(s.width for s in sprites)
    max_height = max(s.height for s in sprites)
    
    target_w, target_h = calculate_target_size(
        max_width, max_height, 
        min_size=min_size,
        force_size=force_size,
        alignment=alignment
    )
    
    return SpriteGroup(
        name=name,
        sprites=sprites,
        max_width=max_width,
        max_height=max_height,
        target_width=target_w,
        target_height=target_h
    )


def pad_and_center_sprite(img: Image.Image, 
                          target_width: int, 
                          target_height: int) -> Image.Image:
    """
    Pad a sprite image to target dimensions, centering the original.
    
    Uses transparent padding (alpha=0).
    """
    if img.width == target_width and img.height == target_height:
        return img.copy()
    
    # Create new transparent image
    result = Image.new('RGBA', (target_width, target_height), (0, 0, 0, 0))
    
    # Calculate centering offset
    x_offset = (target_width - img.width) // 2
    y_offset = (target_height - img.height) // 2
    
    # Ensure image is RGBA
    if img.mode != 'RGBA':
        img = img.convert('RGBA')
    
    # Paste original centered
    result.paste(img, (x_offset, y_offset))
    
    return result


def build_horizontal_spritesheet(group: SpriteGroup) -> Image.Image:
    """
    Build a horizontal spritesheet from a sprite group.
    
    All frames are placed horizontally, padded to uniform size.
    """
    num_frames = len(group.sprites)
    sheet_width = group.target_width * num_frames
    sheet_height = group.target_height
    
    # Create spritesheet canvas
    sheet = Image.new('RGBA', (sheet_width, sheet_height), (0, 0, 0, 0))
    
    for i, sprite_info in enumerate(group.sprites):
        with Image.open(sprite_info.path) as img:
            padded = pad_and_center_sprite(img, group.target_width, group.target_height)
            x_pos = i * group.target_width
            sheet.paste(padded, (x_pos, 0))
    
    return sheet


def build_grid_spritesheet(group: SpriteGroup, 
                           columns: int = 8) -> Tuple[Image.Image, int, int]:
    """
    Build a grid spritesheet from a sprite group.
    
    Returns (image, columns, rows).
    """
    num_frames = len(group.sprites)
    cols = min(columns, num_frames)
    rows = (num_frames + cols - 1) // cols
    
    sheet_width = group.target_width * cols
    sheet_height = group.target_height * rows
    
    sheet = Image.new('RGBA', (sheet_width, sheet_height), (0, 0, 0, 0))
    
    for i, sprite_info in enumerate(group.sprites):
        with Image.open(sprite_info.path) as img:
            padded = pad_and_center_sprite(img, group.target_width, group.target_height)
            col = i % cols
            row = i // cols
            x_pos = col * group.target_width
            y_pos = row * group.target_height
            sheet.paste(padded, (x_pos, y_pos))
    
    return sheet, cols, rows


def generate_metadata(groups: List[Tuple[str, SpriteGroup]], 
                      output_dir: Path,
                      layout: str = "horizontal") -> dict:
    """
    Generate metadata JSON for all sprite groups.
    """
    metadata = {
        "version": "1.0",
        "generator": "spritesheet_builder.py",
        "layout": layout,
        "spritesheets": []
    }
    
    for rel_dir, group in groups:
        sheet_info = {
            "name": group.name,
            "directory": str(rel_dir) if rel_dir else "",
            "filename": f"{group.name}.png",
            "frame_width": group.target_width,
            "frame_height": group.target_height,
            "frame_count": len(group.sprites),
            "original_size": {
                "width": group.max_width,
                "height": group.max_height
            },
            "composite_parts": calculate_composite_parts(group.target_width, group.target_height),
            "frames": []
        }
        
        for i, sprite in enumerate(group.sprites):
            frame_info = {
                "index": i,
                "source": sprite.path.name,
                "variant": sprite.variant,
                "original_frame": sprite.frame_index
            }
            sheet_info["frames"].append(frame_info)
        
        metadata["spritesheets"].append(sheet_info)
    
    return metadata


def calculate_composite_parts(width: int, height: int) -> dict:
    """
    Calculate how many 16×16 parts a sprite needs for composite rendering.
    """
    cols = (width + 15) // 16
    rows = (height + 15) // 16
    return {
        "cols": cols,
        "rows": rows,
        "total": cols * rows,
        "layout": f"{cols}x{rows}"
    }


def process_directory(input_dir: Path, 
                      output_dir: Path,
                      force_size: Optional[int] = None,
                      min_size: int = 16,
                      alignment: int = 16,
                      layout: str = "horizontal",
                      columns: int = 8,
                      dry_run: bool = False,
                      recursive: bool = True,
                      group_variants: bool = True) -> dict:
    """
    Process all sprites in a directory tree.
    
    Args:
        input_dir: Source directory with PNG files
        output_dir: Destination for spritesheets
        force_size: Force all sprites to specific size (e.g., 16, 32)
        min_size: Minimum sprite dimension (8 for tiles, 16 for sprites)
        alignment: Alignment boundary (8 or 16)
        layout: "horizontal" or "grid"
        columns: Number of columns for grid layout
        dry_run: If True, only analyze without creating files
        recursive: Process subdirectories
        group_variants: Group variants (L, R, etc) together
    
    Returns:
        Summary statistics and metadata
    """
    all_groups: List[Tuple[str, SpriteGroup]] = []
    
    # Find all directories to process
    dirs_to_process = [input_dir]
    if recursive:
        dirs_to_process.extend([d for d in input_dir.rglob("*") if d.is_dir()])
    
    for directory in dirs_to_process:
        sprite_dict = scan_directory(directory, group_variants)
        
        if not sprite_dict:
            continue
        
        # Calculate relative path for output organization
        try:
            rel_path = directory.relative_to(input_dir)
        except ValueError:
            rel_path = Path("")
        
        # Detect if this is a tile directory (use 8x8 alignment)
        is_tile_dir = "tile" in directory.name.lower() or "8x8" in directory.name.lower()
        dir_min_size = 8 if is_tile_dir else min_size
        dir_alignment = 8 if is_tile_dir else alignment
        
        for name, sprites in sprite_dict.items():
            group = create_sprite_group(
                name, sprites, 
                force_size=force_size,
                min_size=dir_min_size,
                alignment=dir_alignment
            )
            all_groups.append((str(rel_path) if str(rel_path) != "." else "", group))
            
            # Determine output subdirectory
            if rel_path and str(rel_path) != ".":
                group_output_dir = output_dir / rel_path
            else:
                group_output_dir = output_dir
            
            if not dry_run:
                group_output_dir.mkdir(parents=True, exist_ok=True)
                
                # Build spritesheet
                if layout == "horizontal":
                    sheet = build_horizontal_spritesheet(group)
                else:
                    sheet, _, _ = build_grid_spritesheet(group, columns)
                
                # Save spritesheet
                output_path = group_output_dir / f"{group.name}.png"
                sheet.save(output_path, "PNG")
                print(f"Created: {output_path} ({group.target_width}x{group.target_height}, "
                      f"{len(group.sprites)} frames)")
    
    # Generate metadata
    metadata = generate_metadata(all_groups, output_dir, layout)
    
    if not dry_run:
        metadata_path = output_dir / "spritesheets.json"
        with open(metadata_path, 'w') as f:
            json.dump(metadata, f, indent=2)
        print(f"\nMetadata saved to: {metadata_path}")
    
    return metadata


def print_analysis(metadata: dict, verbose: bool = False):
    """Print analysis summary."""
    print("\n" + "=" * 70)
    print("SPRITE ANALYSIS SUMMARY")
    print("=" * 70)
    
    total_frames = 0
    size_groups: Dict[str, List[dict]] = defaultdict(list)
    
    for sheet in metadata["spritesheets"]:
        size_key = f"{sheet['frame_width']}x{sheet['frame_height']}"
        size_groups[size_key].append(sheet)
        total_frames += sheet['frame_count']
        
        if verbose:
            print(f"\n{sheet['name']}:")
            if sheet['directory']:
                print(f"  Directory: {sheet['directory']}")
            print(f"  Original: {sheet['original_size']['width']}x{sheet['original_size']['height']}")
            print(f"  Padded to: {sheet['frame_width']}x{sheet['frame_height']}")
            print(f"  Frames: {sheet['frame_count']}")
            comp = sheet['composite_parts']
            if comp['total'] > 1:
                print(f"  Composite: {comp['layout']} = {comp['total']} parts (16x16 each)")
    
    print("\n" + "-" * 70)
    print("SIZE DISTRIBUTION:")
    print("-" * 70)
    print(f"{'Size':<12} {'Count':<8} {'Frames':<8} {'Composite':<12} Spritesheets")
    print("-" * 70)
    
    for size in sorted(size_groups.keys(), key=lambda s: (int(s.split('x')[0]), int(s.split('x')[1]))):
        sheets = size_groups[size]
        frame_count = sum(s['frame_count'] for s in sheets)
        comp = sheets[0]['composite_parts']
        comp_str = f"{comp['layout']} ({comp['total']} parts)" if comp['total'] > 1 else "single"
        names = [s['name'] for s in sheets[:3]]
        more = f"... +{len(sheets)-3}" if len(sheets) > 3 else ""
        print(f"{size:<12} {len(sheets):<8} {frame_count:<8} {comp_str:<12} {', '.join(names)}{more}")
    
    print("-" * 70)
    print(f"\nTotal: {len(metadata['spritesheets'])} spritesheets, {total_frames} frames")
    
    # Mode X specific info
    print("\n" + "=" * 70)
    print("MODE X ENGINE COMPATIBILITY")
    print("=" * 70)
    
    compatible_16 = [s for s in metadata['spritesheets'] if s['frame_width'] == 16 and s['frame_height'] == 16]
    compatible_8 = [s for s in metadata['spritesheets'] if s['frame_width'] == 8 and s['frame_height'] == 8]
    composite = [s for s in metadata['spritesheets'] if s['composite_parts']['total'] > 1]
    oversized = [s for s in metadata['spritesheets'] if s['frame_width'] > 64 or s['frame_height'] > 64]
    
    print(f"  Native 8x8 tiles: {len(compatible_8)}")
    print(f"  Native 16x16 sprites: {len(compatible_16)}")
    print(f"  Composite sprites (need retro_composite_actor): {len(composite)}")
    if oversized:
        print(f"  Oversized (>64px, may need special handling): {len(oversized)}")
        for s in oversized:
            print(f"    - {s['name']}: {s['frame_width']}x{s['frame_height']}")


def main():
    parser = argparse.ArgumentParser(
        description="Build spritesheets from individual PNG files for Mode X engine",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
  %(prog)s Space_Shooter_Assets_Pack/Player_Ships output/
  %(prog)s Space_Shooter_Assets_Pack/ output/ --recursive
  %(prog)s Space_Shooter_Assets_Pack/Items output/ --target-size 16
  %(prog)s Space_Shooter_Assets_Pack/ output/ --dry-run --analyze
  %(prog)s Space_Shooter_Assets_Pack/Environment/8x8_Tiles output/ --min-size 8
        """
    )
    
    parser.add_argument("input_dir", type=Path,
                        help="Input directory containing PNG files")
    parser.add_argument("output_dir", type=Path,
                        help="Output directory for spritesheets")
    
    parser.add_argument("--target-size", type=int, metavar="N",
                        help="Force all sprites to NxN size (e.g., 16, 32)")
    parser.add_argument("--min-size", type=int, default=16,
                        help="Minimum sprite dimension (default: 16, use 8 for tiles)")
    parser.add_argument("--alignment", type=int, default=16,
                        help="Size alignment boundary (default: 16)")
    parser.add_argument("--layout", choices=["horizontal", "grid"], default="horizontal",
                        help="Spritesheet layout (default: horizontal)")
    parser.add_argument("--columns", type=int, default=8,
                        help="Columns for grid layout (default: 8)")
    parser.add_argument("--no-recursive", action="store_true",
                        help="Don't process subdirectories")
    parser.add_argument("--no-group-variants", action="store_true",
                        help="Don't group variants (L, R, Center) together")
    parser.add_argument("--dry-run", action="store_true",
                        help="Analyze only, don't create files")
    parser.add_argument("--analyze", "-a", action="store_true",
                        help="Print detailed analysis")
    parser.add_argument("--verbose", "-v", action="store_true",
                        help="Verbose output (show each spritesheet)")
    
    args = parser.parse_args()
    
    if not args.input_dir.exists():
        print(f"Error: Input directory does not exist: {args.input_dir}")
        sys.exit(1)
    
    print(f"Processing: {args.input_dir}")
    print(f"Output to: {args.output_dir}")
    if args.target_size:
        print(f"Forcing size: {args.target_size}x{args.target_size}")
    print()
    
    metadata = process_directory(
        input_dir=args.input_dir,
        output_dir=args.output_dir,
        force_size=args.target_size,
        min_size=args.min_size,
        alignment=args.alignment,
        layout=args.layout,
        columns=args.columns,
        dry_run=args.dry_run,
        recursive=not args.no_recursive,
        group_variants=not args.no_group_variants
    )
    
    if args.analyze or args.dry_run:
        print_analysis(metadata, verbose=args.verbose)
    
    if args.dry_run:
        print("\n[DRY RUN - No files created]")


if __name__ == "__main__":
    main()
