#!/bin/bash
#
# test.sh - Run all unit tests for the Retro Game Engine
#
# Usage: ./test.sh [test_name]
#   No args: run all tests
#   test_name: run a specific test (camera, collision, depth, level_rooms, ...)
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
    local run_args="${4:-}"
    
    echo -e "${YELLOW}━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━${NC}"
    echo -e "${YELLOW}Building: ${name}${NC}"
    echo -e "${YELLOW}━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━${NC}"
    
    if cc -o "$BUILD_DIR/$name" $sources -Iengine/include $extra_flags 2>&1; then
        echo -e "${GREEN}Build successful${NC}"
        echo ""
        
        if "$BUILD_DIR/$name" $run_args; then
            echo -e "${GREEN}✓ ${name} passed${NC}"
            TOTAL_PASSED=$((TOTAL_PASSED + 1))
        else
            echo -e "${RED}✗ ${name} failed${NC}"
            TOTAL_FAILED=$((TOTAL_FAILED + 1))
        fi
    else
        echo -e "${RED}✗ ${name} build failed${NC}"
        TOTAL_FAILED=$((TOTAL_FAILED + 1))
    fi
    
    TESTS_RUN=$((TESTS_RUN + 1))
    echo ""
}

# Test definitions: name, source files, extra flags
run_camera_test() {
    run_test "test_camera" \
        "tests/test_camera.c engine/src/camera/camera.c"
}

run_compiled_sprite_test() {
    run_test "test_compiled_sprite" \
        "tests/test_compiled_sprite.c engine/src/sprite/compiled_sprite.c" \
        "-fpack-struct=1"
}

run_viewport_test() {
    run_test "test_viewport" \
        "tests/test_viewport.c engine/src/viewport/viewport.c"
}

run_collision_test() {
    run_test "test_collision" \
        "tests/test_collision.c engine/src/collision/collision.c"
}

run_fast_collide_test() {
    run_test "test_fast_collide" \
        "tests/test_fast_collide.c engine/src/collision/fast_collide.c"
}

run_shmup_collide_test() {
    run_test "test_shmup_collide" \
        "tests/test_shmup_collide.c engine/src/collision/shmup_collide.c engine/src/collision/fast_collide.c" \
        "-D__far="
}

run_skipstone_test() {
    run_test "test_skipstone" "tests/test_skipstone.c" "-O2"
}

run_actor_test() {
    run_test "test_actor" \
        "tests/test_actor_visibility.c engine/src/actor/actor.c engine/src/viewport/viewport.c engine/src/animation/animation.c"
}

run_vram_assets_test() {
    run_test "test_vram_assets" \
        "tests/test_vram_assets.c engine/src/vram/vram_assets.c" \
        "-DTEST_HOST"
}

run_composite_actor_test() {
    run_test "test_composite_actor" \
        "tests/test_composite_actor.c engine/src/composite/composite_actor.c engine/src/viewport/viewport.c engine/src/vram/vram_cache.c" \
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

run_powerup_test() {
    run_test "test_powerup" \
        "tests/test_powerup.c engine/src/entity/powerup.c"
}

run_npc_test() {
    run_test "test_npc" \
        "tests/test_npc.c engine/src/entity/npc.c engine/src/path/path.c"
}

run_spawn_path_test() {
    run_test "test_spawn_path" \
        "tests/test_spawn_path.c engine/src/path/path.c" \
        "-DTEST_HOST"
}

run_palette_bank_test() {
    run_test "test_palette_bank" \
        "tests/test_palette_bank.c engine/src/palette/palette.c" \
        "-DHOST_BUILD"
}

run_vram_cache_test() {
    run_test "test_vram_cache" \
        "tests/test_vram_cache.c engine/src/vram/vram_cache.c"
}

run_pageflip_layout_test() {
    run_test "test_pageflip_layout" \
        "tests/test_pageflip_layout.c engine/src/pageflip/pageflip_layout.c engine/src/vram/vram_cache.c"
}

run_modex_tile_animation_test() {
    run_test "test_modex_tile_animation" \
        "tests/test_modex_tile_animation.c engine/src/modex/modex_tile_animation.c"
}

run_modex_band_scroller_test() {
    run_test "test_modex_band_scroller" \
        "tests/test_modex_band_scroller.c engine/src/modex/modex_band_scroller.c" \
        "-D__far="
}

run_depth_scene_test() {
    run_test "test_depth_scene" \
        "tests/test_depth_scene.c engine/src/render/depth_scene.c"
}

run_level_rooms_test() {
    run_test "test_level_rooms" \
        "tests/test_level_rooms.c engine/src/level/level.c"
}

run_world_test() {
    run_test "test_world" \
        "tests/test_world.c engine/src/level/level.c engine/src/world/world.c"
}

run_a2m_loader_test() {
    run_test "test_a2m_loader" \
        "tests/test_a2m_loader.c engine/src/audio/a2m_loader.c engine/src/audio/apack.c engine/src/audio/lzh.c" \
        "-DTEST_HOST"
}

run_mod_player_test() {
    python3 tools/generate_mod_test.py build/bin/ASSETS/MODTEST.MOD
    run_test "test_mod_player" \
        "tests/test_mod_player.c engine/src/audio/gus.c" \
        "-D__far=" \
        "build/bin/ASSETS/MODTEST.MOD"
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
    run_compiled_sprite_test
    run_viewport_test
    run_collision_test
    run_fast_collide_test
    run_shmup_collide_test
    run_skipstone_test
    run_actor_test
    run_vram_assets_test
    run_composite_actor_test
    run_spawn_test
    run_path_test
    run_powerup_test
    run_npc_test
    run_spawn_path_test
    run_palette_bank_test
    run_vram_cache_test
    run_pageflip_layout_test
    run_modex_tile_animation_test
    run_modex_band_scroller_test
    run_depth_scene_test
    run_level_rooms_test
    run_world_test
    run_a2m_loader_test
    run_mod_player_test
else
    # Run specific test
    case "$1" in
        camera)
            run_camera_test
            ;;
        compiled|compiled_sprite)
            run_compiled_sprite_test
            ;;
        viewport|room_viewport)
            run_viewport_test
            ;;
        collision)
            run_collision_test
            ;;
        fast_collide|fast)
            run_fast_collide_test
            ;;
        shmup_collide|shmup)
            run_shmup_collide_test
            ;;
        skipstone)
            run_skipstone_test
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
        powerup|power_up)
            run_powerup_test
            ;;
        npc)
            run_npc_test
            ;;
        spawn_path)
            run_spawn_path_test
            ;;
        palette|palette_bank)
            run_palette_bank_test
            ;;
        vram_cache)
            run_vram_cache_test
            ;;
        pageflip_layout|room_layout)
            run_pageflip_layout_test
            ;;
        modex_tile_animation|tile_animation)
            run_modex_tile_animation_test
            ;;
        modex_band_scroller|band_scroller|bands)
            run_modex_band_scroller_test
            ;;
        depth|depth_scene|2.5d)
            run_depth_scene_test
            ;;
        level_rooms|rooms|rpg_level)
            run_level_rooms_test
            ;;
        world|rpg_world)
            run_world_test
            ;;
        a2m|a2m_loader)
            run_a2m_loader_test
            ;;
        mod|mod_player)
            run_mod_player_test
            ;;
        *)
            echo -e "${RED}Unknown test: $1${NC}"
            echo "Available tests: camera, viewport, collision, fast_collide, shmup_collide, skipstone, actor, vram_assets, composite, spawn, path, powerup, npc, palette, vram_cache, pageflip_layout, tile_animation, band_scroller, depth, level_rooms, world, a2m, mod"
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
