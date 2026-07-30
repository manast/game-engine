#!/bin/bash
# Build script for Retro Game Engine
# Usage: ./build.sh [target]
#
# Targets:
#   engine      - Build the engine library
#   starter     - Build the minimal starter game
#   shmup2      - Build shmup_demo2
#   shmup_pack  - Build the legacy shmup_pack demo
#   pathtest    - Build the path-system demo
#   filetest    - Build the file-loader demo
#   tilescrl    - Build the file-backed tilemap demo
#   pageflip    - Build the page-flipped shooter demo
#   demo1942    - Build the complete 1942 demo
#   parallax    - Build horizontal parallax technical demo
#   modtest     - Build the MOD/SFX GUS and Sound Blaster validation harness
#   gusdemo     - Build the native GUS MOD playback demo
#   sbdemo      - Build the native Sound Blaster MOD playback demo
#   rad         - Build the RAD music player demo
#   pflip       - Build the minimal page-flip test
#   tile        - Build tile_demo
#   sprite      - Build sprite_demo
#   modex       - Build all modex demos
#   tests       - Build all tests
#   bench       - Build all DOS benchmarks
#   benchvram   - Build the VRAM/RAM benchmark
#   clean       - Clean core engine, demo, and host-test outputs
#   all         - Build core demos and run host tests (default)
#
# Examples:
#   ./build.sh              # Build everything
#   ./build.sh engine       # Build engine only
#   ./build.sh shmup2       # Build shmup_demo2

set -e

# Setup Open Watcom environment
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export WATCOM="$SCRIPT_DIR/open-watcom-v2/rel"
export INCLUDE="$WATCOM/h"
export PATH="$WATCOM/armo64:$PATH"

cd "$SCRIPT_DIR"

TARGET="${1:-all}"

case "$TARGET" in
    engine)
        echo "Building engine..."
        wmake -f engine/makefile
        ;;
    starter)
        echo "Building starter game..."
        wmake -f engine/makefile
        wmake -f demos/starter_game/makefile
        ;;
    shmup2)
        echo "Building shmup_demo2..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile shmup2
        ;;
    shmup_pack)
        echo "Building shmup_pack demo..."
        wmake -f engine/makefile
        wmake -f demos/shmup_pack/makefile
        ;;
    pathtest)
        echo "Building path_test..."
        wmake -f demos/modex_demo/makefile pathtest
        ;;
    filetest)
        echo "Building file_loader test..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile filetest
        ;;
    tilescrl)
        echo "Building tilemap scroll test..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile tilescrl
        ;;
    pageflip)
        echo "Building page flip demo..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile pageflip
        ;;
    demo1942)
        echo "Building 1942 demo..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile demo1942
        ;;
    parallax)
        echo "Building horizontal parallax demo..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile parallax
        ;;
    modtest)
        echo "Building MOD/SFX validation harness..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile modtest
        ;;
    gusdemo)
        echo "Building native GUS MOD demo..."
        wmake -f engine/makefile
        wmake -f demos/gus_demo/makefile
        ;;
    sbdemo)
        echo "Building native Sound Blaster MOD demo..."
        wmake -f engine/makefile
        wmake -f demos/sb_demo/makefile
        ;;
    rad)
        echo "Building RAD music player demo..."
        wmake -f engine/makefile
        wmake -f demos/rad_demo/makefile
        ;;
    pflip)
        echo "Building minimal page flip test..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile pflip
        ;;
    tile)
        echo "Building tile_demo..."
        wmake -f demos/tile_demo/makefile
        ;;
    sprite)
        echo "Building sprite_demo..."
        wmake -f demos/sprite_demo/makefile
        ;;
    modex)
        echo "Building all modex demos..."
        wmake -f demos/modex_demo/makefile
        ;;
    tests)
        echo "Building and running host tests..."
        ./test.sh
        ;;
    bench)
        echo "Building benchmarks..."
        wmake -f engine/makefile
        wmake -f demos/benchmark/makefile
        ;;
    benchvram)
        echo "Building VRAM/RAM benchmark..."
        wmake -f demos/benchmark/makefile build/bin/benchvram.exe
        ;;
    clean)
        echo "Cleaning..."
        wmake -f engine/makefile clean
        wmake -f demos/modex_demo/makefile clean
        wmake -f demos/gus_demo/makefile clean
        wmake -f demos/sb_demo/makefile clean
        wmake -f demos/rad_demo/makefile clean
        wmake -f demos/tile_demo/makefile clean
        wmake -f demos/sprite_demo/makefile clean
        rm -rf build/tests
        ;;
    all)
        echo "Building core demos and running host tests..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile
        wmake -f demos/tile_demo/makefile
        wmake -f demos/sprite_demo/makefile
        ./test.sh
        ;;
    *)
        echo "Unknown target: $TARGET"
        echo "Usage: ./build.sh [engine|starter|shmup2|shmup_pack|pathtest|filetest|tilescrl|pageflip|demo1942|parallax|modtest|gusdemo|sbdemo|rad|pflip|tile|sprite|modex|tests|bench|benchvram|clean|all]"
        exit 1
        ;;
esac

echo "Done!"
