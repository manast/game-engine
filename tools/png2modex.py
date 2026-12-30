#!/usr/bin/env python3
"""
PNG to Mode X Asset Converter

Converts PNG images containing tiles and sprites into binary formats
suitable for the Mode X game engine.

Usage:
    python png2modex.py <input.png> <output.bin> [options]

Options:
    --type          Asset type: tile, sprite, sprite-mirror (default: sprite)
    --tile-size     Tile/sprite size: 8 or 16 (default: 16)
    --frame-size    Frame size for composite sprites: 16, 32, 48 (default: same as tile-size)
    --transparent   Transparent color index (default: 0)
    --palette       Output palette file (.pal)
    --header        Generate C header file (.h)
    --storage       Storage mode: packed or strided (default: packed)
    --stride        Screen stride for strided mode (default: 256)
    --sheet         Treat as sprite sheet (multiple assets)
    --cols          Number of columns in sheet (auto-detect if omitted)
    --rows          Number of rows in sheet (auto-detect if omitted)
    --sprite-format Format: masked (320B, with mask) or color0 (256B, color 0 = transparent)
    --palette-slot  Palette slot: offset,size (e.g., "32,16" for 16 colors starting at 32)

Output Formats:
    Tiles:   256 bytes per 16x16 tile (planar, organized by plane)
    Sprites (masked):  320 bytes per 16x16 sprite (interleaved mask + pixels)
    Sprites (color0):  256 bytes per 16x16 sprite (planar, color 0 = transparent)
    
Examples:
    # Convert single 16x16 sprite
    python png2modex.py player.png player.bin --type sprite
    
    # Convert sprite sheet with 4 columns
    python png2modex.py enemies.png enemies.bin --type sprite --sheet --cols 4
    
    # Convert 32x32 sprites (split into 16x16 quadrants)
    python png2modex.py ship.png ship.bin --type sprite --frame-size 32 --sheet
    
    # Use color 0 transparency (20% smaller sprites)
    python png2modex.py player.png player.bin --type sprite --sprite-format color0
    
    # Assign to palette slot (offset 32, 16 colors)
    python png2modex.py player.png player.bin --type sprite --palette-slot 32,16
    
    # Convert tileset (8x8 tiles)
    python png2modex.py tiles.png tiles.bin --type tile --tile-size 8 --sheet
    
    # Generate C header with data
    python png2modex.py player.png player.bin --header player.h

Author: PNG to Mode X Converter for Retro Game Engine
"""

import argparse
import sys
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print("Error: Pillow library required. Install with: pip install Pillow")
    sys.exit(1)


class ModeXConverter:
    """Converts indexed PNG images to Mode X binary formats."""
    
    def __init__(self, tile_size=16, frame_size=None, transparent=0, storage='packed', 
                 stride=256, sprite_format='masked', palette_slot=None, max_colors=256,
                 dither=False):
        self.tile_size = tile_size
        self.frame_size = frame_size if frame_size else tile_size
        self.transparent = transparent
        self.storage = storage
        self.stride = stride
        self.sprite_format = sprite_format  # 'masked' or 'color0'
        self.palette_slot = palette_slot  # (offset, size) or None
        self.max_colors = max_colors  # Maximum colors for quantization
        self.dither = dither  # Enable dithering during quantization
        self.use_alpha = False  # Set by load_image if alpha channel present
        self.alpha_data = None  # Alpha channel data (if present)
        self.master_palette = None  # Optional master palette for consistent colors
        
    def load_master_palette(self, path):
        """Load a master palette from file.
        
        Supported formats:
        - .pal: Raw 768-byte binary (256 colors × 3 RGB, 6-bit VGA values 0-63)
        - .png: Extract palette from an indexed PNG
        - .gpl: GIMP palette format
        - .act: Adobe Color Table (768 bytes, 8-bit RGB)
        """
        ext = Path(path).suffix.lower()
        
        if ext == '.pal':
            # Raw VGA palette (6-bit values)
            with open(path, 'rb') as f:
                data = f.read(768)
            # Convert 6-bit VGA to 8-bit RGB
            palette = []
            for i in range(256):
                r = (data[i * 3] & 0x3F) << 2
                g = (data[i * 3 + 1] & 0x3F) << 2
                b = (data[i * 3 + 2] & 0x3F) << 2
                palette.extend([r, g, b])
            self.master_palette = palette
            
        elif ext == '.act':
            # Adobe Color Table (8-bit values)
            with open(path, 'rb') as f:
                data = f.read(768)
            self.master_palette = list(data)
            
        elif ext == '.png':
            # Extract palette from indexed PNG
            pal_img = Image.open(path)
            if pal_img.mode != 'P':
                raise ValueError(f"Palette PNG must be indexed color, got {pal_img.mode}")
            self.master_palette = pal_img.getpalette()
            
        elif ext == '.gpl':
            # GIMP palette format
            palette = [0] * 768
            with open(path, 'r') as f:
                color_idx = 0
                for line in f:
                    line = line.strip()
                    if not line or line.startswith('#') or line.startswith('GIMP') or line.startswith('Name:') or line.startswith('Columns:'):
                        continue
                    parts = line.split()
                    if len(parts) >= 3:
                        try:
                            r, g, b = int(parts[0]), int(parts[1]), int(parts[2])
                            palette[color_idx * 3] = r
                            palette[color_idx * 3 + 1] = g
                            palette[color_idx * 3 + 2] = b
                            color_idx += 1
                            if color_idx >= 256:
                                break
                        except ValueError:
                            continue
            self.master_palette = palette
        else:
            raise ValueError(f"Unknown palette format: {ext}")
        
        print(f"Loaded master palette: {path}")
    
    def remap_pixel(self, pixel):
        """Remap a pixel index to the assigned palette slot.
        
        If palette_slot is set, remaps non-transparent pixels:
        - 0 stays 0 (transparent)
        - 1 -> offset + 1
        - 2 -> offset + 2
        - etc.
        """
        if self.palette_slot is None:
            return pixel
        
        offset, size = self.palette_slot
        
        if pixel == 0:
            return 0  # Transparent always stays 0
        
        if pixel >= size:
            print(f"Warning: pixel index {pixel} exceeds slot size {size}")
            return offset + (pixel % (size - 1)) + 1
        
        return offset + pixel
        
    def load_image(self, path):
        """Load and validate a PNG image.
        
        Handles both indexed PNGs and RGBA PNGs with alpha transparency.
        For RGBA images, the alpha channel is preserved for mask generation.
        If a master palette is loaded, RGBA images are quantized to it.
        """
        img = Image.open(path)
        alpha_img = None
        
        # Check for alpha channel BEFORE converting
        if img.mode == 'RGBA':
            print(f"Note: Using PNG alpha channel for transparency mask")
            # Extract alpha channel before conversion
            alpha_img = img.split()[3]  # Get alpha channel
            self.use_alpha = True
            
            if self.master_palette:
                # Quantize to master palette
                img = self._quantize_to_palette(img)
            else:
                # Convert RGBA to RGB first, then to palette
                dither_mode = Image.Dither.FLOYDSTEINBERG if self.dither else Image.Dither.NONE
                print(f"Note: Quantizing to {self.max_colors} colors" + (" with dithering" if self.dither else ""))
                rgb_img = img.convert('RGB')
                img = rgb_img.quantize(colors=self.max_colors, dither=dither_mode)
                
        elif img.mode == 'LA':
            print(f"Note: Using PNG alpha channel for transparency mask")
            alpha_img = img.split()[1]  # Get alpha channel
            self.use_alpha = True
            if self.master_palette:
                img = self._quantize_to_palette(img.convert('RGBA'))
            else:
                dither_mode = Image.Dither.FLOYDSTEINBERG if self.dither else Image.Dither.NONE
                print(f"Note: Quantizing to {self.max_colors} colors" + (" with dithering" if self.dither else ""))
                rgb_img = img.convert('RGB')
                img = rgb_img.quantize(colors=self.max_colors, dither=dither_mode)
                
        elif img.mode == 'PA':
            # Palette with alpha
            print(f"Note: Using PNG alpha channel for transparency mask")
            alpha_img = img.split()[1]
            self.use_alpha = True
            img = img.convert('P')
            
        elif img.mode == 'RGB':
            if self.master_palette:
                img = self._quantize_to_palette(img.convert('RGBA'))
            else:
                dither_mode = Image.Dither.FLOYDSTEINBERG if self.dither else Image.Dither.NONE
                print(f"Note: Quantizing to {self.max_colors} colors" + (" with dithering" if self.dither else ""))
                img = img.quantize(colors=self.max_colors, dither=dither_mode)
                
        elif img.mode != 'P':
            # Other modes
            print(f"Warning: Image is {img.mode} mode, converting to indexed 256-color")
            img = img.convert('P', palette=Image.ADAPTIVE, colors=256)
        
        # Store alpha image for later use
        self.alpha_img = alpha_img
        
        # Verify palette size
        palette = img.getpalette()
        if palette is None:
            raise ValueError("Image has no palette")
        
        return img, palette
    
    def _quantize_to_palette(self, img):
        """Quantize an image to the master palette.
        
        Uses nearest-color matching for each pixel.
        """
        if img.mode != 'RGBA':
            img = img.convert('RGBA')
        
        # Create a palette image to quantize against
        pal_img = Image.new('P', (1, 1))
        pal_img.putpalette(self.master_palette)
        
        # Convert to RGB (dropping alpha for quantization)
        rgb_img = img.convert('RGB')
        
        # Quantize using the master palette
        # Method 0 = median cut, but we want to map to existing palette
        quantized = rgb_img.quantize(palette=pal_img, dither=Image.Dither.NONE)
        
        return quantized
    
    def extract_assets(self, img, cols=None, rows=None):
        """Extract individual tiles/sprites from a sheet.
        
        Returns list of (pixels, alpha) tuples where alpha is None if no alpha channel.
        """
        width, height = img.size
        ts = self.tile_size
        
        # Auto-detect grid size if not specified
        if cols is None:
            cols = width // ts
        if rows is None:
            rows = height // ts
            
        if cols <= 0 or rows <= 0:
            raise ValueError(f"Image {width}x{height} too small for {ts}x{ts} assets")
        
        assets = []
        for row in range(rows):
            for col in range(cols):
                x = col * ts
                y = row * ts
                
                # Crop individual asset
                asset_img = img.crop((x, y, x + ts, y + ts))
                
                # Convert to raw pixel array (use tobytes for modern Pillow)
                pixels = list(asset_img.tobytes())
                
                # Reshape to 2D array
                asset_pixels = []
                for py in range(ts):
                    row_data = pixels[py * ts:(py + 1) * ts]
                    asset_pixels.append(row_data)
                
                # Extract alpha for this asset if available
                asset_alpha = None
                if self.use_alpha and self.alpha_img is not None:
                    alpha_crop = self.alpha_img.crop((x, y, x + ts, y + ts))
                    alpha_bytes = list(alpha_crop.tobytes())
                    asset_alpha = []
                    for py in range(ts):
                        row_data = alpha_bytes[py * ts:(py + 1) * ts]
                        asset_alpha.append(row_data)
                
                assets.append((asset_pixels, asset_alpha))
        
        print(f"Extracted {len(assets)} assets ({cols}x{rows} grid of {ts}x{ts})")
        return assets
    
    def extract_frames(self, img, cols=None, rows=None):
        """Extract frames from a sprite atlas, splitting large frames into 16x16 quadrants.
        
        For 32x32 frames: Each frame becomes 4 sprites (TL, TR, BL, BR)
        For 48x48 frames: Each frame becomes 9 sprites (3x3 grid)
        
        Returns list of (frame_index, quadrants) where quadrants is a list of
        (pixels, alpha, quad_x, quad_y) tuples.
        """
        width, height = img.size
        fs = self.frame_size  # Frame size (e.g., 32)
        ts = self.tile_size   # Tile size (always 16 for output)
        
        # Auto-detect grid size if not specified
        if cols is None:
            cols = width // fs
        if rows is None:
            rows = height // fs
            
        if cols <= 0 or rows <= 0:
            raise ValueError(f"Image {width}x{height} too small for {fs}x{fs} frames")
        
        # Calculate quadrants per frame
        quads_per_row = fs // ts
        quads_per_col = fs // ts
        total_quads = quads_per_row * quads_per_col
        
        frames = []
        for row in range(rows):
            for col in range(cols):
                frame_x = col * fs
                frame_y = row * fs
                frame_idx = row * cols + col
                
                quadrants = []
                for qy in range(quads_per_col):
                    for qx in range(quads_per_row):
                        x = frame_x + qx * ts
                        y = frame_y + qy * ts
                        
                        # Crop individual quadrant
                        quad_img = img.crop((x, y, x + ts, y + ts))
                        
                        # Convert to raw pixel array
                        pixels_raw = list(quad_img.tobytes())
                        
                        # Reshape to 2D array
                        quad_pixels = []
                        for py in range(ts):
                            row_data = pixels_raw[py * ts:(py + 1) * ts]
                            quad_pixels.append(row_data)
                        
                        # Extract alpha for this quadrant if available
                        quad_alpha = None
                        if self.use_alpha and self.alpha_img is not None:
                            alpha_crop = self.alpha_img.crop((x, y, x + ts, y + ts))
                            alpha_bytes = list(alpha_crop.tobytes())
                            quad_alpha = []
                            for py in range(ts):
                                row_data = alpha_bytes[py * ts:(py + 1) * ts]
                                quad_alpha.append(row_data)
                        
                        quadrants.append((quad_pixels, quad_alpha, qx, qy))
                
                frames.append((frame_idx, quadrants))
        
        total_sprites = len(frames) * total_quads
        print(f"Extracted {len(frames)} frames ({cols}x{rows} grid of {fs}x{fs})")
        print(f"  Each frame split into {quads_per_row}x{quads_per_col} = {total_quads} sprites")
        print(f"  Total: {total_sprites} sprites (16x16 each)")
        return frames
    
    def convert_tile_16x16(self, pixels):
        """
        Convert a 16x16 tile to row-major format for Mode X upload.
        
        Input: 16x16 array of palette indices
        Output: 256 bytes in row-major format (tile_data[row][col])
        
        This format matches retro_modex_tilemap_upload_tile() which
        expects uint8_t tile_data[16][16] and handles plane distribution
        during VRAM writes.
        """
        output = bytearray()
        
        for row in range(16):
            # Pack 16 pixels into 4 bytes (one per plane)
            for plane in range(4):
                # Pixels at columns plane, plane+4, plane+8, plane+12
                # But Mode X stores one pixel per byte address per plane
                # So we just output the pixel value for this plane's column
                output.append(pixels[row][plane])      # col 0+plane
                # Wait - that's wrong. Let me reconsider.
        
        # Actually, for tiles the format is simpler:
        # Each row has 4 bytes, where writing to VRAM address N writes
        # to all 4 planes at once (via Write Mode 1 latches).
        # 
        # The conversion needs to organize so that:
        # - Byte 0 of row R = pixel at column 0 (goes to plane 0)
        # - Byte 1 of row R = pixel at column 4 (goes to plane 0)
        # - etc.
        #
        # No wait, Mode X addressing: VRAM byte N, plane P = screen pixel (N*4 + P)
        # So for a 16-pixel wide tile:
        #   VRAM byte 0: pixels 0,1,2,3 (one per plane)
        #   VRAM byte 1: pixels 4,5,6,7 (one per plane)
        #   VRAM byte 2: pixels 8,9,10,11 (one per plane)
        #   VRAM byte 3: pixels 12,13,14,15 (one per plane)
        #
        # When we write to VRAM, we select which planes to write.
        # For tiles (opaque), we write all planes via Write Mode 1.
        # The blitter reads from cache (all planes) and writes to screen (all planes).
        
        output = bytearray()
        
        for row in range(16):
            for byte_col in range(4):  # 4 bytes per row
                # Each VRAM byte holds pixels at columns byte_col*4 + {0,1,2,3}
                # When stored in planar format, plane N gets pixel at (byte_col*4 + N)
                # 
                # For upload, we write plane by plane:
                # - Select plane 0, write pixels at columns 0,4,8,12
                # - Select plane 1, write pixels at columns 1,5,9,13
                # - etc.
                #
                # So the file format should be organized for sequential plane writes.
                # OR we can interleave for single-pass Write Mode 0 upload.
                #
                # Looking at the upload code, tiles use the simple format where
                # pixels are stored sequentially and the upload function handles
                # plane distribution.
                pass
        
        # Let me use the format from modex_tilemap_upload_tile():
        # It expects uint8_t tile_data[16][16] and writes plane-by-plane.
        # So the file format is just the raw 256-byte pixel array!
        #
        # But for efficiency, we can pre-organize into planar format:
        # [plane0_data][plane1_data][plane2_data][plane3_data]
        # Each plane: pixels at columns where (col % 4) == plane
        
        output = bytearray()
        
        # Organize by plane for efficient upload
        for plane in range(4):
            for row in range(16):
                for byte_col in range(4):
                    col = byte_col * 4 + plane
                    output.append(pixels[row][col])
        
        # That's 4 * 16 * 4 = 256 bytes, but tiles should be 64 bytes!
        # The 64 bytes is the VRAM address space, but we need all planes.
        #
        # Actually re-reading the docs: tiles in VRAM use 64 bytes of address
        # space, with all 4 planes populated = 256 bytes of actual data.
        #
        # For the file format, we need 256 bytes (all plane data).
        # The tile blitter uses Write Mode 1 which copies all planes via latches.
        #
        # Let me output the "packed planar" format that matches what the
        # tile cache expects.
        
        # Output format: row-major uint8_t tile_data[16][16] = 256 bytes
        # This matches what retro_modex_tilemap_upload_tile() expects:
        #   tile_data[row][col] where row = 0..15, col = 0..15
        # The upload function handles plane distribution during VRAM writes.
        output = bytearray(256)
        
        for row in range(16):
            for col in range(16):
                offset = row * 16 + col
                output[offset] = pixels[row][col]
        
        return bytes(output)
    
    def convert_tile_8x8(self, pixels):
        """
        Convert an 8x8 tile to Mode X planar format.
        
        Input: 8x8 array of palette indices  
        Output: 64 bytes (organized by plane)
        """
        output = bytearray(64)
        
        for row in range(8):
            for col in range(8):
                plane = col % 4
                byte_col = col // 4
                # Offset: plane * 16 + row * 2 + byte_col
                offset = plane * 16 + row * 2 + byte_col
                output[offset] = pixels[row][col]
        
        return bytes(output)
    
    def convert_sprite_16x16(self, pixels, transparent=None, alpha=None):
        """
        Convert a 16x16 sprite to Mode X interleaved mask format.
        
        Input: 16x16 array of palette indices
               alpha: optional 16x16 array of alpha values (0-255)
        Output: 320 bytes (interleaved mask + pixels for plane 0 cache)
        
        Row format (20 bytes):
            4 columns × [mask, p0, p1, p2, p3] = 4 × 5 = 20 bytes
            
        mask byte bits:
            bit 0 = plane 0 pixel opaque (pixels at x%4==0)
            bit 1 = plane 1 pixel opaque (pixels at x%4==1)
            bit 2 = plane 2 pixel opaque (pixels at x%4==2)  
            bit 3 = plane 3 pixel opaque (pixels at x%4==3)
            
        Transparency is determined by:
            - Alpha channel if provided (alpha < 128 = transparent)
            - Otherwise, palette index matching 'transparent' color
        """
        if transparent is None:
            transparent = self.transparent
            
        output = bytearray()
        
        for row in range(16):
            for byte_col in range(4):  # 4 byte columns (16 pixels / 4 = 4)
                # Calculate mask byte
                mask = 0
                pixel_values = []
                
                for plane in range(4):
                    col = byte_col * 4 + plane
                    pixel = pixels[row][col]
                    pixel_values.append(pixel)
                    
                    # Determine if pixel is opaque
                    if alpha is not None:
                        # Use alpha channel: >= 128 is opaque
                        is_opaque = alpha[row][col] >= 128
                    else:
                        # Use transparent color index
                        is_opaque = pixel != transparent
                    
                    if is_opaque:
                        mask |= (1 << plane)
                
                # Write: [mask][p0][p1][p2][p3]
                output.append(mask)
                # Remap pixels to palette slot
                output.extend([self.remap_pixel(p) for p in pixel_values])
        
        # Total: 16 rows × 4 columns × 5 bytes = 320 bytes
        return bytes(output)
    
    def convert_sprite_16x16_color0(self, pixels, alpha=None):
        """
        Convert a 16x16 sprite to Mode X planar format with color 0 transparency.
        
        This format is 20% smaller than masked format (256 vs 320 bytes).
        Transparency is determined by color 0 at runtime (no mask byte).
        
        Input: 16x16 array of palette indices
               alpha: optional 16x16 array of alpha values (0-255)
        Output: 256 bytes (planar format, same as tiles)
        
        Format: Organized by plane for efficient per-plane blitting
          [plane0: 64 bytes][plane1: 64 bytes][plane2: 64 bytes][plane3: 64 bytes]
          
        Each plane contains pixels at columns where (col % 4) == plane:
          plane 0: columns 0, 4, 8, 12
          plane 1: columns 1, 5, 9, 13
          plane 2: columns 2, 6, 10, 14
          plane 3: columns 3, 7, 11, 15
        """
        output = bytearray(256)
        
        for row in range(16):
            for col in range(16):
                plane = col % 4
                byte_col = col // 4
                # Offset in planar format: plane * 64 + row * 4 + byte_col
                offset = plane * 64 + row * 4 + byte_col
                
                pixel = pixels[row][col]
                
                # If alpha channel present, set transparent pixels to 0
                if alpha is not None and alpha[row][col] < 128:
                    pixel = 0
                
                # Remap to palette slot
                output[offset] = self.remap_pixel(pixel)
        
        return bytes(output)
    
    def convert_sprite_8x8_color0(self, pixels, alpha=None):
        """
        Convert an 8x8 sprite to Mode X planar format with color 0 transparency.
        
        Output: 64 bytes (planar format)
        """
        output = bytearray(64)
        
        for row in range(8):
            for col in range(8):
                plane = col % 4
                byte_col = col // 4
                # Offset: plane * 16 + row * 2 + byte_col
                offset = plane * 16 + row * 2 + byte_col
                
                pixel = pixels[row][col]
                
                if alpha is not None and alpha[row][col] < 128:
                    pixel = 0
                
                output[offset] = self.remap_pixel(pixel)
        
        return bytes(output)
    
    def convert_sprite_8x8(self, pixels, transparent=None, alpha=None):
        """
        Convert an 8x8 sprite to Mode X interleaved mask format.
        
        Output: 80 bytes (8 rows × 2 columns × 5 bytes)
        """
        if transparent is None:
            transparent = self.transparent
            
        output = bytearray()
        
        for row in range(8):
            for byte_col in range(2):  # 2 byte columns (8 pixels / 4 = 2)
                mask = 0
                pixel_values = []
                
                for plane in range(4):
                    col = byte_col * 4 + plane
                    pixel = pixels[row][col]
                    pixel_values.append(pixel)
                    
                    # Determine if pixel is opaque
                    if alpha is not None:
                        is_opaque = alpha[row][col] >= 128
                    else:
                        is_opaque = pixel != transparent
                    
                    if is_opaque:
                        mask |= (1 << plane)
                
                output.append(mask)
                output.extend([self.remap_pixel(p) for p in pixel_values])
        
        return bytes(output)
    
    def convert_sprite_mirror_16x16(self, pixels, transparent=None, alpha=None):
        """
        Convert a 16x16 sprite with pre-computed horizontally flipped mask.
        
        This creates a sprite that can be rendered facing either direction
        without runtime mask recalculation.
        
        Output: 640 bytes (320 normal + 320 flipped)
        """
        if transparent is None:
            transparent = self.transparent
        
        # Normal sprite data (320 bytes)
        normal_data = self.convert_sprite_16x16(pixels, transparent, alpha)
        
        # Create horizontally flipped version
        flipped_pixels = []
        flipped_alpha = None
        for row in range(16):
            flipped_row = list(reversed(pixels[row]))
            flipped_pixels.append(flipped_row)
        
        if alpha is not None:
            flipped_alpha = []
            for row in range(16):
                flipped_row = list(reversed(alpha[row]))
                flipped_alpha.append(flipped_row)
        
        flipped_data = self.convert_sprite_16x16(flipped_pixels, transparent, flipped_alpha)
        
        # Return both (640 bytes total - normal + flipped)
        return bytes(normal_data) + bytes(flipped_data)
    
    def generate_palette_file(self, palette, path):
        """
        Write palette to binary file.
        
        Format: 768 bytes (256 colors × 3 RGB bytes)
        Values scaled to VGA DAC range (0-63)
        """
        output = bytearray()
        
        # Palette may be shorter than 256 colors - pad with black
        num_colors = len(palette) // 3
        
        for i in range(256):
            if i < num_colors:
                r = palette[i * 3] >> 2      # 8-bit to 6-bit
                g = palette[i * 3 + 1] >> 2
                b = palette[i * 3 + 2] >> 2
            else:
                r, g, b = 0, 0, 0  # Pad with black
            output.extend([r, g, b])
        
        with open(path, 'wb') as f:
            f.write(output)
        
        print(f"Wrote palette: {path} (768 bytes, {num_colors} colors used)")
    
    def generate_header_file(self, path, data, asset_type, asset_name, count=1, 
                             frame_size=None, bytes_per_asset=None):
        """Generate C header file with embedded data."""
        
        # Clean up asset name for C identifier
        c_name = Path(asset_name).stem.replace('-', '_').replace(' ', '_')
        
        guard = f"_{c_name.upper()}_H_"
        
        with open(path, 'w') as f:
            f.write(f"/* Auto-generated by png2modex.py */\n")
            f.write(f"#ifndef {guard}\n")
            f.write(f"#define {guard}\n\n")
            f.write(f"#include <stdint.h>\n\n")
            
            # Calculate bytes per asset if not provided
            if bytes_per_asset is None:
                bytes_per_asset = len(data) // count if count else len(data)
            
            # Asset info
            f.write(f"#define {c_name.upper()}_COUNT {count}\n")
            f.write(f"#define {c_name.upper()}_SIZE {self.tile_size}\n")
            if frame_size and frame_size != self.tile_size:
                f.write(f"#define {c_name.upper()}_FRAME_SIZE {frame_size}\n")
                quads = (frame_size // self.tile_size) ** 2
                f.write(f"#define {c_name.upper()}_QUADS_PER_FRAME {quads}\n")
                f.write(f"#define {c_name.upper()}_FRAME_COUNT {count // quads}\n")
            f.write(f"#define {c_name.upper()}_BYTES_EACH {bytes_per_asset}\n")
            f.write(f"#define {c_name.upper()}_FORMAT \"{self.sprite_format}\"\n\n")
            
            # Data array
            f.write(f"static const uint8_t {c_name}_data[] = {{\n")
            
            for i, byte in enumerate(data):
                if i % 16 == 0:
                    f.write("    ")
                f.write(f"0x{byte:02X},")
                if i % 16 == 15:
                    f.write("\n")
                else:
                    f.write(" ")
            
            if len(data) % 16 != 0:
                f.write("\n")
            
            f.write(f"}};\n\n")
            f.write(f"#endif /* {guard} */\n")
        
        print(f"Wrote header: {path}")


def main():
    parser = argparse.ArgumentParser(
        description='Convert PNG images to Mode X binary format',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
  %(prog)s player.png player.bin --type sprite
  %(prog)s tiles.png tiles.bin --type tile --sheet
  %(prog)s enemies.png enemies.bin --type sprite --sheet --cols 4
  %(prog)s player.png player.bin --header player_sprite.h
  
  # Convert 32x32 sprites (split into 16x16 quadrants):
  %(prog)s ship.png ship.bin --type sprite --frame-size 32 --sheet
  
  # Use color 0 transparency (20% smaller, faster blitting):
  %(prog)s player.png player.bin --type sprite --sprite-format color0
  
  # Assign to palette slot (offset 32, size 16 colors):
  %(prog)s player.png player.bin --type sprite --palette-slot 32,16
  
  # Use a master palette for consistent colors across all assets:
  %(prog)s player.png player.bin --type sprite --use-palette game.pal
  %(prog)s enemies.png enemies.bin --type sprite --use-palette game.pal --sheet
        """
    )
    
    parser.add_argument('input', help='Input PNG file')
    parser.add_argument('output', help='Output binary file')
    
    parser.add_argument('--type', choices=['tile', 'sprite', 'sprite-mirror'],
                        default='sprite', help='Asset type (default: sprite)')
    parser.add_argument('--tile-size', type=int, choices=[8, 16],
                        default=16, help='Output sprite size (default: 16)')
    parser.add_argument('--frame-size', type=int, choices=[16, 32, 48],
                        help='Source frame size (default: same as tile-size). Use 32 for 32x32 sprites.')
    parser.add_argument('--sprite-format', choices=['masked', 'color0'],
                        default='color0', help='Sprite format: masked (320B) or color0 (256B, default)')
    parser.add_argument('--palette-slot', metavar='OFFSET,SIZE',
                        help='Palette slot as offset,size (e.g., "32,16")')
    parser.add_argument('--max-colors', type=int, default=256,
                        help='Maximum colors for quantization (default: 256). Use 8, 16, 32, 64 for palette banks.')
    parser.add_argument('--transparent', type=int, default=0,
                        help='Transparent color index (default: 0)')
    parser.add_argument('--palette', help='Output palette file (.pal)')
    parser.add_argument('--use-palette', dest='use_palette', metavar='FILE',
                        help='Use master palette for color mapping (.pal, .png, .gpl, .act)')
    parser.add_argument('--header', help='Generate C header file')
    parser.add_argument('--storage', choices=['packed', 'strided'],
                        default='packed', help='Storage mode (default: packed)')
    parser.add_argument('--stride', type=int, default=256,
                        help='Screen stride for strided mode (default: 256)')
    parser.add_argument('--sheet', action='store_true',
                        help='Treat as sprite/tile sheet')
    parser.add_argument('--cols', type=int, help='Columns in sheet')
    parser.add_argument('--rows', type=int, help='Rows in sheet')
    parser.add_argument('--verbose', '-v', action='store_true',
                        help='Verbose output')
    parser.add_argument('--dither', action='store_true',
                        help='Enable Floyd-Steinberg dithering during quantization')
    
    args = parser.parse_args()
    
    # Parse palette slot
    palette_slot = None
    if args.palette_slot:
        try:
            parts = args.palette_slot.split(',')
            palette_slot = (int(parts[0]), int(parts[1]))
            print(f"Palette slot: offset={palette_slot[0]}, size={palette_slot[1]}")
        except (ValueError, IndexError):
            print(f"Error: Invalid palette-slot format. Use 'offset,size' (e.g., '32,16')")
            sys.exit(1)
    
    # Create converter
    frame_size = args.frame_size if args.frame_size else args.tile_size
    converter = ModeXConverter(
        tile_size=args.tile_size,
        frame_size=frame_size,
        transparent=args.transparent,
        storage=args.storage,
        stride=args.stride,
        sprite_format=args.sprite_format,
        palette_slot=palette_slot,
        max_colors=args.max_colors,
        dither=args.dither
    )
    
    # Load master palette if specified
    if args.use_palette:
        try:
            converter.load_master_palette(args.use_palette)
        except Exception as e:
            print(f"Error loading palette: {e}")
            sys.exit(1)
    
    # Load image
    try:
        img, palette = converter.load_image(args.input)
        alpha_info = " with alpha" if converter.use_alpha else ""
        print(f"Loaded: {args.input} ({img.size[0]}x{img.size[1]}, indexed color{alpha_info})")
    except Exception as e:
        print(f"Error loading image: {e}")
        sys.exit(1)
    
    # Determine if we're doing frame extraction (32x32 -> 4x 16x16)
    use_frame_extraction = frame_size > args.tile_size
    
    output_data = bytearray()
    asset_count = 0
    
    if use_frame_extraction:
        # Extract frames and split into quadrants
        frames = converter.extract_frames(img, args.cols, args.rows)
        
        for frame_idx, quadrants in frames:
            for pixels, alpha, qx, qy in quadrants:
                if args.type == 'tile':
                    data = converter.convert_tile_16x16(pixels)
                elif args.type == 'sprite':
                    if args.sprite_format == 'color0':
                        data = converter.convert_sprite_16x16_color0(pixels, alpha=alpha)
                    else:
                        data = converter.convert_sprite_16x16(pixels, alpha=alpha)
                elif args.type == 'sprite-mirror':
                    data = converter.convert_sprite_mirror_16x16(pixels, alpha=alpha)
                
                output_data.extend(data)
                asset_count += 1
                
                if args.verbose:
                    print(f"  Frame {frame_idx} quad ({qx},{qy}): {len(data)} bytes")
    
    elif args.sheet:
        # Extract as regular sprite sheet
        assets = converter.extract_assets(img, args.cols, args.rows)
        
        for i, (pixels, alpha) in enumerate(assets):
            if args.type == 'tile':
                if args.tile_size == 16:
                    data = converter.convert_tile_16x16(pixels)
                else:
                    data = converter.convert_tile_8x8(pixels)
            elif args.type == 'sprite':
                if args.tile_size == 16:
                    if args.sprite_format == 'color0':
                        data = converter.convert_sprite_16x16_color0(pixels, alpha=alpha)
                    else:
                        data = converter.convert_sprite_16x16(pixels, alpha=alpha)
                else:
                    if args.sprite_format == 'color0':
                        data = converter.convert_sprite_8x8_color0(pixels, alpha=alpha)
                    else:
                        data = converter.convert_sprite_8x8(pixels, alpha=alpha)
            elif args.type == 'sprite-mirror':
                if args.tile_size == 16:
                    data = converter.convert_sprite_mirror_16x16(pixels, alpha=alpha)
                else:
                    print("Error: 8x8 mirrored sprites not supported")
                    sys.exit(1)
            
            output_data.extend(data)
            asset_count += 1
            
            if args.verbose:
                print(f"  Asset {i}: {len(data)} bytes")
    else:
        # Single asset
        ts = args.tile_size
        if img.size[0] != ts or img.size[1] != ts:
            print(f"Warning: Image is {img.size[0]}x{img.size[1]}, expected {ts}x{ts}")
            print("Use --sheet for sprite sheets, or resize image")
        
        pixels = list(img.tobytes())
        asset_pixels = []
        for y in range(ts):
            row = pixels[y * ts:(y + 1) * ts]
            asset_pixels.append(row)
        
        # Extract alpha for single asset if available
        asset_alpha = None
        if converter.use_alpha and converter.alpha_img is not None:
            alpha_bytes = list(converter.alpha_img.tobytes())
            asset_alpha = []
            for y in range(ts):
                row = alpha_bytes[y * ts:(y + 1) * ts]
                asset_alpha.append(row)
        
        if args.type == 'tile':
            if ts == 16:
                data = converter.convert_tile_16x16(asset_pixels)
            else:
                data = converter.convert_tile_8x8(asset_pixels)
        elif args.type == 'sprite':
            if ts == 16:
                if args.sprite_format == 'color0':
                    data = converter.convert_sprite_16x16_color0(asset_pixels, alpha=asset_alpha)
                else:
                    data = converter.convert_sprite_16x16(asset_pixels, alpha=asset_alpha)
            else:
                if args.sprite_format == 'color0':
                    data = converter.convert_sprite_8x8_color0(asset_pixels, alpha=asset_alpha)
                else:
                    data = converter.convert_sprite_8x8(asset_pixels, alpha=asset_alpha)
        elif args.type == 'sprite-mirror':
            if ts == 16:
                data = converter.convert_sprite_mirror_16x16(asset_pixels, alpha=asset_alpha)
            else:
                print("Error: 8x8 mirrored sprites not supported")
                sys.exit(1)
        
        output_data.extend(data)
        asset_count = 1
    
    # Write output
    with open(args.output, 'wb') as f:
        f.write(output_data)
    
    bytes_each = len(output_data) // asset_count if asset_count else 0
    format_info = f" ({args.sprite_format})" if args.type == 'sprite' else ""
    print(f"Wrote: {args.output} ({len(output_data)} bytes, {asset_count} sprites × {bytes_each} bytes{format_info})")
    
    # Optional palette output
    if args.palette:
        converter.generate_palette_file(palette, args.palette)
    
    # Optional header output  
    if args.header:
        converter.generate_header_file(
            args.header, 
            output_data,
            args.type,
            args.input,
            asset_count,
            frame_size=frame_size if use_frame_extraction else None,
            bytes_per_asset=bytes_each
        )


if __name__ == '__main__':
    main()
