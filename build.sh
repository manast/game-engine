#!/bin/bash
# Build script for Retro Game Engine
# Usage: ./build.sh [target]
#
# Targets:
#   engine      - Build the engine library
#   shmup2      - Build shmup_demo2
#   tile        - Build tile_demo
#   sprite      - Build sprite_demo
#   modex       - Build all modex demos
#   tests       - Build all tests
#   clean       - Clean all build artifacts
#   all         - Build everything (default)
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
    shmup2)
        echo "Building shmup_demo2..."
        wmake -f demos/modex_demo/makefile shmup2
        ;;
    pathtest)
        echo "Building path_test..."
        wmake -f demos/modex_demo/makefile pathtest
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
        echo "Building tests..."
        wmake -f tests/makefile
        ;;
    clean)
        echo "Cleaning..."
        wmake -f engine/makefile clean
        wmake -f demos/modex_demo/makefile clean
        wmake -f demos/tile_demo/makefile clean
        wmake -f demos/sprite_demo/makefile clean
        wmake -f tests/makefile clean
        ;;
    all)
        echo "Building everything..."
        wmake -f engine/makefile
        wmake -f demos/modex_demo/makefile
        wmake -f demos/tile_demo/makefile
        wmake -f demos/sprite_demo/makefile
        wmake -f tests/makefile
        ;;
    *)
        echo "Unknown target: $TARGET"
        echo "Usage: ./build.sh [engine|shmup2|tile|sprite|modex|tests|clean|all]"
        exit 1
        ;;
esac

echo "Done!"
