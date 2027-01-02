#!/bin/bash
# Build script for Retro Game Engine
# Usage: ./build.sh [target]
#
# Targets:
#   engine      - Build the engine library
#   dragon      - Build the Dragon Lake showcase demo
#   skip        - Build the Skipstone shooter
#   cavern      - Build the separate Skipstone cave camera study
#   starter     - Build the minimal starter game
#   filetest    - Build the file-loader demo
#   tilescrl    - Build the file-backed tilemap demo
#   pageflip    - Build the page-flipped shooter demo
#   demo1942    - Build the complete 1942 demo
#   parallax    - Build horizontal parallax technical demo
#   rpg         - Build top-down page-flipped 2.5D depth demo
#   modtest     - Build the MOD/SFX Sound Blaster validation harness
#   rad         - Build the RAD music player demo
#   pflip       - Build the minimal page-flip test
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
#   ./build.sh parallax     # Build the parallax demo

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
    dragon)
        echo "Building the Dragon Lake demo..."
        wmake -f engine/makefile
        wmake -f demos/dragon_lake/makefile
        ;;
    skip)
        echo "Building Skipstone..."
        wmake -f engine/makefile
        wmake -f games/skipstone/makefile
        ;;
    cavern)
        echo "Building The Drowned Bell camera study..."
        wmake -f engine/makefile
        mkdir -p build/obj/games/skipstone
        if [[ -z "${PYTHON:-}" && -x tools/venv/bin/python ]]; then
            PYTHON=tools/venv/bin/python
        fi
        "${PYTHON:-python3}" games/skipstone/cavern/draw.py build/obj/games/skipstone/cavern.dat
        wmake -f games/skipstone/makefile cavern
        ;;
    starter)
        echo "Building starter game..."
        wmake -f engine/makefile
        wmake -f demos/starter_game/makefile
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
    rpg|rpgdepth)
        echo "Building top-down 2.5D RPG depth demo..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile rpgdepth
        ;;
    modtest)
        echo "Building MOD/SFX validation harness..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile modtest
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
    modex)
        echo "Building all modex demos..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile demos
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
        wmake -f demos/rad_demo/makefile clean
        rm -rf build/tests
        ;;
    all)
        echo "Building core demos and running host tests..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile demos
        wmake -f demos/starter_game/makefile
        wmake -f demos/dragon_lake/makefile
        ./test.sh
        ;;
    *)
        echo "Unknown target: $TARGET"
        echo "Usage: ./build.sh [engine|dragon|skip|cavern|starter|filetest|tilescrl|pageflip|demo1942|parallax|rpg|modtest|rad|pflip|modex|tests|bench|benchvram|clean|all]"
        exit 1
        ;;
esac

echo "Done!"
