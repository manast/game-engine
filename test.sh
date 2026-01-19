#!/bin/bash
#
# test.sh - Run all unit tests for the Retro Game Engine
#
# Usage: ./test.sh [test_name]
#   No args: run all tests
#   test_name: run specific test (camera, collision, actor, vram_assets)
#

set -e

cd "$(dirname "$0")"

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

TOTAL_PASSED=0
TOTAL_FAILED=0
TESTS_RUN=0

# Build output directory
BUILD_DIR="build/tests"
mkdir -p "$BUILD_DIR"

run_test() {
    local name="$1"
    local sources="$2"
    local extra_flags="${3:-}"
    
    echo -e "${YELLOW}━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━${NC}"
    echo -e "${YELLOW}Building: ${name}${NC}"
    echo -e "${YELLOW}━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━${NC}"
    
    if cc -o "$BUILD_DIR/$name" $sources -Iengine/include $extra_flags 2>&1; then
        echo -e "${GREEN}Build successful${NC}"
        echo ""
        
        if "$BUILD_DIR/$name"; then
            echo -e "${GREEN}✓ ${name} passed${NC}"
            ((TOTAL_PASSED++))
        else
            echo -e "${RED}✗ ${name} failed${NC}"
            ((TOTAL_FAILED++))
        fi
    else
        echo -e "${RED}✗ ${name} build failed${NC}"
        ((TOTAL_FAILED++))
    fi
    
    ((TESTS_RUN++))
    echo ""
}

# Test definitions: name, source files, extra flags
run_camera_test() {
    run_test "test_camera" \
        "tests/test_camera.c engine/src/camera/camera.c"
}

run_collision_test() {
    run_test "test_collision" \
        "tests/test_collision.c engine/src/collision/collision.c"
}

run_actor_test() {
    run_test "test_actor" \
        "tests/test_actor_visibility.c engine/src/actor/actor.c engine/src/viewport/viewport.c"
}

run_vram_assets_test() {
    run_test "test_vram_assets" \
        "tests/test_vram_assets.c engine/src/vram/vram_assets.c" \
        "-DTEST_HOST"
}

run_composite_actor_test() {
    run_test "test_composite_actor" \
        "tests/test_composite_actor.c engine/src/composite/composite_actor.c engine/src/viewport/viewport.c" \
        "-DTEST_HOST"
}

run_spawn_test() {
    run_test "test_spawn" \
        "tests/test_spawn.c engine/src/spawn/spawn.c" \
        "-DTEST_HOST"
}

run_path_test() {
    run_test "test_path" \
        "tests/test_path.c engine/src/path/path.c" \
        "-DTEST_HOST"
}

# Main
echo ""
echo "╔══════════════════════════════════════════════════════════╗"
echo "║        Retro Game Engine - Test Suite                    ║"
echo "╚══════════════════════════════════════════════════════════╝"
echo ""

if [ $# -eq 0 ]; then
    # Run all tests
    run_camera_test
    run_collision_test
    run_actor_test
    run_vram_assets_test
    run_composite_actor_test
    run_spawn_test
    run_path_test
else
    # Run specific test
    case "$1" in
        camera)
            run_camera_test
            ;;
        collision)
            run_collision_test
            ;;
        actor)
            run_actor_test
            ;;
        vram_assets|vram)
            run_vram_assets_test
            ;;
        composite|composite_actor)
            run_composite_actor_test
            ;;
        spawn)
            run_spawn_test
            ;;
        path)
            run_path_test
            ;;
        *)
            echo -e "${RED}Unknown test: $1${NC}"
            echo "Available tests: camera, collision, actor, vram_assets, composite, spawn, path"
            exit 1
            ;;
    esac
fi

# Summary
echo "╔══════════════════════════════════════════════════════════╗"
echo "║                      SUMMARY                             ║"
echo "╚══════════════════════════════════════════════════════════╝"
echo ""
echo -e "Tests run:    ${TESTS_RUN}"
echo -e "Passed:       ${GREEN}${TOTAL_PASSED}${NC}"
echo -e "Failed:       ${RED}${TOTAL_FAILED}${NC}"
echo ""

if [ $TOTAL_FAILED -eq 0 ]; then
    echo -e "${GREEN}═══════════════════════════════════════════════════════════${NC}"
    echo -e "${GREEN}                    ALL TESTS PASSED                       ${NC}"
    echo -e "${GREEN}═══════════════════════════════════════════════════════════${NC}"
    exit 0
else
    echo -e "${RED}═══════════════════════════════════════════════════════════${NC}"
    echo -e "${RED}                    SOME TESTS FAILED                      ${NC}"
    echo -e "${RED}═══════════════════════════════════════════════════════════${NC}"
    exit 1
fi
