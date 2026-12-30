import os
import sys
from PIL import Image


def quantize_image(
    input_path: str, output_path: str, num_colors: int, use_dithering: bool
):
    """Quantizes an image to a specific number of colors with optional dithering.

    Args:
        input_path: Path to the input JPEG image.
        output_path: Path to save the output PNG/JPEG image.
        num_colors: The target number of colors (e.g., 16).
        use_dithering: True to apply Floyd-Steinberg dithering for gradients.
    """
    try:
        # 1. Open the source image
        with Image.open(input_path) as img:
            # Convert to RGB mode (removes alpha channel issues from conversion)
            rgb_img = img.convert("RGB")

            # 2. Perform quantization
            if use_dithering:
                dither_mode = Image.Dither.FLOYDSTEINBERG
            else:
                dither_mode = Image.Dither.NONE
            
            quantized = rgb_img.quantize(
                colors=num_colors, method=Image.Quantize.MEDIANCUT, dither=dither_mode
            )

            # 3. Convert back to RGB if saving as JPEG (JPEG does not support palette mode)
            output_ext = os.path.splitext(output_path)[1].lower()
            if output_ext in [".jpg", ".jpeg"]:
                final_img = quantized.convert("RGB")
            else:
                final_img = quantized  # PNG preserves the indexed palette perfectly

            # 4. Save the file
            final_img.save(output_path, optimize=True)
            print(f"✅ Success! Saved {num_colors}-color image to: {output_path}")

    except FileNotFoundError:
        print(f"❌ Error: The file '{input_path}' could not be found.")
    except Exception as e:
        print(f"❌ An unexpected error occurred: {e}")


if __name__ == "__main__":
    # --- CONFIGURATION ---
    INPUT_FILE = "assets/144-logo-320x200.png"  # Replace with your JPEG path
    OUTPUT_FILE = "output.jpg"  # Can be .png or .jpg
    COLOR_COUNT = 256  # Change to any number you want
    DITHERING = True  # Set to False if you want flat color clusters
    # ---------------------

    quantize_image(INPUT_FILE, OUTPUT_FILE, COLOR_COUNT, DITHERING)
