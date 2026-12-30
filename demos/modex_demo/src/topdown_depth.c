/*
 * Top-down 2.5D depth demo.
 *
 * A persistent world-space painter order feeds horizontal-mirrored or
 * vertical-wrap dual-page Mode X rooms above a hardware-fixed HUD. Arrow keys
 * move, Space interacts or advances speech, and Enter uses room exits. Run
 * with -auto for validation.
 */

#include <conio.h>
#include <i86.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "retro/cpu.h"
#include "retro/depth_scene.h"
#include "retro/depth_sprite.h"
#include "retro/font.h"
#include "retro/keyboard.h"
#include "retro/level.h"
#include "retro/modex.h"
#include "retro/modex_blit.h"
#include "retro/modex_surface.h"
#include "retro/modex_sprite_blit.h"
#include "retro/modex_tilemap.h"
#include "retro/npc.h"
#include "retro/pageflip.h"
#include "retro/pageflip_sprite.h"
#include "retro/sprite_batch.h"
#include "retro/sprite_load.h"
#include "retro/splitscreen.h"
#include "retro/vga.h"
#include "retro/vram_cache.h"
#include "retro/viewport.h"
#include "retro/world.h"

#define SCREEN_WIDTH        320
#define SCREEN_HEIGHT       200
#define TILE_SIZE           16
#define HUD_HEIGHT          32
#define GAME_HEIGHT         (SCREEN_HEIGHT - HUD_HEIGHT)

#define HORIZONTAL_SCREEN_STRIDE 168
#define HORIZONTAL_PRIMARY_BYTES 84
#define HORIZONTAL_PAGE_ROWS     176
#define HORIZONTAL_PAGE_A_BASE   0x1500
#define HORIZONTAL_PAGE_B_BASE   0x8880
#define HORIZONTAL_TILE_CACHE    0xFC00
#define HORIZONTAL_TILE_COLUMNS  21
#define HORIZONTAL_MAX_MAP_ROWS  11
#define HORIZONTAL_SCRATCH_COL   80
#define HORIZONTAL_SCRATCH_SLOTS 17

#define VERTICAL_SCREEN_STRIDE 256
#define VERTICAL_BUFFER_ROWS   256
#define VERTICAL_VISIBLE_TILE_ROWS 12

#define TRANSITION_BRIDGE_STRIDE     82
#define TRANSITION_BRIDGE_BYTES      \
    (TRANSITION_BRIDGE_STRIDE * SCREEN_HEIGHT)
#define TRANSITION_BRIDGE_FIRST_ROW  144
#define TRANSITION_BRIDGE_LAST_ROW   176

#define MAP_WIDTH           48
#define MAP_HEIGHT          11
#define WORLD_WIDTH         (MAP_WIDTH * TILE_SIZE)
#define WORLD_HEIGHT        (MAP_HEIGHT * TILE_SIZE)

#define HALL_MAP_WIDTH      18
#define HALL_MAP_HEIGHT     9
#define HALL_WORLD_WIDTH    (HALL_MAP_WIDTH * TILE_SIZE)
#define HALL_WORLD_HEIGHT   (HALL_MAP_HEIGHT * TILE_SIZE)

#define TOWER_MAP_WIDTH     18
#define TOWER_MAP_HEIGHT    24
#define TOWER_WORLD_WIDTH   (TOWER_MAP_WIDTH * TILE_SIZE)
#define TOWER_WORLD_HEIGHT  (TOWER_MAP_HEIGHT * TILE_SIZE)

#define GALLERY_MAP_WIDTH    40
#define GALLERY_MAP_HEIGHT   9
#define GALLERY_WORLD_WIDTH  (GALLERY_MAP_WIDTH * TILE_SIZE)
#define GALLERY_WORLD_HEIGHT (GALLERY_MAP_HEIGHT * TILE_SIZE)

#define SHAFT_MAP_WIDTH      20
#define SHAFT_MAP_HEIGHT     24
#define SHAFT_WORLD_WIDTH    (SHAFT_MAP_WIDTH * TILE_SIZE)
#define SHAFT_WORLD_HEIGHT   (SHAFT_MAP_HEIGHT * TILE_SIZE)
#define SHAFT_BOTTOM_CAMERA_Y (SHAFT_WORLD_HEIGHT - GAME_HEIGHT)
#define SHAFT_TURN_TILE_X    10
#define SHAFT_TURN_TILE_Y    17
#define SHAFT_TURN_X         (SHAFT_TURN_TILE_X * TILE_SIZE - 8)
#define SHAFT_TURN_Y         (SHAFT_BOTTOM_CAMERA_Y + 60)
#define SHAFT_STOP_Y         (SHAFT_TURN_Y + 33)
#define SHAFT_BRIDGE_TILE_LEFT   (SHAFT_TURN_TILE_X - 1)
#define SHAFT_BRIDGE_TILE_RIGHT  (SHAFT_TURN_TILE_X + 3)
#define SHAFT_BRIDGE_TILE_TOP    (SHAFT_TURN_TILE_Y - 1)
#define SHAFT_BRIDGE_TILE_BOTTOM (SHAFT_TURN_TILE_Y + 3)
#define SHAFT_BRIDGE_MIN_X       (SHAFT_BRIDGE_TILE_LEFT * TILE_SIZE)
#define SHAFT_BRIDGE_MAX_X       ((SHAFT_BRIDGE_TILE_RIGHT + 1) * TILE_SIZE)
#define SHAFT_CORRIDOR_LEFT      (SHAFT_BRIDGE_TILE_LEFT * TILE_SIZE)
#define SHAFT_CORRIDOR_RIGHT     (SHAFT_TURN_X + 13)
#define SHAFT_CORRIDOR_WALL_BOTTOM (SHAFT_BRIDGE_ENTRY_Y + 25)

#define TURN_MAP_WIDTH       40
#define TURN_MAP_HEIGHT      11
#define TURN_WORLD_WIDTH     (TURN_MAP_WIDTH * TILE_SIZE)
#define TURN_WORLD_HEIGHT    (TURN_MAP_HEIGHT * TILE_SIZE)
#define TURN_SOURCE_TILE_Y   (SHAFT_BOTTOM_CAMERA_Y / TILE_SIZE)
#define SHAFT_BRIDGE_CAMERA_Y (TURN_SOURCE_TILE_Y * TILE_SIZE)
#define SHAFT_BRIDGE_ENTRY_Y  SHAFT_TURN_Y
#define TURN_BRIDGE_ENTRY_Y   \
    (SHAFT_BRIDGE_ENTRY_Y - SHAFT_BRIDGE_CAMERA_Y)
#define TURN_BRIDGE_CAMERA_Y  \
    (SHAFT_BOTTOM_CAMERA_Y - SHAFT_BRIDGE_CAMERA_Y)
#define TURN_TURN_TILE_Y     (SHAFT_TURN_TILE_Y - TURN_SOURCE_TILE_Y)
#define TURN_TURN_Y          (SHAFT_TURN_Y - TURN_SOURCE_TILE_Y * TILE_SIZE)
#define TURN_HORIZONTAL_TILE_COUNT \
    (HORIZONTAL_TILE_COLUMNS * TURN_MAP_HEIGHT)
#define TURN_TILE_CACHE_PLANE_BYTES (NUM_TILES * 64)
#define TURN_VERTICAL_TILE_WIDTH    (NUM_TILES * 4)
#define TURN_VERTICAL_TILE_COUNT \
    (SHAFT_MAP_WIDTH * VERTICAL_VISIBLE_TILE_ROWS)

#define BRIDGE_LEFT         (24 * TILE_SIZE)
#define BRIDGE_TOP          (7 * TILE_SIZE)
#define BRIDGE_RIGHT        (30 * TILE_SIZE)
#define BRIDGE_BOTTOM       (10 * TILE_SIZE)

#define NUM_TILES           9
#define DEPTH_CAPACITY      24
#define BATCH_CAPACITY      48
#define DEPTH_BG_SLOT_BYTES 5
#define GARDEN_DEPTH_PARTS  16
#define STANDARD_DEPTH_PARTS 17
#define CHARACTER_PARTS     3
#define CHARACTER_GROUND_X  8
#define CHARACTER_GROUND_Y  31
#define INTERACTION_MARGIN  16
#define INTERACTION_WIDTH   (16 + INTERACTION_MARGIN * 2)
#define INTERACTION_HEIGHT  (32 + INTERACTION_MARGIN * 2)
#define TREE_PARTS          6
#define ARCH_PARTS          2
#define MAX_FOOTPRINTS      6
#define AUTO_FRAMES         420
#define SHAFT_SCROLL_START_X (SCREEN_WIDTH / 2 - CHARACTER_GROUND_X)
#define SEAM_AUTO_OUT_X     200
#define SEAM_AUTO_DESCENT_FRAMES \
    ((SHAFT_BRIDGE_ENTRY_Y - TILE_SIZE) / 2)
#define SEAM_AUTO_APPROACH_STEPS 1
#define SEAM_AUTO_SWITCH_FRAME \
    (SEAM_AUTO_DESCENT_FRAMES + SEAM_AUTO_APPROACH_STEPS)
#define SEAM_AUTO_OUT_STEPS \
    ((SEAM_AUTO_OUT_X - SHAFT_SCROLL_START_X) / 2)
#define SEAM_AUTO_BACK_STEPS \
    ((SEAM_AUTO_OUT_X - SHAFT_SCROLL_START_X) / 2)
#define SEAM_AUTO_OUT_END_FRAME \
    (SEAM_AUTO_SWITCH_FRAME + SEAM_AUTO_OUT_STEPS)
#define SEAM_AUTO_BACK_END_FRAME \
    (SEAM_AUTO_OUT_END_FRAME + SEAM_AUTO_BACK_STEPS)
#define SEAM_AUTO_FRAMES    (SEAM_AUTO_BACK_END_FRAME + 3)
#define TURN_HANDOFF_BIOS_TICK_BUDGET 18
#define BIOS_TICKS_PER_DAY 0x1800B0UL
#define PIT_CHANNEL_0       0x40
#define PIT_COMMAND         0x43

#define SPEECH_COLUMNS          20
#define SPEECH_LINES            2
#define SPEECH_PADDING_X        12
#define SPEECH_PADDING_Y        6
#define SPEECH_GLYPH_HEIGHT     8
#define SPEECH_LINE_GAP         3
#define SPEECH_PIECE_COLUMNS    12
#define SPEECH_PIECE_ROWS       2
#define SPEECH_PIECES           \
    (SPEECH_PIECE_COLUMNS * SPEECH_PIECE_ROWS)
#define SPEECH_MAX_HEIGHT       \
    (SPEECH_PADDING_Y * 2 + SPEECH_LINES * SPEECH_GLYPH_HEIGHT + \
     (SPEECH_LINES - 1) * SPEECH_LINE_GAP)
#define SPEECH_MAX_WIDTH_BYTES  \
    (SPEECH_PIECE_COLUMNS * TILE_SIZE / 4)
#define SPEECH_BG_PLANE_BYTES   \
    (SPEECH_MAX_WIDTH_BYTES * SPEECH_MAX_HEIGHT)
#define SPEECH_BG_BYTES         (4 * SPEECH_BG_PLANE_BYTES)
#define SPEECH_TEXT_CHUNKS_PER_LINE (SPEECH_COLUMNS / 2)
#define SPEECH_TEXT_CHUNKS      \
    (SPEECH_LINES * SPEECH_TEXT_CHUNKS_PER_LINE)
#define SPEECH_TEXT_CHUNK_BYTES (TILE_SIZE * 8)
#define SPEECH_PLAYER_COLOR     25

#define CHEST_X             192
#define CHEST_Y             96

#define GARDEN_DOOR_TILE_X  35
#define GARDEN_DOOR_TILE_Y  7
#define GARDEN_DOOR_X       (GARDEN_DOOR_TILE_X * TILE_SIZE)
#define GARDEN_DOOR_Y       (GARDEN_DOOR_TILE_Y * TILE_SIZE)
#define HALL_DOOR_TILE_X    8
#define HALL_DOOR_X         (HALL_DOOR_TILE_X * TILE_SIZE)
#define HALL_DOOR_Y         (HALL_WORLD_HEIGHT - TILE_SIZE)
#define HALL_NORTH_DOOR_X   (HALL_DOOR_TILE_X * TILE_SIZE)
#define HALL_NORTH_DOOR_Y   0
#define TOWER_DOOR_TILE_X   8
#define TOWER_DOOR_X        (TOWER_DOOR_TILE_X * TILE_SIZE)
#define TOWER_NORTH_DOOR_Y  0
#define TOWER_SOUTH_DOOR_Y  (TOWER_WORLD_HEIGHT - TILE_SIZE)
#define GALLERY_DOOR_TILE_Y 3
#define GALLERY_DOOR_Y      (GALLERY_DOOR_TILE_Y * TILE_SIZE)
#define GALLERY_WEST_DOOR_X 0
#define GALLERY_EAST_DOOR_X (GALLERY_WORLD_WIDTH - TILE_SIZE)
#define GALLERY_SEAM_X      (GALLERY_EAST_DOOR_X - TILE_SIZE)
#define TOWER_SEAM_X        (TOWER_WORLD_WIDTH - TILE_SIZE)
#define TOWER_SEAM_Y        276
#define DOOR_WIDTH          (2 * TILE_SIZE)
#define SIDE_DOOR_HEIGHT    (2 * TILE_SIZE)

#define HUD_BLACK           32
#define HUD_BG              33
#define HUD_PANEL           34
#define HUD_EDGE            35
#define HUD_HEALTH          36
#define HUD_GOLD            37
#define HUD_KEY             38
#define HUD_TEXT            39

#define TILE_GRASS          0
#define TILE_PATH           1
#define TILE_FLOWERS        2
#define TILE_STONE          3
#define TILE_BRIDGE         4
#define TILE_DARK_STONE     5
#define TILE_HUD_KEY_OFF    6
#define TILE_HUD_KEY_ON     7
#define TILE_PADDING_BLACK  8

#define ROOM_GARDEN         1
#define ROOM_HALL           2
#define ROOM_TOWER          3
#define ROOM_GALLERY        4
#define ROOM_SHAFT          5
#define LEVEL_RPG_DEMO      1

#define NPC_GUIDE           1
#define NPC_MERCHANT        2
#define NPC_COMPANION       3
#define NPC_PICKPOCKET      4
#define NPC_GUARD           5
#define NPC_ARCHER          6
#define NPC_COURIER         7
#define NPC_ORACLE          8
#define NPC_DEFINITION_COUNT 8
#define NPC_SOCIAL_SERVICE_COUNT 6

#define NPC_SEEN_INTERACT   0x0001u
#define NPC_SEEN_TALK       0x0002u
#define NPC_SEEN_TRADE      0x0004u
#define NPC_SEEN_GIVE       0x0008u
#define NPC_SEEN_STEAL      0x0010u
#define NPC_SEEN_HINT       0x0020u
#define NPC_SEEN_QUEST      0x0040u
#define NPC_SEEN_ARRIVED    0x0080u
#define NPC_SEEN_MELEE      0x0100u
#define NPC_SEEN_RANGED     0x0200u
#define NPC_SEEN_CUSTOM     0x0400u
#define NPC_SEEN_REQUIRED   0x07FFu
#define NPC_BEHAVIORS_REQUIRED 0x7Fu

#define ENTRANCE_GARDEN_START        1
#define ENTRANCE_GARDEN_FROM_HALL    2
#define ENTRANCE_HALL_FROM_GARDEN    3
#define ENTRANCE_HALL_FROM_TOWER     4
#define ENTRANCE_TOWER_FROM_HALL     5
#define ENTRANCE_TOWER_FROM_GALLERY  6
#define ENTRANCE_GALLERY_FROM_TOWER  7
#define ENTRANCE_GARDEN_FROM_GALLERY 8
#define ENTRANCE_TOWER_FROM_GALLERY_SEAM 9
#define ENTRANCE_GALLERY_FROM_TOWER_SEAM 10
#define ENTRANCE_SHAFT_START 11

#define EXIT_GALLERY_NORTH_SEAM 7
#define EXIT_TOWER_SOUTH_SEAM   8

#define WORLD_FLAG_GARDEN_KEY  0
#define WORLD_FLAG_COUNT       8

typedef struct {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
} footprint_t;

typedef struct {
    uint32_t mismatches;
    uint16_t first_addr;
    uint8_t first_plane;
    uint8_t first_expected;
    uint8_t first_actual;
} turn_tile_verify_t;

typedef struct {
    uint8_t shadow;
    uint8_t top;
    uint8_t bottom;
    int16_t x;
    int16_t y;
    uint8_t plane;
    uint8_t facing;
} character_t;

typedef enum {
    ROOM_RENDER_HORIZONTAL = 0,
    ROOM_RENDER_VERTICAL
} room_render_mode_t;

typedef struct {
    const uint8_t *map;
    uint8_t style;
    room_render_mode_t render_mode;
    uint8_t tile_count;
    uint8_t scratch_slots;
    retro_pageflip_vertical_room_layout_t vertical_layout;
} room_content_t;

typedef struct {
    uint8_t full;
    int8_t delta_x;
    int8_t delta_y;
    int16_t tile_x;
    int16_t tile_y;
} page_tile_update_t;

typedef struct {
    character_t *speaker;
    character_t *queued_speaker;
    const char *remaining_text;
    const char *queued_text;
    char lines[SPEECH_LINES][SPEECH_COLUMNS + 1];
    uint16_t revision;
    uint8_t color;
    uint8_t queued_color;
    uint8_t piece_columns;
    uint8_t piece_count;
    uint8_t line_count;
    uint8_t height;
    uint8_t active;
    uint8_t queued;
} speech_overlay_t;

typedef struct {
    uint16_t vram;
    uint16_t revision;
    uint8_t piece_columns;
    uint8_t piece_count;
    uint8_t width_bytes;
    uint8_t height;
    uint8_t visible;
} speech_page_state_t;

static const retro_npc_definition_t g_npc_definitions[] = {
    { NPC_GUIDE, RETRO_NPC_BEHAVIOR_PATH, RETRO_NPC_FRIENDLY, 1,
      RETRO_NPC_SERVICE_TALK | RETRO_NPC_SERVICE_HINT,
      RETRO_NPC_SERVICE_HINT, 40, 0, 0, 0, 0, 0, 1 },
        { NPC_MERCHANT, RETRO_NPC_BEHAVIOR_WANDER, RETRO_NPC_FRIENDLY, 1,
      RETRO_NPC_SERVICE_TALK | RETRO_NPC_SERVICE_TRADE |
          RETRO_NPC_SERVICE_GIVE,
            RETRO_NPC_SERVICE_TRADE, 40, 0, 0, 0, 0, 24, 2 },
        { NPC_COMPANION, RETRO_NPC_BEHAVIOR_FOLLOW, RETRO_NPC_FRIENDLY, 2,
            RETRO_NPC_SERVICE_TALK | RETRO_NPC_SERVICE_GIVE |
                    RETRO_NPC_SERVICE_QUEST,
            RETRO_NPC_SERVICE_QUEST, 32, 0, 0, 0, 0, 0, 3 },
        { NPC_PICKPOCKET, RETRO_NPC_BEHAVIOR_FLEE, RETRO_NPC_NEUTRAL, 2,
            RETRO_NPC_SERVICE_TALK | RETRO_NPC_SERVICE_STEAL,
            RETRO_NPC_SERVICE_STEAL, 40, 80, 0, 0, 0, 0, 4 },
        { NPC_GUARD, RETRO_NPC_BEHAVIOR_GUARD, RETRO_NPC_HOSTILE, 1,
            RETRO_NPC_SERVICE_MELEE, 0, 0, 72, 12, 0, 50, 0, 5 },
        { NPC_ARCHER, RETRO_NPC_BEHAVIOR_IDLE, RETRO_NPC_HOSTILE, 0,
            RETRO_NPC_SERVICE_RANGED, 0, 0, 0, 0, 104, 70, 0, 6 },
        { NPC_COURIER, RETRO_NPC_BEHAVIOR_PATH, RETRO_NPC_FRIENDLY, 1,
            RETRO_NPC_SERVICE_TALK | RETRO_NPC_SERVICE_QUEST,
            RETRO_NPC_SERVICE_QUEST, 40, 0, 0, 0, 0, 0, 7 },
        { NPC_ORACLE, RETRO_NPC_BEHAVIOR_CUSTOM, RETRO_NPC_FRIENDLY, 1,
            RETRO_NPC_SERVICE_TALK | RETRO_NPC_SERVICE_HINT,
            RETRO_NPC_SERVICE_HINT, 40, 0, 0, 0, 0, 0, 8 }
};

        static const uint16_t g_npc_social_services[NPC_SOCIAL_SERVICE_COUNT] = {
            RETRO_NPC_SERVICE_TALK,
            RETRO_NPC_SERVICE_TRADE,
            RETRO_NPC_SERVICE_GIVE,
            RETRO_NPC_SERVICE_STEAL,
            RETRO_NPC_SERVICE_HINT,
            RETRO_NPC_SERVICE_QUEST
        };

static const retro_path_keyframe_t g_garden_guide_path[] = {
    { 104, 112, 0 }, { 104, 128, 48 }
};
static const retro_path_keyframe_t g_gallery_courier_path[] = {
    { 144, 48, 0 }, { 320, 48, 48 }
};

static retro_modex_tilemap_t g_tilemap;
static retro_pageflip_t g_pageflip;
static retro_viewport_t g_room_viewport;
static retro_modex_surface_t g_hud_surface;
static retro_sprite_batch_t g_batch;
static retro_sprite_batch_entry_t g_batch_vram[1];
static retro_sprite_batch_entry_ram_t g_batch_ram[BATCH_CAPACITY];

static retro_depth_scene_t g_depth_scene;
static retro_depth_item_t g_depth_items[DEPTH_CAPACITY];
static uint8_t g_depth_order[DEPTH_CAPACITY];
static uint8_t g_depth_positions[DEPTH_CAPACITY];
static retro_depth_sprite_t g_depth_sprites[DEPTH_CAPACITY];
static uint8_t g_part_count;
static int16_t g_page_tile_x[2];
static int16_t g_page_tile_y[2];
static uint8_t g_page_tiles_valid[2];

static uint8_t __far g_speech_backgrounds[2][SPEECH_BG_BYTES];
static uint8_t __far
    g_speech_text_pixels[SPEECH_TEXT_CHUNKS][SPEECH_TEXT_CHUNK_BYTES];
static retro_batch_draw_ram_precise_desc_t
    g_speech_text_descs[SPEECH_TEXT_CHUNKS];
static uint8_t g_speech_text_chunk_counts[SPEECH_LINES];
static speech_page_state_t g_speech_pages[2];
static speech_overlay_t g_speech;
static uint8_t __far g_interaction_marker_pixels[256];
static uint8_t __far g_interaction_marker_backgrounds[2][320];
static retro_pageflip_sprite_t g_interaction_marker;

static retro_level_t g_level;
static retro_goal_t g_goal;
static retro_world_t g_world;
static retro_npc_manager_t g_npc_manager;

static const retro_world_entrance_t g_entrances[] = {
        { ENTRANCE_GARDEN_START, ROOM_GARDEN,
            160, 72, RETRO_FACING_SOUTH },
        { ENTRANCE_GARDEN_FROM_HALL, ROOM_GARDEN,
            GARDEN_DOOR_X + 8, GARDEN_DOOR_Y + TILE_SIZE,
            RETRO_FACING_SOUTH },
        { ENTRANCE_HALL_FROM_GARDEN, ROOM_HALL,
            HALL_DOOR_X + 8, HALL_WORLD_HEIGHT - 64,
            RETRO_FACING_NORTH },
        { ENTRANCE_HALL_FROM_TOWER, ROOM_HALL,
            HALL_NORTH_DOOR_X + 8, TILE_SIZE,
            RETRO_FACING_SOUTH },
        { ENTRANCE_TOWER_FROM_HALL, ROOM_TOWER,
            TOWER_DOOR_X + 8, TOWER_WORLD_HEIGHT - 64,
            RETRO_FACING_NORTH },
        { ENTRANCE_TOWER_FROM_GALLERY, ROOM_TOWER,
            TOWER_DOOR_X + 8, 2 * TILE_SIZE,
            RETRO_FACING_SOUTH },
        { ENTRANCE_GALLERY_FROM_TOWER, ROOM_GALLERY,
            2 * TILE_SIZE, GALLERY_DOOR_Y,
            RETRO_FACING_EAST },
        { ENTRANCE_GARDEN_FROM_GALLERY, ROOM_GARDEN,
            GARDEN_DOOR_X + 8, GARDEN_DOOR_Y + TILE_SIZE,
            RETRO_FACING_SOUTH },
        { ENTRANCE_TOWER_FROM_GALLERY_SEAM, ROOM_TOWER,
            TOWER_SEAM_X, TOWER_SEAM_Y,
            RETRO_FACING_NORTH },
        { ENTRANCE_GALLERY_FROM_TOWER_SEAM, ROOM_GALLERY,
            GALLERY_SEAM_X, GALLERY_DOOR_Y,
            RETRO_FACING_SOUTH },
        { ENTRANCE_SHAFT_START, ROOM_SHAFT,
            SHAFT_TURN_X, TILE_SIZE, RETRO_FACING_SOUTH }
};

static const retro_world_exit_t g_exits[] = {
    { 1, ROOM_GARDEN, GARDEN_DOOR_X, GARDEN_DOOR_Y,
            DOOR_WIDTH, TILE_SIZE,
            LEVEL_RPG_DEMO, ROOM_HALL, ENTRANCE_HALL_FROM_GARDEN,
            WORLD_FLAG_GARDEN_KEY },
        { 2, ROOM_HALL, HALL_DOOR_X, HALL_DOOR_Y,
            DOOR_WIDTH, TILE_SIZE,
            LEVEL_RPG_DEMO, ROOM_GARDEN, ENTRANCE_GARDEN_FROM_HALL,
            RETRO_WORLD_FLAG_NONE },
        { 3, ROOM_HALL, HALL_NORTH_DOOR_X, HALL_NORTH_DOOR_Y,
            DOOR_WIDTH, TILE_SIZE,
            LEVEL_RPG_DEMO, ROOM_TOWER, ENTRANCE_TOWER_FROM_HALL,
            RETRO_WORLD_FLAG_NONE },
        { 4, ROOM_TOWER, TOWER_DOOR_X, TOWER_SOUTH_DOOR_Y,
            DOOR_WIDTH, TILE_SIZE,
            LEVEL_RPG_DEMO, ROOM_HALL, ENTRANCE_HALL_FROM_TOWER,
            RETRO_WORLD_FLAG_NONE },
        { 5, ROOM_TOWER, TOWER_DOOR_X, TOWER_NORTH_DOOR_Y,
            DOOR_WIDTH, TILE_SIZE,
            LEVEL_RPG_DEMO, ROOM_GALLERY, ENTRANCE_GALLERY_FROM_TOWER,
            RETRO_WORLD_FLAG_NONE },
        { 6, ROOM_GALLERY, GALLERY_WEST_DOOR_X, GALLERY_DOOR_Y,
            TILE_SIZE, SIDE_DOOR_HEIGHT,
            LEVEL_RPG_DEMO, ROOM_TOWER, ENTRANCE_TOWER_FROM_GALLERY,
            RETRO_WORLD_FLAG_NONE },
        { EXIT_GALLERY_NORTH_SEAM, ROOM_GALLERY,
            GALLERY_EAST_DOOR_X, GALLERY_DOOR_Y,
            TILE_SIZE, SIDE_DOOR_HEIGHT,
            LEVEL_RPG_DEMO, ROOM_TOWER,
            ENTRANCE_TOWER_FROM_GALLERY_SEAM,
            RETRO_WORLD_FLAG_NONE },
        { EXIT_TOWER_SOUTH_SEAM, ROOM_TOWER,
            TOWER_SEAM_X, TOWER_SEAM_Y,
            TILE_SIZE, SIDE_DOOR_HEIGHT,
            LEVEL_RPG_DEMO, ROOM_GALLERY,
            ENTRANCE_GALLERY_FROM_TOWER_SEAM,
            RETRO_WORLD_FLAG_NONE }
};

static const retro_world_level_t g_world_levels[] = {
        { LEVEL_RPG_DEMO, &g_level, g_entrances, 11, g_exits, 8 }
};

static uint8_t g_world_flags[(WORLD_FLAG_COUNT + 7) / 8];

static uint8_t g_room_map_garden[MAP_WIDTH * MAP_HEIGHT];
static uint8_t g_room_map_hall[HALL_MAP_WIDTH * HALL_MAP_HEIGHT];
static uint8_t g_room_map_tower[TOWER_MAP_WIDTH * TOWER_MAP_HEIGHT];
static uint8_t g_room_map_gallery[GALLERY_MAP_WIDTH * GALLERY_MAP_HEIGHT];
static uint8_t g_room_map_shaft[SHAFT_MAP_WIDTH * SHAFT_MAP_HEIGHT];
static uint8_t g_room_map_turn[TURN_MAP_WIDTH * TURN_MAP_HEIGHT];
static room_content_t g_room_content[5];
static room_content_t g_turn_content;
static retro_level_room_t g_rooms[5];
static retro_level_room_t g_turn_room;

static uint8_t g_tile_data[NUM_TILES][16][16];
static modex_tile_copy_desc_t __far
    g_turn_horizontal_tiles[TURN_HORIZONTAL_TILE_COUNT];
static uint8_t __far
    g_turn_packed_tiles[4][TURN_TILE_CACHE_PLANE_BYTES];
static uint8_t __far
    g_turn_vertical_tiles[4][TURN_TILE_CACHE_PLANE_BYTES];
static modex_tile_copy_desc_t __far
    g_turn_vertical_page_tiles[TURN_VERTICAL_TILE_COUNT];
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;
static uint16_t g_tile_cache[NUM_TILES];
static uint16_t g_screen_stride = HORIZONTAL_SCREEN_STRIDE;
static uint16_t g_tile_source_stride =
    RETRO_MODEX_SURFACE_PACKED_TILE_STRIDE;
static room_render_mode_t g_render_mode = ROOM_RENDER_HORIZONTAL;
static retro_vram_cache_t g_vram_cache;
static uint8_t g_room_map_columns;
static uint8_t g_room_map_rows;
static uint8_t g_room_pad_x;
static uint8_t g_room_pad_y;
static int16_t g_vertical_ring_phase;
static uint8_t g_transition_bridge_active;
static uint16_t g_transition_stage_row;
static const retro_world_exit_t *g_pending_exit;
static uint8_t g_bridge_transitions;
static uint8_t g_panned_bridge_transitions;
static uint8_t g_display_blanks;
static uint8_t g_directional_seam_transitions;
static uint8_t g_shaft_horizontal;
static uint8_t g_pending_shaft_orientation;
static uint8_t g_turn_mirror_pending;
static uint16_t g_turn_handoff_ticks_max;
static uint16_t g_turn_screen_jump_max;
static uint8_t g_turn_handoffs;
static uint8_t g_seam_spawn_pending;
static uint8_t g_seam_target_room;
static int16_t g_seam_spawn_x;
static int16_t g_seam_spawn_y;
static uint8_t g_seam_spawn_facing;

static int16_t camera_tile_index(int16_t camera_position);
static uint16_t positive_mod(int16_t value, uint16_t modulus);
static int16_t page_scroll_x(uint8_t page);
static int16_t page_scroll_y(uint8_t page);
static int player_in_shaft_bridge(void);
static int try_directional_room_exit(int16_t dx, int16_t dy);
static int switch_shaft_orientation(uint8_t horizontal);
static uint32_t read_bios_ticks(void);
static uint32_t elapsed_bios_ticks(uint32_t started, uint32_t ended);

static uint8_t __far g_character_pixels[3][CHARACTER_PARTS][256];
static uint8_t __far g_tree_pixels[TREE_PARTS][256];
static uint8_t __far g_arch_pixels[ARCH_PARTS][256];
static uint8_t __far g_chest_pixels[2][256];
static uint8_t g_large_sprite[48][32];

static character_t g_player;
static character_t g_npcs[2];
static retro_npc_t *g_npc_brains[2];
static footprint_t g_footprints[MAX_FOOTPRINTS];
static uint8_t g_footprint_count;
static int16_t g_camera_x;
static int16_t g_camera_y;
static int16_t g_max_camera_x;
static uint16_t g_frame;
static uint16_t g_total_depth_shifts;
static uint8_t g_max_visible;
static uint8_t g_auto_mode;
static uint8_t g_seam_auto_mode;
static uint8_t g_seam_auto_complete;
static uint8_t g_turn_verify_mode;
static uint8_t g_turn_packed_verified;
static uint8_t g_turn_interleaved_verified;
static turn_tile_verify_t g_turn_packed_verify;
static turn_tile_verify_t g_turn_interleaved_verify;
static uint8_t g_auto_failed;
static uint16_t g_profile_build_max;
static uint16_t g_profile_restore_max;
static uint16_t g_profile_tiles_max;
static uint16_t g_profile_save_draw_max;
static uint16_t g_profile_quiet_save_draw_max;
static uint16_t g_profile_speech_save_draw_max;
static uint16_t g_profile_steady_max;
static uint16_t g_profile_redraw_max;
static uint16_t g_profile_redraw_frames;
static uint16_t g_page_full_redraws;
static uint16_t g_page_edge_columns;
static uint16_t g_page_edge_rows;
static uint8_t g_chest_handle = RETRO_DEPTH_INVALID_HANDLE;
static uint8_t g_player_health = 24;
static uint8_t g_player_max_health = 24;
static uint16_t g_player_gold;
static uint8_t g_room_transitions;

static uint8_t g_hud_room = RETRO_WORLD_NO_ROOM;
static uint8_t g_hud_key = 0xFF;
static uint8_t g_hud_key_tile = 0xFF;
static uint16_t g_hud_gold = 0xFFFFu;
static uint16_t g_hud_updates;
static uint16_t g_hud_tile_updates;
static uint8_t g_hud_message_dirty;
static uint8_t g_npc_interactions;
static uint8_t g_npc_service_events;
static uint8_t g_npc_service_cursor[2];
static uint8_t g_npc_motion_seen;
static uint8_t g_npc_behavior_mask;
static uint16_t g_npc_event_mask;
static uint8_t g_npc_melee_events;
static uint8_t g_npc_ranged_events;
static uint8_t g_npc_arrivals;
static uint8_t g_npc_custom_events;
static uint8_t g_demo_trade_done;
static uint8_t g_demo_gift_received;
static uint8_t g_demo_theft_seen;
static uint8_t g_demo_quest_started;
static uint8_t g_demo_quest_done;
static uint8_t g_room_visit_mask;
static uint8_t g_small_room_centered;
static uint8_t g_tower_vertical_scroll_seen;
static uint8_t g_gallery_horizontal_scroll_seen;
static uint16_t g_player_speech_frames;
static uint16_t g_npc_speech_frames;
static uint8_t g_speech_max_pieces;
static uint8_t g_speech_continuations;
static uint16_t g_interaction_marker_frames;

static int16_t clamp_i16(int16_t value, int16_t minimum, int16_t maximum)
{
    if (value < minimum) return minimum;
    if (value > maximum) return maximum;
    return value;
}

static void draw_hud_background(void)
{
    retro_modex_surface_fill_rect(&g_hud_surface,
        0, 0, SCREEN_WIDTH, HUD_HEIGHT, HUD_BLACK);
    retro_modex_surface_fill_rect(&g_hud_surface,
        0, 0, SCREEN_WIDTH, 2, HUD_EDGE);
    retro_modex_surface_fill_rect(&g_hud_surface,
        4, 5, 92, 22, HUD_PANEL);
    retro_modex_surface_fill_rect(&g_hud_surface,
        6, 7, 88, 18, HUD_BG);
    retro_modex_surface_fill_rect(&g_hud_surface,
        100, 5, 84, 22, HUD_PANEL);
    retro_modex_surface_fill_rect(&g_hud_surface,
        102, 7, 80, 18, HUD_BG);
    retro_modex_surface_fill_rect(&g_hud_surface,
        188, 5, 128, 22, HUD_PANEL);
    retro_modex_surface_fill_rect(&g_hud_surface,
        190, 7, 124, 18, HUD_BG);
    retro_modex_surface_fill_rect(&g_hud_surface,
        0, 30, SCREEN_WIDTH, 2, HUD_EDGE);
}

static void draw_hud_key_tile(uint8_t key_open)
{
    uint8_t tile = key_open ? TILE_HUD_KEY_ON : TILE_HUD_KEY_OFF;

        if (retro_modex_surface_draw_tile(&g_hud_surface, 296, 8,
            g_tile_cache[tile], g_tile_source_stride)) {
        g_hud_key_tile = key_open;
        g_hud_tile_updates++;
    }
}

static void draw_hud_values(void)
{
    char health[9] = "HP 00/00";
    char gold[9] = "GOLD 000";
    char status_line[40];
    const char *room_name;
    const char *quest_text;
    size_t status_length;
    uint8_t key_open = (uint8_t)retro_world_get_flag(
        &g_world, WORLD_FLAG_GARDEN_KEY);
    uint8_t room_id = retro_world_get_current_room_id(&g_world);
    uint16_t shown_gold = g_player_gold > 999 ? 999 : g_player_gold;

    health[3] = (char)('0' + (g_player_health / 10));
    health[4] = (char)('0' + (g_player_health % 10));
    health[6] = (char)('0' + (g_player_max_health / 10));
    health[7] = (char)('0' + (g_player_max_health % 10));
    gold[5] = (char)('0' + (shown_gold / 100));
    gold[6] = (char)('0' + ((shown_gold / 10) % 10));
    gold[7] = (char)('0' + (shown_gold % 10));
    room_name = room_id == ROOM_GARDEN ? "GARDEN      " :
                room_id == ROOM_HALL ? "STONE HALL  " :
                room_id == ROOM_TOWER ? "NARROW TOWER" :
                room_id == ROOM_GALLERY ? "LONG GALLERY" :
                "TURN SHAFT  ";
    quest_text = key_open
        ? "ITEM: GARDEN KEY  CHEST OPEN"
        : "QUEST: FIND THE GARDEN KEY";
    status_length = strlen(quest_text);
    if (status_length > 39) status_length = 39;
    memset(status_line, ' ', 39);
    memcpy(status_line, quest_text, status_length);
    status_line[39] = '\0';

    retro_text_draw_string_modex_3x5_opaque(
        10 * g_screen_stride + 2, health, HUD_HEALTH, HUD_BG,
        g_screen_stride);
    retro_text_draw_string_modex_3x5_opaque(
        10 * g_screen_stride + 26, gold, HUD_GOLD, HUD_BG,
        g_screen_stride);
    retro_text_draw_string_modex_3x5_opaque(
        10 * g_screen_stride + 49, room_name, HUD_TEXT, HUD_BG,
        g_screen_stride);
    retro_text_draw_string_modex_3x5_opaque(
        18 * g_screen_stride + 2, status_line,
        key_open ? HUD_KEY : HUD_TEXT, HUD_BG, g_screen_stride);

    g_hud_room = room_id;
    g_hud_key = key_open;
    g_hud_gold = g_player_gold;
    g_hud_message_dirty = 0;
    g_hud_updates++;
}

static void update_hud(void)
{
    uint8_t key_open = (uint8_t)retro_world_get_flag(
        &g_world, WORLD_FLAG_GARDEN_KEY);

    if (g_hud_key_tile != key_open)
        draw_hud_key_tile(key_open);

    if (g_hud_room != retro_world_get_current_room_id(&g_world) ||
        g_hud_key != key_open || g_hud_gold != g_player_gold ||
        g_hud_message_dirty)
        draw_hud_values();
}

static void set_palette(void)
{
    retro_modex_palette_set(0, 0, 0, 0);
    retro_modex_palette_set(1, 7, 20, 12);
    retro_modex_palette_set(2, 9, 25, 14);
    retro_modex_palette_set(3, 12, 31, 16);
    retro_modex_palette_set(4, 18, 37, 18);
    retro_modex_palette_set(5, 34, 27, 13);
    retro_modex_palette_set(6, 43, 35, 18);
    retro_modex_palette_set(7, 52, 46, 28);
    retro_modex_palette_set(8, 24, 25, 28);
    retro_modex_palette_set(9, 31, 33, 36);
    retro_modex_palette_set(10, 39, 41, 43);
    retro_modex_palette_set(11, 47, 49, 50);
    retro_modex_palette_set(12, 8, 10, 13);
    retro_modex_palette_set(13, 17, 19, 23);
    retro_modex_palette_set(14, 28, 30, 35);
    retro_modex_palette_set(15, 45, 47, 52);
    retro_modex_palette_set(16, 5, 8, 8);
    retro_modex_palette_set(17, 18, 7, 5);
    retro_modex_palette_set(18, 34, 11, 7);
    retro_modex_palette_set(19, 51, 22, 9);
    retro_modex_palette_set(20, 62, 41, 18);
    retro_modex_palette_set(21, 7, 15, 33);
    retro_modex_palette_set(22, 10, 25, 49);
    retro_modex_palette_set(23, 19, 39, 60);
    retro_modex_palette_set(24, 49, 50, 56);
    retro_modex_palette_set(25, 61, 55, 40);
    retro_modex_palette_set(26, 40, 8, 22);
    retro_modex_palette_set(27, 57, 15, 34);
    retro_modex_palette_set(28, 63, 38, 48);
    retro_modex_palette_set(29, 22, 12, 31);
    retro_modex_palette_set(30, 35, 18, 48);
    retro_modex_palette_set(31, 50, 31, 61);
    retro_modex_palette_set(HUD_BLACK, 2, 4, 6);
    retro_modex_palette_set(HUD_BG, 6, 9, 12);
    retro_modex_palette_set(HUD_PANEL, 12, 16, 19);
    retro_modex_palette_set(HUD_EDGE, 27, 33, 35);
    retro_modex_palette_set(HUD_HEALTH, 58, 19, 19);
    retro_modex_palette_set(HUD_GOLD, 61, 45, 16);
    retro_modex_palette_set(HUD_KEY, 18, 51, 43);
    retro_modex_palette_set(HUD_TEXT, 48, 52, 52);
}

static void build_tiles(void)
{
    int tile;
    int y;
    int x;

    memset(g_tile_data, 0, sizeof(g_tile_data));
    for (tile = 0; tile < NUM_TILES; tile++) {
        for (y = 0; y < 16; y++) {
            for (x = 0; x < 16; x++) {
                uint8_t color;
                if (tile == TILE_GRASS)
                    color = (uint8_t)(1 + ((x + y * 3) & 3));
                else if (tile == TILE_PATH)
                    color = (uint8_t)(5 + (((x ^ y) >> 2) & 1));
                else if (tile == TILE_FLOWERS)
                    color = ((x * 5 + y * 3) % 29 == 0) ? 28 :
                            (uint8_t)(2 + ((x + y) & 1));
                else if (tile == TILE_STONE)
                    color = (uint8_t)(8 + ((x / 4 + y / 4) & 3));
                else if (tile == TILE_BRIDGE)
                    color = (uint8_t)(6 + ((x / 4) & 1));
                else if (tile == TILE_DARK_STONE)
                    color = (uint8_t)(12 + ((x / 8 + y / 4) & 3));
                else if (tile == TILE_HUD_KEY_OFF)
                    color = (x == 0 || x == 15 || y == 0 || y == 15)
                        ? HUD_PANEL : HUD_BG;
                else if (tile == TILE_HUD_KEY_ON)
                    color = ((y >= 7 && y <= 9 && x >= 3 && x <= 12) ||
                             (x >= 3 && x <= 5 && y >= 5 && y <= 11) ||
                             (x >= 10 && x <= 12 && y >= 9 && y <= 12))
                        ? HUD_KEY : HUD_BG;
                else
                    color = 0;
                g_tile_data[tile][y][x] = color;
            }
        }
    }
}

static int padding_tile_is_black(void)
{
    int y;
    int x;

    for (y = 0; y < TILE_SIZE; y++) {
        for (x = 0; x < TILE_SIZE; x++) {
            if (g_tile_data[TILE_PADDING_BLACK][y][x] != 0) return 0;
        }
    }
    return 1;
}

static void build_room_maps(void)
{
    int x;
    int y;

    for (y = 0; y < MAP_HEIGHT; y++) {
        for (x = 0; x < MAP_WIDTH; x++) {
            uint8_t garden = TILE_GRASS;

            if (x >= 9 && x <= 12) garden = TILE_PATH;
            if (y >= 7 && y <= 8 && x >= 12 && x <= 39)
                garden = TILE_PATH;
            if ((x + y * 7) % 31 == 0) garden = TILE_FLOWERS;
            if (y >= BRIDGE_TOP / TILE_SIZE &&
                y < BRIDGE_BOTTOM / TILE_SIZE &&
                x >= BRIDGE_LEFT / TILE_SIZE &&
                x < BRIDGE_RIGHT / TILE_SIZE)
                garden = TILE_BRIDGE;
            if (x >= 31 && x <= 40 && y >= 4 && y <= 9)
                garden = TILE_DARK_STONE;
            if (y == GARDEN_DOOR_TILE_Y &&
                x >= GARDEN_DOOR_TILE_X &&
                x < GARDEN_DOOR_TILE_X + 2)
                garden = TILE_STONE;

            g_room_map_garden[y * MAP_WIDTH + x] = garden;
        }
    }

    for (y = 0; y < HALL_MAP_HEIGHT; y++) {
        for (x = 0; x < HALL_MAP_WIDTH; x++) {
            uint8_t hall = TILE_STONE;

            if (x == 0 || x == HALL_MAP_WIDTH - 1 ||
                y == 0 || y == HALL_MAP_HEIGHT - 1)
                hall = TILE_DARK_STONE;
            else if ((x & 3) == 0 && (y & 3) == 0)
                hall = TILE_BRIDGE;
            if (y == HALL_MAP_HEIGHT - 1 &&
                x >= HALL_DOOR_TILE_X &&
                x < HALL_DOOR_TILE_X + 2)
                hall = TILE_BRIDGE;
            if (y == 0 && x >= HALL_DOOR_TILE_X &&
                x < HALL_DOOR_TILE_X + 2)
                hall = TILE_BRIDGE;

            g_room_map_hall[y * HALL_MAP_WIDTH + x] = hall;
        }
    }

    for (y = 0; y < TOWER_MAP_HEIGHT; y++) {
        for (x = 0; x < TOWER_MAP_WIDTH; x++) {
            uint8_t tower = TILE_STONE;

            if (x == 0 || x == TOWER_MAP_WIDTH - 1 ||
                y == 0 || y == TOWER_MAP_HEIGHT - 1)
                tower = TILE_DARK_STONE;
            else if (x == TOWER_DOOR_TILE_X ||
                     x == TOWER_DOOR_TILE_X + 1)
                tower = TILE_BRIDGE;
            else if ((x + y * 3) % 17 == 0)
                tower = TILE_FLOWERS;
            if ((y == 0 || y == TOWER_MAP_HEIGHT - 1) &&
                x >= TOWER_DOOR_TILE_X &&
                x < TOWER_DOOR_TILE_X + 2)
                tower = TILE_BRIDGE;
            if (x >= TOWER_MAP_WIDTH - 2) tower = TILE_BRIDGE;

            g_room_map_tower[y * TOWER_MAP_WIDTH + x] = tower;
        }
    }

    for (y = 0; y < GALLERY_MAP_HEIGHT; y++) {
        for (x = 0; x < GALLERY_MAP_WIDTH; x++) {
            uint8_t gallery = TILE_STONE;

            if (x == 0 || x == GALLERY_MAP_WIDTH - 1 ||
                y == 0 || y == GALLERY_MAP_HEIGHT - 1)
                gallery = TILE_DARK_STONE;
            else if (y == GALLERY_DOOR_TILE_Y ||
                     y == GALLERY_DOOR_TILE_Y + 1)
                gallery = TILE_BRIDGE;
            else if ((x * 5 + y) % 23 == 0)
                gallery = TILE_FLOWERS;
            if ((x == 0 || x == GALLERY_MAP_WIDTH - 1) &&
                y >= GALLERY_DOOR_TILE_Y &&
                y < GALLERY_DOOR_TILE_Y + 2)
                gallery = TILE_BRIDGE;

            g_room_map_gallery[y * GALLERY_MAP_WIDTH + x] = gallery;
        }
    }

    for (y = 0; y < SHAFT_MAP_HEIGHT; y++) {
        for (x = 0; x < SHAFT_MAP_WIDTH; x++) {
            uint8_t shaft = TILE_STONE;

            if (x == 0 || x == SHAFT_MAP_WIDTH - 1 ||
                y == 0 || y == SHAFT_MAP_HEIGHT - 1)
                shaft = TILE_DARK_STONE;
            if (y <= SHAFT_TURN_TILE_Y + 1 &&
                x >= SHAFT_TURN_TILE_X - 1 &&
                x <= SHAFT_TURN_TILE_X + 1)
                shaft = TILE_BRIDGE;
            if (y >= SHAFT_TURN_TILE_Y &&
                y <= SHAFT_TURN_TILE_Y + 1 &&
                x >= SHAFT_TURN_TILE_X - 1)
                shaft = TILE_BRIDGE;
            g_room_map_shaft[y * SHAFT_MAP_WIDTH + x] = shaft;
        }
    }

    for (y = 0; y < TURN_MAP_HEIGHT; y++) {
        for (x = 0; x < TURN_MAP_WIDTH; x++) {
            uint8_t turn;

            if (x < SHAFT_MAP_WIDTH) {
                turn = g_room_map_shaft[
                    (TURN_SOURCE_TILE_Y + y) * SHAFT_MAP_WIDTH + x];
            } else {
                turn = TILE_STONE;
                if (y == TURN_MAP_HEIGHT - 1 || x == TURN_MAP_WIDTH - 1)
                    turn = TILE_DARK_STONE;
                if (y >= TURN_TURN_TILE_Y &&
                    y <= TURN_TURN_TILE_Y + 1)
                    turn = TILE_BRIDGE;
            }
            g_room_map_turn[y * TURN_MAP_WIDTH + x] = turn;
        }
    }
}

static void build_turn_preload(void)
{
    uint8_t plane;
    uint8_t tile;
    uint16_t y;
    uint16_t byte_x;

    memset(g_turn_packed_tiles, 0, sizeof(g_turn_packed_tiles));
    memset(g_turn_vertical_tiles, 0, sizeof(g_turn_vertical_tiles));
    for (plane = 0; plane < 4; plane++) {
        for (tile = 0; tile < NUM_TILES; tile++) {
            for (y = 0; y < TILE_SIZE; y++) {
                for (byte_x = 0; byte_x < 4; byte_x++) {
                    uint8_t pixel = g_tile_data[tile][y]
                        [byte_x * 4 + plane];

                    g_turn_packed_tiles[plane][
                        tile * 64 + y * 4 + byte_x] = pixel;
                    g_turn_vertical_tiles[plane][
                        y * TURN_VERTICAL_TILE_WIDTH + tile * 4 +
                        byte_x] = pixel;
                }
            }
        }
    }
}

static void convert_sprite(uint8_t __far *pixels)
{
    retro_sprite_linear_to_plane_major(pixels, 256);
}

static character_t *speech_character_for_npc(const retro_npc_t *npc)
{
    if (npc == g_npc_brains[0]) return &g_npcs[0];
    if (npc == g_npc_brains[1]) return &g_npcs[1];
    return NULL;
}

static uint8_t speech_color_for_npc(uint8_t type)
{
    switch (type) {
    case NPC_GUIDE: return 20;
    case NPC_MERCHANT: return 28;
    case NPC_COMPANION: return 23;
    case NPC_PICKPOCKET: return 27;
    case NPC_GUARD: return HUD_HEALTH;
    case NPC_ARCHER: return HUD_GOLD;
    case NPC_COURIER: return HUD_KEY;
    default: return 31;
    }
}

static const char *speech_wrap_page(
    const char *text,
    char lines[SPEECH_LINES][SPEECH_COLUMNS + 1],
    uint8_t lengths[SPEECH_LINES],
    uint8_t *line_count)
{
    uint8_t line = 0;
    uint8_t column = 0;

    memset(lines, 0, SPEECH_LINES * (SPEECH_COLUMNS + 1));
    lengths[0] = lengths[1] = 0;
    while (*text && line < SPEECH_LINES) {
        uint16_t word_length = 0;

        while (*text == ' ' || *text == '\n') text++;
        if (!*text) break;
        while (text[word_length] && text[word_length] != ' ' &&
               text[word_length] != '\n')
            word_length++;
        if (column && column + 1 + word_length > SPEECH_COLUMNS) {
            lengths[line] = column;
            line++;
            column = 0;
            continue;
        }
        if (column) lines[line][column++] = ' ';
        while (word_length && line < SPEECH_LINES) {
            uint8_t room = (uint8_t)(SPEECH_COLUMNS - column);
            uint8_t copy = word_length < room
                ? (uint8_t)word_length : room;

            memcpy(&lines[line][column], text, copy);
            column = (uint8_t)(column + copy);
            text += copy;
            word_length -= copy;
            if (word_length) {
                lengths[line] = column;
                line++;
                column = 0;
            }
        }
    }
    if (line < SPEECH_LINES && column) {
        lengths[line] = column;
        line++;
    }
    while (*text == ' ' || *text == '\n') text++;
    *line_count = line;
    return text;
}

static void speech_advance_revision(void)
{
    g_speech.revision++;
    if (!g_speech.revision) {
        g_speech.revision = 1;
        g_speech_pages[0].revision = 0;
        g_speech_pages[1].revision = 0;
    }
}

static void speech_prepare_pixels(void)
{
    const retro_font_t *font = retro_font_get_bios_8x8();
    uint8_t line;

    memset(g_speech_text_pixels, 0, sizeof(g_speech_text_pixels));
    for (line = 0; line < g_speech.line_count; line++) {
        uint8_t length = (uint8_t)strlen(g_speech.lines[line]);
        uint8_t chunk_count = (uint8_t)((length + 1u) / 2u);
        uint8_t chunk;

        g_speech_text_chunk_counts[line] = chunk_count;
        for (chunk = 0; chunk < chunk_count; chunk++) {
            uint8_t character_in_chunk;
            uint8_t __far *pixels = g_speech_text_pixels[
                (uint8_t)(line * SPEECH_TEXT_CHUNKS_PER_LINE + chunk)];

            for (character_in_chunk = 0;
                 character_in_chunk < 2;
                 character_in_chunk++) {
                uint8_t column = (uint8_t)(chunk * 2u +
                                            character_in_chunk);
                uint8_t character;
                const uint8_t __far *glyph;
                uint8_t row;

                if (column >= length) continue;
                character = (uint8_t)g_speech.lines[line][column];
                if (character < font->first_char ||
                    character > font->last_char)
                    character = '?';
                glyph = font->data +
                    (uint16_t)(character - font->first_char) * 8u;
                for (row = 0; row < 8; row++) {
                    uint8_t pixel;

                    for (pixel = 0; pixel < 8; pixel++) {
                        uint8_t x;

                        if (!(glyph[row] & (uint8_t)(0x80u >> pixel)))
                            continue;
                        x = (uint8_t)(character_in_chunk * 8u + pixel);
                        pixels[(uint16_t)row * TILE_SIZE +
                               (uint16_t)(x & 3u) * 4u + (x >> 2)] =
                            g_speech.color;
                    }
                }
            }
        }
    }
}

static void speech_prepare_text(const char *text)
{
    uint8_t lengths[SPEECH_LINES];
    uint8_t max_length;
    uint8_t required_width;

    g_speech.remaining_text = speech_wrap_page(
        text, g_speech.lines, lengths, &g_speech.line_count);
    max_length = lengths[0] > lengths[1] ? lengths[0] : lengths[1];
    required_width = (uint8_t)(max_length * 8u +
                               SPEECH_PADDING_X * 2u);
    g_speech.piece_columns = (uint8_t)(
        (required_width + TILE_SIZE - 1u) / TILE_SIZE);
    if (!g_speech.piece_columns) g_speech.piece_columns = 1;
    if (g_speech.piece_columns > SPEECH_PIECE_COLUMNS)
        g_speech.piece_columns = SPEECH_PIECE_COLUMNS;
    g_speech.height = (uint8_t)(SPEECH_PADDING_Y * 2u +
        g_speech.line_count * SPEECH_GLYPH_HEIGHT +
        (g_speech.line_count - 1u) * SPEECH_LINE_GAP);
    g_speech.piece_count = (uint8_t)(
        g_speech.piece_columns *
        ((g_speech.height + TILE_SIZE - 1u) / TILE_SIZE));
    if (g_speech.piece_count > g_speech_max_pieces)
        g_speech_max_pieces = g_speech.piece_count;
    speech_prepare_pixels();
}

static void speech_activate(character_t *speaker, uint8_t color,
                            const char *text)
{
    if (text) {
        while (*text == ' ' || *text == '\n') text++;
    }
    g_speech.speaker = speaker;
    g_speech.color = color;
    g_speech.active = speaker && text && *text;
    if (g_speech.active) speech_prepare_text(text);
    speech_advance_revision();
}

static void speech_begin_exchange(const retro_npc_event_t *event,
                                  const char *player_text,
                                  const char *npc_text)
{
    character_t *npc = speech_character_for_npc(event->npc);

    g_speech.queued = 0;
    speech_activate(&g_player, SPEECH_PLAYER_COLOR, player_text);
    if (npc && npc_text) {
        g_speech.queued_speaker = npc;
        g_speech.queued_text = npc_text;
        g_speech.queued_color = speech_color_for_npc(
            event->npc->definition->type);
        g_speech.queued = 1;
    }
}

static void speech_show_npc(const retro_npc_event_t *event,
                            const char *text)
{
    g_speech.queued = 0;
    speech_activate(speech_character_for_npc(event->npc),
                    speech_color_for_npc(event->npc->definition->type),
                    text);
}

static void speech_count_frame(void)
{
    if (!g_speech.active) return;
    if (g_speech.speaker == &g_player) {
        if (g_player_speech_frames != 0xFFFFu) g_player_speech_frames++;
    } else if (g_npc_speech_frames != 0xFFFFu) {
        g_npc_speech_frames++;
    }
}

static void speech_advance(void)
{
    if (!g_speech.active) return;
    if (g_speech.remaining_text && *g_speech.remaining_text) {
        speech_prepare_text(g_speech.remaining_text);
        g_speech_continuations++;
        speech_advance_revision();
        return;
    }
    if (g_speech.queued) {
        character_t *speaker = g_speech.queued_speaker;
        const char *text = g_speech.queued_text;
        uint8_t color = g_speech.queued_color;

        g_speech.queued = 0;
        speech_activate(speaker, color, text);
    } else {
        g_speech.active = 0;
        speech_advance_revision();
    }
}

static void speech_reset(void)
{
    memset(&g_speech, 0, sizeof(g_speech));
    memset(g_speech_pages, 0, sizeof(g_speech_pages));
    g_speech.revision = 1;
}

static void speech_init(void)
{
    speech_reset();
}

static void speech_restore_page(uint8_t page)
{
    speech_page_state_t *state = &g_speech_pages[page];

    if (state->revision == g_speech.revision || !state->visible) return;
    modex_restore_bg_ram_rect(
        state->vram, g_speech_backgrounds[page],
        state->width_bytes, state->height, g_screen_stride);
    state->visible = 0;
}

static void speech_restore_corner_pixel(uint8_t page,
                                        uint8_t x, uint8_t y,
                                        uint8_t plane,
                                        uint8_t __far *vram)
{
    speech_page_state_t *state = &g_speech_pages[page];
    uint8_t byte_column = (uint8_t)(x >> 2);
    uint16_t plane_bytes = (uint16_t)state->width_bytes * state->height;

    if ((x & 3u) != plane) return;
    vram[state->vram +
         (uint16_t)y * g_screen_stride + byte_column] =
        g_speech_backgrounds[page][
            (uint16_t)plane * plane_bytes +
            (uint16_t)y * state->width_bytes + byte_column];
}

static void speech_patch_rounded_corners(uint8_t page)
{
    static const uint8_t corner_width[4] = { 5, 3, 2, 1 };
    speech_page_state_t *state = &g_speech_pages[page];
    uint8_t last_x = (uint8_t)(state->piece_columns * TILE_SIZE - 1u);
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint8_t plane;

    for (plane = 0; plane < 4; plane++) {
        uint8_t distance;

        modex_set_plane_read_write(plane);
        for (distance = 0; distance < 4; distance++) {
            uint8_t x;
            uint8_t bottom_y = (uint8_t)(
                state->height - 1u - distance);

            for (x = 0; x < corner_width[distance]; x++) {
                speech_restore_corner_pixel(
                    page, x, distance, plane, vram);
                speech_restore_corner_pixel(
                    page, (uint8_t)(last_x - x),
                    distance, plane, vram);
                speech_restore_corner_pixel(
                    page, x, bottom_y, plane, vram);
                speech_restore_corner_pixel(
                    page, (uint8_t)(last_x - x), bottom_y,
                    plane, vram);
            }
        }
    }
    modex_restore_all_planes();
}

static void speech_get_position(uint8_t page,
                                int16_t *screen_x, int16_t *screen_y)
{
    int16_t width = (int16_t)g_speech.piece_columns * TILE_SIZE;
    uint8_t alignment;

    *screen_x = g_speech.speaker->x - g_camera_x +
                CHARACTER_GROUND_X - width / 2;
    if (*screen_x < 0) *screen_x = 0;
    if (*screen_x + width > SCREEN_WIDTH)
        *screen_x = SCREEN_WIDTH - width;
    alignment = (uint8_t)((page_scroll_x(page) + *screen_x) & 3);
    if (*screen_x >= alignment)
        *screen_x -= alignment;
    else
        *screen_x += (uint8_t)(4 - alignment);
    *screen_y = g_speech.speaker->y - g_camera_y -
                g_speech.height - 8;
    if (*screen_y < 0)
        *screen_y = g_speech.speaker->y - g_camera_y + 34;
    if (*screen_y > GAME_HEIGHT - g_speech.height)
        *screen_y = GAME_HEIGHT - g_speech.height;
    if (*screen_y < 0) *screen_y = 0;
}

static void speech_draw_page(uint8_t page,
                             retro_depth_batch_stats_t *stats)
{
    speech_page_state_t *state = &g_speech_pages[page];
    int16_t screen_x;
    int16_t screen_y;
    uint8_t x_offset;
    uint8_t descriptor_count;
    uint8_t line;
    uint8_t plane;

    if (state->revision == g_speech.revision) return;
    if (!g_speech.active || !g_speech.speaker) {
        state->visible = 0;
        state->piece_count = 0;
        state->revision = g_speech.revision;
        return;
    }

    speech_get_position(page, &screen_x, &screen_y);
    state->piece_columns = g_speech.piece_columns;
    state->piece_count = g_speech.piece_count;
    state->width_bytes = (uint8_t)(state->piece_columns * TILE_SIZE / 4);
    state->height = g_speech.height;
    state->vram = retro_pageflip_calc_sprite_vram_ex(
        &g_pageflip, page, screen_x, screen_y,
        page_scroll_x(page), page_scroll_y(page), &x_offset);
    if (x_offset) g_auto_failed = 1;
    stats->submitted = (uint8_t)(stats->submitted + state->piece_count);
    modex_save_bg_ram_rect(
        state->vram, g_speech_backgrounds[page],
        state->width_bytes, state->height, g_screen_stride);
    modex_fill_rect_bytes(
        state->vram, state->width_bytes, state->height,
        g_screen_stride, 0);
    speech_patch_rounded_corners(page);
    descriptor_count = 0;
    for (line = 0; line < g_speech.line_count; line++) {
        uint8_t chunk;

        for (chunk = 0; chunk < g_speech_text_chunk_counts[line]; chunk++) {
            retro_batch_draw_ram_precise_desc_t *descriptor =
                &g_speech_text_descs[descriptor_count++];

            descriptor->dest_vram = state->vram +
                (uint16_t)(SPEECH_PADDING_Y +
                    line * (SPEECH_GLYPH_HEIGHT + SPEECH_LINE_GAP)) *
                    g_screen_stride +
                SPEECH_PADDING_X / 4u + (uint16_t)chunk * 4u;
            descriptor->x_offset = 0;
            descriptor->rows = SPEECH_GLYPH_HEIGHT;
            descriptor->src_ram = g_speech_text_pixels[
                (uint8_t)(line * SPEECH_TEXT_CHUNKS_PER_LINE + chunk)];
        }
    }
    for (plane = 0; plane < 4; plane++) {
        modex_set_plane_read_write(plane);
        modex_batch_draw_opaque_ram_one_plane(
            (retro_batch_draw_ram_precise_desc_t __far *)
                g_speech_text_descs,
            descriptor_count, g_screen_stride, TILE_SIZE, plane);
    }
    modex_restore_all_planes();
    state->visible = 1;
    state->revision = g_speech.revision;
}

static int speech_pages_current(void)
{
    return g_speech_pages[0].revision == g_speech.revision &&
           g_speech_pages[1].revision == g_speech.revision;
}

static int speech_blocks_game(void)
{
    return g_speech.active || !speech_pages_current();
}

static void build_character(uint8_t style,
                            uint8_t __far parts[CHARACTER_PARTS][256])
{
    int x;
    int y;
    uint8_t body;
    uint8_t trim;
    uint8_t hair;

    body = style == 0 ? 22 : (style == 1 ? 27 : 30);
    trim = style == 0 ? 23 : (style == 1 ? 28 : 31);
    hair = style == 2 ? 25 : 17;
    memset(parts, 0, CHARACTER_PARTS * 256);

    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            if (y >= 11 && y <= 14 && x >= 3 && x <= 12 &&
                ((x - 7) * (x - 7) + (y - 13) * (y - 13) < 28))
                parts[0][y * 16 + x] = 16;

            if (y >= 2 && y <= 8 && x >= 4 && x <= 11)
                parts[1][y * 16 + x] = 20;
            if (y >= 1 && y <= 4 && x >= 4 && x <= 11)
                parts[1][y * 16 + x] = hair;
            if (y >= 8 && y <= 15 && x >= 3 && x <= 12)
                parts[1][y * 16 + x] = body;
            if (y >= 10 && y <= 12 && (x == 2 || x == 13))
                parts[1][y * 16 + x] = trim;

            if (y <= 8 && x >= 3 && x <= 12)
                parts[2][y * 16 + x] = body;
            if (y >= 5 && y <= 12 &&
                ((x >= 4 && x <= 6) || (x >= 9 && x <= 11)))
                parts[2][y * 16 + x] = trim;
            if (y >= 13 &&
                ((x >= 3 && x <= 6) || (x >= 9 && x <= 12)))
                parts[2][y * 16 + x] = 12;
        }
    }

    convert_sprite(parts[0]);
    convert_sprite(parts[1]);
    convert_sprite(parts[2]);
}

static void build_tree(void)
{
    int x;
    int y;
    int part_x;
    int part_y;
    int part;

    memset(g_large_sprite, 0, sizeof(g_large_sprite));
    for (y = 0; y < 48; y++) {
        for (x = 0; x < 32; x++) {
            int dx = x - 15;
            int dy = y - 17;
            if (y < 34 && dx * dx * 2 + dy * dy < 360)
                g_large_sprite[y][x] = (uint8_t)(2 + ((x + y) & 3));
            if (y >= 22 && y < 47 && x >= 12 && x <= 19)
                g_large_sprite[y][x] = (uint8_t)(17 + ((x + y) & 1));
            if (y >= 39 && x >= 8 && x <= 23 &&
                (x == 8 || x == 23 || y >= 44))
                g_large_sprite[y][x] = 18;
        }
    }

    for (part = 0; part < TREE_PARTS; part++) {
        part_x = (part & 1) * 16;
        part_y = (part >> 1) * 16;
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++)
                g_tree_pixels[part][y * 16 + x] =
                    g_large_sprite[part_y + y][part_x + x];
        convert_sprite(g_tree_pixels[part]);
    }
}

static void build_arch(void)
{
    int part;
    int x;
    int y;

    memset(g_arch_pixels, 0, sizeof(g_arch_pixels));
    for (part = 0; part < ARCH_PARTS; part++) {
        for (y = 0; y < 16; y++) {
            for (x = 0; x < 16; x++) {
                int global_x = part * 16 + x;
                if (y < 5 || global_x < 4 || global_x > 27)
                    g_arch_pixels[part][y * 16 + x] =
                        (uint8_t)(13 + ((global_x / 4 + y / 3) & 2));
            }
        }
        convert_sprite(g_arch_pixels[part]);
    }
}

static void build_chest(void)
{
    int state;
    int x;
    int y;

    memset(g_chest_pixels, 0, sizeof(g_chest_pixels));
    for (state = 0; state < 2; state++) {
        for (y = 0; y < 16; y++) {
            for (x = 0; x < 16; x++) {
                uint8_t color = 0;
                if (y >= 6 && y <= 14 && x >= 2 && x <= 13)
                    color = (uint8_t)(state ? 6 : 18);
                if (y == 6 || y == 14 || x == 2 || x == 13)
                    color = (uint8_t)(state ? 7 : 20);
                if (!state && y >= 3 && y <= 6 && x >= 3 && x <= 12)
                    color = 19;
                if (state && y >= 1 && y <= 4 && x >= 3 && x <= 12)
                    color = 19;
                if (y >= 9 && y <= 11 && x >= 7 && x <= 8)
                    color = 25;
                g_chest_pixels[state][y * 16 + x] = color;
            }
        }
        convert_sprite(g_chest_pixels[state]);
    }
}

static void build_interaction_marker(void)
{
    static const uint8_t glyph[8] = {
        14, 17, 1, 2, 4, 4, 0, 4
    };
    int x;
    int y;

    memset(g_interaction_marker_pixels, 0,
           sizeof(g_interaction_marker_pixels));
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 5; x++) {
            int draw_x;
            int draw_y;

            if (!(glyph[y] & (uint8_t)(16u >> x))) continue;
            draw_x = 5 + x;
            draw_y = 2 + y;
            if (draw_x > 0)
                g_interaction_marker_pixels[draw_y * 16 + draw_x - 1] =
                    HUD_BLACK;
            if (draw_x < 15)
                g_interaction_marker_pixels[draw_y * 16 + draw_x + 1] =
                    HUD_BLACK;
            if (draw_y > 0)
                g_interaction_marker_pixels[(draw_y - 1) * 16 + draw_x] =
                    HUD_BLACK;
            if (draw_y < 15)
                g_interaction_marker_pixels[(draw_y + 1) * 16 + draw_x] =
                    HUD_BLACK;
        }
    }
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 5; x++) {
            if (glyph[y] & (uint8_t)(16u >> x))
                g_interaction_marker_pixels[(2 + y) * 16 + 5 + x] =
                    HUD_GOLD;
        }
    }
    convert_sprite(g_interaction_marker_pixels);
}

static void init_depth_sprites(void)
{
    uint8_t i;

    for (i = 0; i < DEPTH_CAPACITY; i++) {
        retro_depth_sprite_init_vram(&g_depth_sprites[i], 0, 0, 0);
        retro_depth_sprite_set_enabled(&g_depth_sprites[i], 0);
    }
}

static int bind_depth_scratch(void)
{
    uint8_t i;

    if (g_render_mode == ROOM_RENDER_HORIZONTAL) {
        if (g_part_count > HORIZONTAL_SCRATCH_SLOTS) return 0;
        for (i = 0; i < g_part_count; i++) {
            uint16_t page0 = HORIZONTAL_SCRATCH_COL +
                (uint16_t)i * DEPTH_BG_SLOT_BYTES;
            uint16_t page1 = 16 * HORIZONTAL_SCREEN_STRIDE + page0;

            retro_pageflip_sprite_init_vram(
                &g_depth_sprites[i].page_state, page0, page1);
        }
        return 1;
    }

    if (g_render_mode == ROOM_RENDER_VERTICAL) {
        for (i = 0; i < g_part_count; i++) {
            uint16_t page0 = retro_vram_cache_alloc(
                &g_vram_cache, DEPTH_BG_SLOT_BYTES, TILE_SIZE);
            uint16_t page1 = retro_vram_cache_alloc(
                &g_vram_cache, DEPTH_BG_SLOT_BYTES, TILE_SIZE);

            if (page0 == VRAM_CACHE_INVALID ||
                page1 == VRAM_CACHE_INVALID) return 0;
            retro_pageflip_sprite_init_vram(
                &g_depth_sprites[i].page_state, page0, page1);
        }
        return 1;
    }

    return 0;
}

static int configure_room_layout(const room_content_t *content,
                                 const retro_level_room_t *room)
{
    const retro_pageflip_vertical_room_layout_t *vertical_layout =
        &content->vertical_layout;
    uint16_t tile_base;
    uint8_t i;

    g_render_mode = content->render_mode;
    g_room_map_columns = (uint8_t)(room->world_width / TILE_SIZE);
    g_room_map_rows = (uint8_t)(room->world_height / TILE_SIZE);
    g_room_pad_x = room->world_width < SCREEN_WIDTH
        ? (uint8_t)((SCREEN_WIDTH - room->world_width) / 2) : 0;
    g_room_pad_y = room->world_height < GAME_HEIGHT
        ? (uint8_t)((GAME_HEIGHT - room->world_height) / 2) : 0;

    if (g_part_count > content->scratch_slots ||
        (g_render_mode == ROOM_RENDER_HORIZONTAL &&
         g_room_map_rows > HORIZONTAL_MAX_MAP_ROWS) ||
        (g_render_mode == ROOM_RENDER_VERTICAL &&
         (vertical_layout->page_width == 0 ||
          room->world_width > vertical_layout->max_room_width_pixels))) {
        return 0;
    }

    if (!g_transition_bridge_active) {
        retro_modex_wait_vblank();
        retro_modex_set_display_enabled(0);
        g_display_blanks++;
    }
    if (g_render_mode == ROOM_RENDER_HORIZONTAL) {
        g_vertical_ring_phase = 0;
        g_screen_stride = HORIZONTAL_SCREEN_STRIDE;
        g_tile_source_stride = RETRO_MODEX_SURFACE_PACKED_TILE_STRIDE;
        retro_pageflip_init_custom(&g_pageflip,
            HORIZONTAL_PAGE_A_BASE, HORIZONTAL_PAGE_B_BASE,
            HORIZONTAL_SCREEN_STRIDE, HORIZONTAL_SCREEN_STRIDE,
            HORIZONTAL_PAGE_ROWS);
        for (i = 0; i < content->tile_count; i++)
            g_tile_cache[i] = HORIZONTAL_TILE_CACHE + (uint16_t)i * 64;
    } else if (g_render_mode == ROOM_RENDER_VERTICAL) {
        int16_t top_tile = camera_tile_index(g_camera_y);

        g_vertical_ring_phase = g_transition_bridge_active
            ? (int16_t)positive_mod(
                g_transition_stage_row - top_tile * TILE_SIZE,
                VERTICAL_BUFFER_ROWS)
            : 0;
        g_screen_stride = VERTICAL_SCREEN_STRIDE;
        g_tile_source_stride = VERTICAL_SCREEN_STRIDE;
        retro_pageflip_init_custom(&g_pageflip,
            vertical_layout->page_col[0], vertical_layout->page_col[1],
            vertical_layout->page_width, VERTICAL_SCREEN_STRIDE,
            VERTICAL_BUFFER_ROWS);
        retro_vram_cache_init_region(&g_vram_cache,
            VERTICAL_SCREEN_STRIDE, 0, vertical_layout->cache_columns,
            vertical_layout->cache_start_row, VERTICAL_BUFFER_ROWS);
        tile_base = retro_vram_cache_alloc(
            &g_vram_cache, content->tile_count * 4, TILE_SIZE);
        if (tile_base == VRAM_CACHE_INVALID) return 0;
        for (i = 0; i < content->tile_count; i++)
            g_tile_cache[i] = tile_base + (uint16_t)i * 4;
    } else return 0;

    if (!g_transition_bridge_active) {
        retro_modex_set_stride(g_screen_stride);
        retro_modex_clear_vram(0);
    }
    retro_sprite_batch_init(&g_batch, g_batch_vram, 1,
                            g_screen_stride, g_screen_stride);
    retro_sprite_batch_init_ram(&g_batch, g_batch_ram, BATCH_CAPACITY);
    if (!bind_depth_scratch()) return 0;

    retro_modex_surface_init(&g_hud_surface, 0, g_screen_stride,
                             SCREEN_WIDTH, HUD_HEIGHT);
    g_hud_room = RETRO_WORLD_NO_ROOM;
    g_hud_key = 0xFF;
    g_hud_key_tile = 0xFF;
    g_hud_gold = 0xFFFFu;
    g_hud_message_dirty = 1;
    return 1;
}

static uint8_t add_depth_part(uint8_t __far *pixels,
                              int16_t x, int16_t y,
                              int16_t anchor_y,
                              uint8_t plane,
                              uint8_t suborder,
                              uint8_t flags)
{
    retro_depth_item_def_t definition;
    int16_t handle;
    retro_depth_sprite_t *sprite;

    if (g_part_count >= DEPTH_CAPACITY) {
        printf("ERROR: depth scene capacity exhausted\n");
        exit(1);
    }

    sprite = &g_depth_sprites[g_part_count++];
    retro_depth_sprite_invalidate(sprite);
    retro_depth_sprite_set_pixels(sprite, pixels);
    retro_depth_sprite_set_enabled(sprite, 1);

    memset(&definition, 0, sizeof(definition));
    definition.world_x = x;
    definition.world_y = y;
    definition.width = 16;
    definition.height = 16;
    definition.anchor_y = anchor_y;
    definition.plane = plane;
    definition.suborder = suborder;
    definition.flags = flags;
    definition.user_data = sprite;
    handle = retro_depth_scene_add(&g_depth_scene, &definition);
    if (handle < 0) {
        printf("ERROR: could not add depth item\n");
        exit(1);
    }
    return (uint8_t)handle;
}

static void add_character(character_t *character, uint8_t style,
                          int16_t x, int16_t y)
{
    character->x = x;
    character->y = y;
    character->plane = RETRO_DEPTH_PLANE_WORLD;
    character->facing = RETRO_FACING_SOUTH;
    character->shadow = add_depth_part(g_character_pixels[style][0],
        x, y + 16, CHARACTER_GROUND_Y - 16, character->plane, 0, 0);
    character->top = add_depth_part(g_character_pixels[style][1],
        x, y, CHARACTER_GROUND_Y, character->plane, 0, 0);
    character->bottom = add_depth_part(g_character_pixels[style][2],
        x, y + 16, CHARACTER_GROUND_Y - 16, character->plane, 0, 0);
}

static void set_depth_position(uint8_t handle, int16_t x, int16_t y)
{
    retro_depth_scene_set_position(&g_depth_scene, handle, x, y);
    g_total_depth_shifts += g_depth_scene.last_shifts;
}

static void update_character_parts(character_t *character)
{
    set_depth_position(character->shadow, character->x, character->y + 16);
    set_depth_position(character->top, character->x, character->y);
    set_depth_position(character->bottom, character->x, character->y + 16);
}

static void set_character_plane(character_t *character, uint8_t plane)
{
    if (character->plane == plane) return;
    character->plane = plane;
    retro_depth_scene_set_order(&g_depth_scene, character->shadow,
                                plane, CHARACTER_GROUND_Y - 16, 0);
    retro_depth_scene_set_order(&g_depth_scene, character->top,
                                plane, CHARACTER_GROUND_Y, 0);
    retro_depth_scene_set_order(&g_depth_scene, character->bottom,
                                plane, CHARACTER_GROUND_Y - 16, 0);
}

static void add_tree(int16_t tree_x, int16_t tree_y)
{
    int part;
    int row;
    int column;
    int16_t part_y;
    int16_t anchor;

    for (part = 0; part < TREE_PARTS; part++) {
        row = part >> 1;
        column = part & 1;
        part_y = tree_y + row * 16;
        anchor = (int16_t)(tree_y + 47 - part_y);
        add_depth_part(g_tree_pixels[part],
                       tree_x + column * 16, part_y, anchor,
                       RETRO_DEPTH_PLANE_WORLD, 0,
                       RETRO_DEPTH_FLAG_STATIC);
    }

    if (g_footprint_count < MAX_FOOTPRINTS) {
        footprint_t *footprint = &g_footprints[g_footprint_count++];
        footprint->x = tree_x + 10;
        footprint->y = tree_y + 37;
        footprint->w = 12;
        footprint->h = 11;
    }
}

static void add_arch(int16_t x, int16_t y)
{
    add_depth_part(g_arch_pixels[0], x, y, 15,
                   RETRO_DEPTH_PLANE_WORLD, 0,
                   RETRO_DEPTH_FLAG_STATIC);
    add_depth_part(g_arch_pixels[1], x + 16, y, 15,
                   RETRO_DEPTH_PLANE_WORLD, 0,
                   RETRO_DEPTH_FLAG_STATIC);
}

static void add_garden_chest(void)
{
    uint8_t open = (uint8_t)retro_world_get_flag(
        &g_world, WORLD_FLAG_GARDEN_KEY);

    g_chest_handle = add_depth_part(g_chest_pixels[open ? 1 : 0],
        CHEST_X, CHEST_Y, 15, RETRO_DEPTH_PLANE_WORLD, 0,
        RETRO_DEPTH_FLAG_STATIC);
    if (g_footprint_count < MAX_FOOTPRINTS) {
        footprint_t *footprint = &g_footprints[g_footprint_count++];
        footprint->x = CHEST_X + 2;
        footprint->y = CHEST_Y + 10;
        footprint->w = 12;
        footprint->h = 6;
    }
}

static int rectangles_overlap(int16_t ax, int16_t ay,
                              int16_t aw, int16_t ah,
                              const footprint_t *b)
{
    return ax < b->x + b->w && ax + aw > b->x &&
           ay < b->y + b->h && ay + ah > b->y;
}

static void add_footprint(int16_t x, int16_t y,
                          int16_t width, int16_t height)
{
    footprint_t *footprint;

    if (g_footprint_count >= MAX_FOOTPRINTS) return;
    footprint = &g_footprints[g_footprint_count++];
    footprint->x = x;
    footprint->y = y;
    footprint->w = width;
    footprint->h = height;
}

static void configure_shaft_collision(uint8_t horizontal)
{
    g_footprint_count = 0;
    if (horizontal) return;
    add_footprint(0, 0, SHAFT_CORRIDOR_LEFT,
                  SHAFT_CORRIDOR_WALL_BOTTOM);
    add_footprint(SHAFT_CORRIDOR_RIGHT, 0,
                  SHAFT_WORLD_WIDTH - SHAFT_CORRIDOR_RIGHT,
                  SHAFT_CORRIDOR_WALL_BOTTOM);
    add_footprint(SHAFT_TURN_X - TILE_SIZE, SHAFT_STOP_Y,
                  3 * TILE_SIZE, SHAFT_WORLD_HEIGHT - SHAFT_STOP_Y);
}

static int character_position_blocked(int16_t x, int16_t y)
{
    uint8_t i;
    int16_t feet_x = x + 3;
    int16_t feet_y = y + 25;

    for (i = 0; i < g_footprint_count; i++) {
        if (rectangles_overlap(feet_x, feet_y, 10, 7,
                               &g_footprints[i])) return 1;
    }
    return 0;
}

static void move_player(int16_t dx, int16_t dy)
{
    const retro_level_room_t *room =
        retro_level_get_current_room(&g_level);
    int16_t world_width;
    int16_t world_height;
    int16_t next_x;
    int16_t next_y;

    if (!room) return;
    world_width = room->world_width;
    world_height = room->world_height;
    if (room->id == ROOM_SHAFT && g_shaft_horizontal) {
        world_width = TURN_WORLD_WIDTH;
        world_height = TURN_WORLD_HEIGHT;
    }
    next_x = clamp_i16(g_player.x + dx, 0, world_width - 16);
    next_y = clamp_i16(g_player.y + dy, 0, world_height - 32);

    if (dx < 0) g_player.facing = RETRO_FACING_WEST;
    else if (dx > 0) g_player.facing = RETRO_FACING_EAST;
    else if (dy < 0) g_player.facing = RETRO_FACING_NORTH;
    else if (dy > 0) g_player.facing = RETRO_FACING_SOUTH;
    if (try_directional_room_exit(dx, dy)) return;
    if (room->id == ROOM_SHAFT && !g_pending_shaft_orientation &&
        !g_shaft_horizontal && dx > 0 &&
        g_player.x == SHAFT_SCROLL_START_X &&
        player_in_shaft_bridge()) {
        g_pending_shaft_orientation = 2;
        update_character_parts(&g_player);
        return;
    }
    if (room->id == ROOM_GALLERY && next_x > GALLERY_SEAM_X)
        next_x = GALLERY_SEAM_X;
    if (room->id == ROOM_SHAFT && g_shaft_horizontal &&
        next_x < SHAFT_SCROLL_START_X)
        next_x = SHAFT_SCROLL_START_X;
    if (!character_position_blocked(next_x, g_player.y)) g_player.x = next_x;
    if (!character_position_blocked(g_player.x, next_y)) g_player.y = next_y;
    update_character_parts(&g_player);
    if (room->id == ROOM_SHAFT && !g_pending_shaft_orientation &&
        g_player.x == SHAFT_SCROLL_START_X &&
        player_in_shaft_bridge()) {
        if (!g_shaft_horizontal && dx > 0)
            g_pending_shaft_orientation = 2;
        else if (g_shaft_horizontal && dx < 0)
            g_pending_shaft_orientation = 1;
    }
}

static void move_npc(
    retro_npc_t *npc,
    int16_t dx,
    int16_t dy,
    int16_t *result_x,
    int16_t *result_y,
    void *user_data)
{
    const retro_level_room_t *room =
        retro_level_get_current_room(&g_level);
    int16_t next_x;
    int16_t next_y;

    (void)dx;
    (void)dy;
    (void)user_data;
    if (!room) {
        *result_x = npc->x;
        *result_y = npc->y;
        return;
    }
    next_x = clamp_i16(*result_x, 0, room->world_width - 16);
    next_y = clamp_i16(*result_y, 0, room->world_height - 32);
    *result_x = character_position_blocked(next_x, npc->y)
        ? npc->x : next_x;
    *result_y = character_position_blocked(*result_x, next_y)
        ? npc->y : next_y;
}

static const char *npc_talk_text(uint8_t type)
{
    if (type == NPC_GUIDE)
        return "THE CHEST HIDES A KEY. TAKE IT TO THE STONE DOOR AT THE EAST END.";
    if (type == NPC_MERCHANT) return "WARES FOR THE ROAD.";
    if (type == NPC_COMPANION) return "I WILL FOLLOW YOU.";
    if (type == NPC_PICKPOCKET) return "CATCH ME IF YOU CAN.";
    if (type == NPC_COURIER) return "ONE LAST DELIVERY.";
    return "THE ROAD BENDS AHEAD.";
}

static const char *npc_hint_text(uint8_t type)
{
    if (type == NPC_GUIDE) return "OPEN THE CHEST BEFORE THE DOOR.";
    return "EACH ROOM SHOWS A NEW BEHAVIOR.";
}

static void handle_npc_service(const retro_npc_event_t *event)
{
    uint8_t type = event->npc->definition->type;

    g_npc_service_events++;
    switch (event->service) {
    case RETRO_NPC_SERVICE_TALK:
        g_npc_event_mask |= NPC_SEEN_TALK;
        speech_begin_exchange(event, "HELLO.", npc_talk_text(type));
        break;
    case RETRO_NPC_SERVICE_TRADE:
        g_npc_event_mask |= NPC_SEEN_TRADE;
        if (!g_demo_trade_done && g_player_gold >= 5) {
            g_player_gold -= 5;
            g_demo_trade_done = 1;
            retro_npc_set_services(event->npc,
                event->npc->services & ~RETRO_NPC_SERVICE_TRADE);
            speech_begin_exchange(event, "LET'S TRADE.",
                                  "A TONIC FOR FIVE GOLD.");
        } else if (g_demo_trade_done) {
            speech_begin_exchange(event, "MY TONIC?",
                                  "YOUR TONIC IS PACKED.");
        } else {
            speech_begin_exchange(event, "LET'S TRADE.",
                                  "A TONIC COSTS FIVE GOLD.");
        }
        break;
    case RETRO_NPC_SERVICE_GIVE:
        g_npc_event_mask |= NPC_SEEN_GIVE;
        if (!g_demo_gift_received) {
            g_demo_gift_received = 1;
            g_player_health = g_player_max_health;
            retro_npc_set_services(event->npc,
                event->npc->services & ~RETRO_NPC_SERVICE_GIVE);
            speech_begin_exchange(event, "CAN YOU HELP ME?",
                                  "THIS TONIC RESTORES YOUR HEALTH.");
        } else {
            speech_begin_exchange(event, "ANYTHING ELSE?",
                                  "YOU ALREADY HAVE THE TONIC.");
        }
        break;
    case RETRO_NPC_SERVICE_STEAL:
        g_npc_event_mask |= NPC_SEEN_STEAL;
        if (!g_demo_theft_seen) {
            g_demo_theft_seen = 1;
            if (g_player_gold >= 3) g_player_gold -= 3;
            else g_player_gold = 0;
            retro_npc_set_services(event->npc,
                event->npc->services & ~RETRO_NPC_SERVICE_STEAL);
            speech_begin_exchange(event, "SHOW ME YOUR TRICKS.",
                                  "TOO LATE. THREE GOLD.");
        }
        break;
    case RETRO_NPC_SERVICE_HINT:
        g_npc_event_mask |= NPC_SEEN_HINT;
        speech_begin_exchange(event, "ANY ADVICE?",
                              npc_hint_text(type));
        break;
    case RETRO_NPC_SERVICE_QUEST:
        g_npc_event_mask |= NPC_SEEN_QUEST;
        g_demo_quest_started = 1;
        retro_npc_set_services(event->npc,
            event->npc->services & ~RETRO_NPC_SERVICE_QUEST);
        speech_begin_exchange(event, "I CAN TAKE THE QUEST.",
                      "MEET THE COURIER IN THE GALLERY.");
        break;
    default:
        break;
    }
}

static void handle_npc_event(
    const retro_npc_event_t *event,
    void *user_data)
{
    (void)user_data;
    if (event->type == RETRO_NPC_EVENT_INTERACT) {
        g_npc_interactions++;
        g_npc_event_mask |= NPC_SEEN_INTERACT;
    } else if (event->type == RETRO_NPC_EVENT_SERVICE) {
        handle_npc_service(event);
    } else if (event->type == RETRO_NPC_EVENT_ARRIVED) {
        g_npc_arrivals++;
        g_npc_event_mask |= NPC_SEEN_ARRIVED;
        retro_npc_set_behavior(event->npc, RETRO_NPC_BEHAVIOR_IDLE);
        if (!g_demo_quest_done) {
            g_demo_quest_done = 1;
            g_player_gold += 10;
        }
        speech_show_npc(event, "DELIVERY COMPLETE. TEN GOLD.");
    } else if (event->type == RETRO_NPC_EVENT_MELEE) {
        g_npc_melee_events++;
        g_npc_event_mask |= NPC_SEEN_MELEE;
        if (g_player_health) g_player_health--;
        speech_show_npc(event, "HALT!");
    } else if (event->type == RETRO_NPC_EVENT_RANGED) {
        g_npc_ranged_events++;
        g_npc_event_mask |= NPC_SEEN_RANGED;
        g_npc_behavior_mask |= (uint8_t)(1u << RETRO_NPC_BEHAVIOR_IDLE);
        if (g_player_health) g_player_health--;
        speech_show_npc(event, "STAND STILL!");
    } else if (event->type == RETRO_NPC_EVENT_CUSTOM) {
        g_npc_custom_events++;
        g_npc_event_mask |= NPC_SEEN_CUSTOM;
        speech_show_npc(event, "THE PATTERN CHANGES.");
    }
}

static void think_npc(
    retro_npc_t *npc,
    const retro_npc_target_t *target,
    retro_npc_intent_t *intent,
    void *user_data)
{
    (void)target;
    (void)user_data;
    if (npc->definition->type != NPC_ORACLE) return;
    intent->dx = (npc->behavior_timer & 32u) ? 1 : -1;
    if (!npc->behavior_timer) {
        npc->behavior_timer = 64;
        intent->event = RETRO_NPC_EVENT_CUSTOM;
        intent->payload = npc->definition->user_data;
    }
}

static void update_camera(void)
{
    const retro_level_room_t *room =
        retro_level_get_current_room(&g_level);
    int16_t world_width;
    int16_t world_height;
    int16_t desired_x = g_player.x + 8 - SCREEN_WIDTH / 2;
    int16_t desired_y = g_player.y + 24 - GAME_HEIGHT / 2;

    if (!room) return;
    world_width = room->world_width;
    world_height = room->world_height;
    if (room->id == ROOM_SHAFT && g_shaft_horizontal) {
        world_width = TURN_WORLD_WIDTH;
        world_height = TURN_WORLD_HEIGHT;
    }
    retro_viewport_fit_world(&g_room_viewport, desired_x, desired_y,
                             world_width, world_height);
    g_camera_x = g_room_viewport.x;
    g_camera_y = g_room_viewport.y;
    if (g_camera_x > g_max_camera_x) g_max_camera_x = g_camera_x;
    if (room->id == ROOM_HALL &&
        g_camera_x == -16 && g_camera_y == -12)
        g_small_room_centered = 1;
    if (room->id == ROOM_TOWER &&
        g_camera_x == -16 && g_camera_y > 32)
        g_tower_vertical_scroll_seen = 1;
    if (room->id == ROOM_GALLERY &&
        g_camera_x > 32 && g_camera_y == -12)
        g_gallery_horizontal_scroll_seen = 1;
}

static void get_player_interaction_rect(footprint_t *rect)
{
    rect->x = g_player.x - INTERACTION_MARGIN;
    rect->y = g_player.y - INTERACTION_MARGIN;
    rect->w = INTERACTION_WIDTH;
    rect->h = INTERACTION_HEIGHT;
}

static int player_near_garden_chest(void)
{
    footprint_t interaction;
    footprint_t chest;

    get_player_interaction_rect(&interaction);
    chest.x = CHEST_X;
    chest.y = CHEST_Y;
    chest.w = TILE_SIZE;
    chest.h = TILE_SIZE;

    return retro_world_get_current_room_id(&g_world) == ROOM_GARDEN &&
           rectangles_overlap(interaction.x, interaction.y,
                              interaction.w, interaction.h, &chest);
}

static void open_garden_chest(void)
{
    int x;

    if (retro_world_get_flag(&g_world, WORLD_FLAG_GARDEN_KEY)) return;
    if (!retro_world_set_flag(&g_world, WORLD_FLAG_GARDEN_KEY, 1)) {
        g_auto_failed = 1;
        return;
    }
    for (x = GARDEN_DOOR_TILE_X;
         x < GARDEN_DOOR_TILE_X + 2; x++) {
        g_room_map_garden[GARDEN_DOOR_TILE_Y * MAP_WIDTH + x] =
            TILE_BRIDGE;
    }
    g_page_tiles_valid[0] = g_page_tiles_valid[1] = 0;
    g_player_gold += 25;
    if (g_chest_handle != RETRO_DEPTH_INVALID_HANDLE)
        retro_depth_sprite_set_pixels(&g_depth_sprites[g_chest_handle],
                                      g_chest_pixels[1]);
}

static int bridge_range_overlaps(uint16_t source,
                                 uint16_t width,
                                 uint32_t bridge_start,
                                 uint32_t bridge_end)
{
    uint32_t source_start = source;
    uint32_t source_end = source_start + width;

    if (source_end <= 65536UL) {
        return source_start < bridge_end && source_end > bridge_start;
    }
    return source_start < bridge_end ||
           source_end - 65536UL > bridge_start;
}

static int find_transition_bridge(uint16_t source_start,
                                  uint16_t source_stride,
                                  uint8_t pel_pan,
                                  uint16_t target_cache_end_row,
                                  uint16_t *bridge_base,
                                  uint16_t *stage_row)
{
    uint16_t candidate;
    uint16_t row;

    for (candidate = TRANSITION_BRIDGE_FIRST_ROW;
         candidate <= TRANSITION_BRIDGE_LAST_ROW;
         candidate += TILE_SIZE) {
        uint32_t bridge_start = (uint32_t)candidate * 256UL;
        uint32_t bridge_end = bridge_start + TRANSITION_BRIDGE_BYTES;
        uint8_t overlaps = 0;

        if (candidate < target_cache_end_row ||
            bridge_end > HORIZONTAL_TILE_CACHE) continue;
        for (row = 0; row < GAME_HEIGHT && !overlaps; row++) {
            uint16_t source = source_start + row * source_stride;

            overlaps = (uint8_t)bridge_range_overlaps(
                source, (uint16_t)(80 + (pel_pan != 0)),
                bridge_start, bridge_end);
        }
        for (row = 0; row < HUD_HEIGHT && !overlaps; row++) {
            uint16_t source = row * source_stride;

            overlaps = (uint8_t)bridge_range_overlaps(
                source, 80, bridge_start, bridge_end);
        }
        if (!overlaps) {
            *bridge_base = (uint16_t)bridge_start;
            *stage_row = (uint16_t)(candidate + 64);
            return 1;
        }
    }
    return 0;
}

static int stage_transition_bridge_for_layout(
    uint16_t target_cache_end_row)
{
    uint8_t show_page;
    uint8_t pel_pan;
    uint16_t source_start;
    uint16_t bridge_base;
    uint16_t stage_row;

    show_page = (uint8_t)retro_pageflip_get_show_page(&g_pageflip);
    pel_pan = (uint8_t)(page_scroll_x(show_page) & 3);
    source_start = retro_pageflip_calc_start_addr(
        &g_pageflip, show_page,
        page_scroll_x(show_page), page_scroll_y(show_page));
    if (!find_transition_bridge(source_start, g_screen_stride, pel_pan,
                                target_cache_end_row,
                                &bridge_base, &stage_row)) {
        return 0;
    }

    retro_modex_vram_copy_rect_unpanned(
        bridge_base, source_start, 80, GAME_HEIGHT,
        TRANSITION_BRIDGE_STRIDE, g_screen_stride, pel_pan);
    retro_modex_vram_copy_rect(
        bridge_base + GAME_HEIGHT * TRANSITION_BRIDGE_STRIDE,
        0, 80, HUD_HEIGHT,
        TRANSITION_BRIDGE_STRIDE, g_screen_stride);
    retro_vga_flip_to_page(bridge_base);
    retro_modex_set_stride(TRANSITION_BRIDGE_STRIDE);
    retro_splitscreen_disable();
    retro_vga_set_pel_pan_modex(0);

    g_transition_bridge_active = 1;
    g_transition_stage_row = stage_row;
    g_bridge_transitions++;
    if (pel_pan) g_panned_bridge_transitions++;
    return 1;
}

static int stage_transition_bridge(const retro_world_exit_t *exit_def)
{
    const retro_world_level_t *target_level;
    const retro_level_room_t *target_room;
    const room_content_t *target_content;
    uint16_t target_cache_end_row = 0;

    target_level = retro_world_find_level(
        &g_world, exit_def->target_level_id);
    if (!target_level) return 0;
    target_room = retro_level_find_room(
        target_level->level, exit_def->target_room_id);
    if (!target_room || !target_room->content) return 0;
    target_content = (const room_content_t *)target_room->content;
    if (target_content->render_mode == ROOM_RENDER_VERTICAL)
        target_cache_end_row =
            target_content->vertical_layout.cache_end_row;
    return stage_transition_bridge_for_layout(target_cache_end_row);
}

static void follow_room_exit(const retro_world_exit_t *exit_def)
{
    if (!exit_def) return;
    if (!stage_transition_bridge(exit_def)) {
        g_pending_exit = exit_def;
        return;
    }

    g_pending_exit = NULL;
    if (retro_world_follow_exit(&g_world, exit_def)) {
        g_room_transitions++;
        if (exit_def->id == EXIT_GALLERY_NORTH_SEAM ||
            exit_def->id == EXIT_TOWER_SOUTH_SEAM)
            g_directional_seam_transitions++;
    } else {
        g_transition_bridge_active = 0;
        g_auto_failed = 1;
    }
}

static void process_pending_exit(void)
{
    const retro_world_exit_t *exit_def = g_pending_exit;

    if (g_pending_shaft_orientation) {
        if (switch_shaft_orientation(
                (uint8_t)(g_pending_shaft_orientation - 1)))
            g_pending_shaft_orientation = 0;
        return;
    }
    if (exit_def) follow_room_exit(exit_def);
}

static void try_room_exit(void)
{
    footprint_t interaction;
    const retro_world_exit_t *exit_def;

    get_player_interaction_rect(&interaction);
    exit_def = retro_world_find_exit_at(
        &g_world, interaction.x, interaction.y,
        interaction.w, interaction.h);

    if (exit_def) follow_room_exit(exit_def);
}

static int player_in_shaft_bridge(void)
{
    int16_t ground_x = g_player.x + CHARACTER_GROUND_X;
    int16_t ground_y = g_player.y + CHARACTER_GROUND_Y;

    if (g_shaft_horizontal)
        ground_y += SHAFT_BRIDGE_CAMERA_Y;
    return ground_x >= SHAFT_BRIDGE_MIN_X &&
           ground_x <= SHAFT_BRIDGE_MAX_X &&
           ground_y >= SHAFT_BRIDGE_TILE_TOP * TILE_SIZE &&
           ground_y < (SHAFT_BRIDGE_TILE_BOTTOM + 1) * TILE_SIZE;
}

static int shaft_handoff_cameras_align(uint8_t horizontal)
{
    int16_t target_player_y;
    int16_t target_camera_x;
    int16_t target_camera_y;
    int16_t translated_camera_y;

    if (horizontal) {
        target_player_y = g_player.y - SHAFT_BRIDGE_CAMERA_Y;
        target_camera_x = retro_viewport_fit_axis(
            g_player.x + CHARACTER_GROUND_X - SCREEN_WIDTH / 2,
            TURN_WORLD_WIDTH, SCREEN_WIDTH);
        target_camera_y = retro_viewport_fit_axis(
            target_player_y + 24 - GAME_HEIGHT / 2,
            TURN_WORLD_HEIGHT, GAME_HEIGHT);
        translated_camera_y = g_camera_y - SHAFT_BRIDGE_CAMERA_Y;
    } else {
        target_player_y = g_player.y + SHAFT_BRIDGE_CAMERA_Y;
        target_camera_x = retro_viewport_fit_axis(
            g_player.x + CHARACTER_GROUND_X - SCREEN_WIDTH / 2,
            SHAFT_WORLD_WIDTH, SCREEN_WIDTH);
        target_camera_y = retro_viewport_fit_axis(
            target_player_y + 24 - GAME_HEIGHT / 2,
            SHAFT_WORLD_HEIGHT, GAME_HEIGHT);
        translated_camera_y = g_camera_y + SHAFT_BRIDGE_CAMERA_Y;
    }
    return target_camera_x == g_camera_x &&
           target_camera_y == translated_camera_y;
}

static int try_directional_room_exit(int16_t dx, int16_t dy)
{
    footprint_t interaction;
    const retro_world_exit_t *exit_def;
    uint8_t room_id = retro_world_get_current_room_id(&g_world);
    int16_t screen_x;
    int16_t screen_y;

    if (g_pending_exit || g_pending_shaft_orientation) return 1;
    get_player_interaction_rect(&interaction);
    exit_def = retro_world_find_exit_at(
        &g_world, interaction.x, interaction.y,
        interaction.w, interaction.h);
    if (!exit_def) return 0;
    if (exit_def->id == EXIT_GALLERY_NORTH_SEAM && dy < 0 &&
        g_player.x == GALLERY_SEAM_X &&
        g_player.y >= GALLERY_DOOR_Y &&
        g_player.y < GALLERY_DOOR_Y + SIDE_DOOR_HEIGHT) {
        screen_x = g_player.x - g_camera_x;
        screen_y = g_player.y - g_camera_y;
        g_seam_target_room = ROOM_TOWER;
        g_seam_spawn_x = -16 + screen_x;
        g_seam_spawn_y = 216 + screen_y;
        g_seam_spawn_facing = g_player.facing;
        g_seam_spawn_pending = 1;
        follow_room_exit(exit_def);
        return 1;
    }
    if (exit_def->id == EXIT_TOWER_SOUTH_SEAM && dy > 0 &&
        g_player.x == TOWER_SEAM_X &&
        g_player.y >= TOWER_SEAM_Y &&
        g_player.y < TOWER_SEAM_Y + SIDE_DOOR_HEIGHT) {
        screen_x = g_player.x - g_camera_x;
        screen_y = g_player.y - g_camera_y;
        g_seam_target_room = ROOM_GALLERY;
        g_seam_spawn_x =
            GALLERY_WORLD_WIDTH - SCREEN_WIDTH + screen_x;
        g_seam_spawn_y = -12 + screen_y;
        g_seam_spawn_facing = g_player.facing;
        g_seam_spawn_pending = 1;
        follow_room_exit(exit_def);
        return 1;
    }
    return 0;
}

static retro_npc_t *find_npc_interaction(void)
{
    retro_npc_target_t target;

    memset(&target, 0, sizeof(target));
    target.x = g_player.x;
    target.y = g_player.y;
    target.user_data = 1;
    target.active = 1;
    return retro_npc_manager_find_interaction(&g_npc_manager, &target);
}

static int try_npc_interaction(void)
{
    retro_npc_target_t target;
    retro_npc_t *npc;
    uint16_t service = 0;
    uint8_t start;
    uint8_t attempt;
    uint8_t index;

    memset(&target, 0, sizeof(target));
    target.x = g_player.x;
    target.y = g_player.y;
    target.user_data = 1;
    target.active = 1;
    npc = retro_npc_manager_interact(&g_npc_manager, &target);
    if (!npc) return 0;
    index = npc == g_npc_brains[1] ? 1 : 0;
    start = g_npc_service_cursor[index];
    for (attempt = 0; attempt < NPC_SOCIAL_SERVICE_COUNT; attempt++) {
        uint8_t service_index = (uint8_t)(
            (start + attempt) % NPC_SOCIAL_SERVICE_COUNT);

        if (npc->services & g_npc_social_services[service_index]) {
            service = g_npc_social_services[service_index];
            g_npc_service_cursor[index] = (uint8_t)(
                (service_index + 1) % NPC_SOCIAL_SERVICE_COUNT);
            break;
        }
    }
    if (!service || !retro_npc_request_service(
            &g_npc_manager, npc, &target, service))
        g_auto_failed = 1;
    return 1;
}

static void interact_world(void)
{
    if (!retro_world_get_flag(&g_world, WORLD_FLAG_GARDEN_KEY) &&
        player_near_garden_chest())
        open_garden_chest();
    else try_npc_interaction();
}

static int player_is_on_bridge(void)
{
    const retro_level_room_t *room =
        retro_level_get_current_room(&g_level);
    int16_t ground_x = g_player.x + CHARACTER_GROUND_X;
    int16_t ground_y = g_player.y + CHARACTER_GROUND_Y;

    return room && room->id == ROOM_GARDEN &&
           ground_x >= BRIDGE_LEFT && ground_x < BRIDGE_RIGHT &&
           ground_y >= BRIDGE_TOP && ground_y < BRIDGE_BOTTOM;
}

static void update_npcs(void)
{
    retro_npc_target_t target;
    int i;

    memset(&target, 0, sizeof(target));
    target.x = g_player.x;
    target.y = g_player.y;
    target.user_data = 1;
    target.active = 1;
    retro_npc_manager_update(&g_npc_manager, &target);
    for (i = 0; i < 2; i++) {
        character_t *npc = &g_npcs[i];
        retro_npc_t *brain = g_npc_brains[i];

        if (!brain || !brain->active) continue;
        if (npc->x != brain->x || npc->y != brain->y) {
            g_npc_motion_seen = 1;
            g_npc_behavior_mask |= (uint8_t)(1u << brain->behavior);
        }
        npc->x = brain->x;
        npc->y = brain->y;
        npc->facing = brain->facing;
        update_character_parts(npc);
    }
}

static void clear_room_depth(void)
{
    uint8_t i;

    for (i = 0; i < DEPTH_CAPACITY; i++) {
        retro_depth_sprite_invalidate(&g_depth_sprites[i]);
        retro_depth_sprite_set_enabled(&g_depth_sprites[i], 0);
        retro_depth_sprite_set_pixels(&g_depth_sprites[i], 0);
    }
    retro_depth_scene_clear(&g_depth_scene);
    retro_npc_manager_reset(&g_npc_manager);
    g_npc_brains[0] = g_npc_brains[1] = NULL;
    g_npc_service_cursor[0] = g_npc_service_cursor[1] = 0;
    retro_pageflip_sprite_init(
        &g_interaction_marker,
        g_interaction_marker_backgrounds[0],
        g_interaction_marker_backgrounds[1]);
    speech_reset();
    g_hud_message_dirty = 1;
    g_part_count = 0;
    g_footprint_count = 0;
    g_chest_handle = RETRO_DEPTH_INVALID_HANDLE;
}

static void add_demo_npc(
    uint8_t index,
    uint8_t style,
    uint8_t type,
    int16_t x,
    int16_t y,
    const retro_path_keyframe_t *path,
    uint8_t path_count,
    retro_path_mode_t path_mode)
{
    add_character(&g_npcs[index], style, x, y);
    g_npc_brains[index] = retro_npc_spawn(&g_npc_manager, type, x, y);
    if (!g_npc_brains[index] ||
        (path && retro_npc_set_path(g_npc_brains[index], path,
                                    path_count, path_mode) != 0)) {
        printf("ERROR: could not create room NPC\n");
        exit(1);
    }
}

static void populate_room(uint8_t room_id)
{
    const retro_level_room_t *room = retro_level_find_room(&g_level, room_id);
    const retro_world_entrance_t *entrance =
        retro_world_get_current_entrance(&g_world);
    int16_t spawn_x = entrance ? entrance->x : room->spawn_x;
    int16_t spawn_y = entrance ? entrance->y : room->spawn_y;
    uint8_t spawn_facing = entrance
        ? entrance->facing : RETRO_FACING_SOUTH;

    if (g_seam_spawn_pending && room_id == g_seam_target_room) {
        spawn_x = g_seam_spawn_x;
        spawn_y = g_seam_spawn_y;
        spawn_facing = g_seam_spawn_facing;
        g_seam_spawn_pending = 0;
    }

    add_character(&g_player, 0, spawn_x, spawn_y);
    g_player.facing = spawn_facing;
    if (room_id == ROOM_GARDEN) {
        add_demo_npc(0, 1, NPC_GUIDE, 104, 112,
                     g_garden_guide_path, 2, RETRO_PATH_PINGPONG);
        add_demo_npc(1, 2, NPC_MERCHANT, 448, 64,
                     NULL, 0, RETRO_PATH_ONCE);
        add_tree(72, 112);
        add_garden_chest();
        add_footprint(31 * TILE_SIZE, 4 * TILE_SIZE,
                      4 * TILE_SIZE, 6 * TILE_SIZE);
        add_footprint(37 * TILE_SIZE, 4 * TILE_SIZE,
                      4 * TILE_SIZE, 6 * TILE_SIZE);
        add_footprint(GARDEN_DOOR_X, 4 * TILE_SIZE,
                  DOOR_WIDTH, 5 * TILE_SIZE);
    } else if (room_id == ROOM_HALL) {
        add_demo_npc(0, 2, NPC_COMPANION, 64, 48,
                     NULL, 0, RETRO_PATH_ONCE);
        add_demo_npc(1, 1, NPC_PICKPOCKET, 208, 64,
                     NULL, 0, RETRO_PATH_ONCE);
        add_tree(32, 72);
        add_arch(128, 48);
    } else if (room_id == ROOM_TOWER) {
        add_demo_npc(0, 2, NPC_GUARD, 136, 240,
                     NULL, 0, RETRO_PATH_ONCE);
        add_demo_npc(1, 1, NPC_ARCHER, 208, 272,
                     NULL, 0, RETRO_PATH_ONCE);
        add_tree(32, 160);
        add_arch(128, 96);
    } else if (room_id == ROOM_GALLERY) {
        add_demo_npc(0, 1, NPC_COURIER, 144, 48,
                     g_gallery_courier_path, 2, RETRO_PATH_ONCE);
        add_demo_npc(1, 2, NPC_ORACLE, 480, 64,
                     NULL, 0, RETRO_PATH_ONCE);
        add_tree(240, 72);
        add_arch(400, 48);
    } else if (room_id == ROOM_SHAFT) {
        configure_shaft_collision(0);
    }
    retro_depth_scene_rebuild(&g_depth_scene);
}

static int16_t camera_tile_index(int16_t camera_position)
{
    int32_t camera = camera_position;

    if (camera >= 0) return (int16_t)(camera / TILE_SIZE);
    return -(int16_t)((-camera + TILE_SIZE - 1) / TILE_SIZE);
}

static uint16_t positive_mod(int16_t value, uint16_t modulus)
{
    int32_t wide = value;
    int16_t remainder = (int16_t)(wide % modulus);

    if (remainder < 0) remainder += modulus;
    return (uint16_t)remainder;
}

static int16_t page_scroll_x(uint8_t page)
{
    (void)page;
    if (g_render_mode == ROOM_RENDER_HORIZONTAL)
        return (int16_t)positive_mod(
            g_camera_x, HORIZONTAL_TILE_COLUMNS * TILE_SIZE);
    return g_camera_x + g_room_pad_x;
}

static int16_t page_scroll_y(uint8_t page)
{
    (void)page;
    if (g_render_mode == ROOM_RENDER_HORIZONTAL)
        return g_camera_y + g_room_pad_y;
    return (int16_t)positive_mod(
        g_camera_y + g_vertical_ring_phase, VERTICAL_BUFFER_ROWS);
}

static uint16_t vertical_tile_dest_row(int16_t map_y)
{
    return positive_mod(
        map_y * TILE_SIZE + g_vertical_ring_phase,
        VERTICAL_BUFFER_ROWS);
}

static void clear_vertical_page_window(uint8_t page)
{
    retro_modex_surface_t surface;
    uint16_t first_row = vertical_tile_dest_row(
        camera_tile_index(g_camera_y));
    uint16_t rows = VERTICAL_VISIBLE_TILE_ROWS * TILE_SIZE;
    uint16_t first_span = VERTICAL_BUFFER_ROWS - first_row;

    retro_modex_surface_init(&surface,
        retro_pageflip_get_page_col(&g_pageflip, page),
        VERTICAL_SCREEN_STRIDE, g_pageflip.page_width * 4,
        VERTICAL_BUFFER_ROWS);
    if (first_span > rows) first_span = rows;
    retro_modex_surface_fill_rect(&surface, 0, first_row,
        surface.width, first_span, 0);
    if (first_span < rows) {
        retro_modex_surface_fill_rect(&surface, 0, 0,
            surface.width, rows - first_span, 0);
    }
}

static void clear_horizontal_page(uint8_t page)
{
    retro_modex_surface_t surface;

    retro_modex_surface_init(&surface,
        retro_pageflip_get_page_col(&g_pageflip, page),
        HORIZONTAL_SCREEN_STRIDE,
        HORIZONTAL_SCREEN_STRIDE * 4,
        HORIZONTAL_PAGE_ROWS);
    retro_modex_surface_fill_rect(&surface, 0, 0,
        surface.width, surface.height, 0);
}

static void invalidate_depth_page(uint8_t page)
{
    uint8_t i;

    for (i = 0; i < g_part_count; i++)
        retro_pageflip_sprite_invalidate(
            &g_depth_sprites[i].page_state, page);
    retro_pageflip_sprite_invalidate(&g_interaction_marker, page);
    g_speech_pages[page].visible = 0;
    g_speech_pages[page].piece_count = 0;
    g_speech_pages[page].revision = 0;
}

static int draw_page_tiles(uint8_t page)
{
    int16_t tile_x = camera_tile_index(g_camera_x);
    int16_t tile_y = camera_tile_index(g_camera_y);
    uint8_t index;

    if (g_render_mode == ROOM_RENDER_HORIZONTAL) {
        clear_horizontal_page(page);
        for (index = 0; index < HORIZONTAL_TILE_COLUMNS; index++) {
            int16_t map_x = tile_x + index;
            uint16_t dest_x = positive_mod(
                map_x, HORIZONTAL_TILE_COLUMNS) * 4;

            if (!retro_modex_tilemap_draw_window_region_page(
                    &g_tilemap, page, &g_pageflip, map_x, 0,
                    dest_x, g_room_pad_y, 1, g_room_map_rows)) {
                return 0;
            }
        }
        g_page_tile_x[page] = tile_x;
        g_page_tile_y[page] = tile_y;
        g_page_tiles_valid[page] = 1;
        g_page_full_redraws++;
        return 1;
    }

    if (g_render_mode == ROOM_RENDER_VERTICAL) {
        clear_vertical_page_window(page);
        for (index = 0; index < VERTICAL_VISIBLE_TILE_ROWS; index++) {
            int16_t map_y = tile_y + index;
            uint16_t dest_y = vertical_tile_dest_row(map_y);

            if (!retro_modex_tilemap_draw_window_region_page(
                    &g_tilemap, page, &g_pageflip, 0, map_y,
                    g_room_pad_x / 4, dest_y,
                    g_room_map_columns, 1)) {
                return 0;
            }
        }
        g_page_tile_x[page] = tile_x;
        g_page_tile_y[page] = tile_y;
        g_page_tiles_valid[page] = 1;
        g_page_full_redraws++;
        return 1;
    }
    return 0;
}

static void plan_page_tile_update(uint8_t page, page_tile_update_t *update)
{
    int16_t tile_x = camera_tile_index(g_camera_x);
    int16_t tile_y = camera_tile_index(g_camera_y);
    int16_t delta_x;
    int16_t delta_y;

    memset(update, 0, sizeof(*update));
    update->tile_x = tile_x;
    update->tile_y = tile_y;
    if (!g_page_tiles_valid[page]) {
        update->full = 1;
        return;
    }

    delta_x = tile_x - g_page_tile_x[page];
    delta_y = tile_y - g_page_tile_y[page];
    if (g_render_mode == ROOM_RENDER_HORIZONTAL) {
        if (delta_x < -1 || delta_x > 1) update->full = 1;
        else update->delta_x = (int8_t)delta_x;
        return;
    }
    if (g_render_mode == ROOM_RENDER_VERTICAL) {
        if (delta_y < -1 || delta_y > 1) update->full = 1;
        else update->delta_y = (int8_t)delta_y;
        return;
    }
    update->full = 1;
}

static int stream_page_tile_edges(uint8_t page,
                                  const page_tile_update_t *update)
{
    int16_t map_x;
    int16_t map_y;

    if (g_render_mode == ROOM_RENDER_HORIZONTAL) {
        map_x = update->delta_x > 0
            ? update->tile_x + HORIZONTAL_TILE_COLUMNS - 1
            : update->tile_x;
        if (!retro_modex_tilemap_draw_window_region_page(
                &g_tilemap, page, &g_pageflip, map_x, 0,
                positive_mod(map_x, HORIZONTAL_TILE_COLUMNS) * 4,
                g_room_pad_y, 1, g_room_map_rows)) {
            return 0;
        }
        g_page_edge_columns++;
        return 1;
    }

    if (g_render_mode == ROOM_RENDER_VERTICAL) {
        map_y = update->delta_y > 0
            ? update->tile_y + VERTICAL_VISIBLE_TILE_ROWS - 1
            : update->tile_y;
        if (!retro_modex_tilemap_draw_window_region_page(
                &g_tilemap, page, &g_pageflip, 0, map_y,
                g_room_pad_x / 4,
                vertical_tile_dest_row(map_y),
                g_room_map_columns, 1)) {
            return 0;
        }
        g_page_edge_rows++;
        return 1;
    }
    return 0;
}

static int room_pages_current(void)
{
    int16_t tile_x = camera_tile_index(g_camera_x);
    int16_t tile_y = camera_tile_index(g_camera_y);
    uint8_t page;

    for (page = 0; page < 2; page++) {
        if (!g_page_tiles_valid[page] ||
            g_page_tile_x[page] != tile_x ||
            g_page_tile_y[page] != tile_y)
            return 0;
    }
    return 1;
}

static void build_depth_page_batch(uint8_t page,
                                   retro_depth_batch_stats_t *stats)
{
    retro_npc_t *target;

    retro_sprite_batch_clear(&g_batch);
    retro_depth_scene_build_page_window_batch(
        &g_depth_scene, &g_batch, &g_pageflip, page,
        g_camera_x, g_camera_y, page_scroll_x(page), page_scroll_y(page),
        SCREEN_WIDTH, GAME_HEIGHT, stats);
    target = (g_speech.active ||
              (!retro_world_get_flag(&g_world, WORLD_FLAG_GARDEN_KEY) &&
               player_near_garden_chest()))
        ? NULL : find_npc_interaction();
    if (target) {
        int16_t screen_x = target->x - g_camera_x;
        int16_t screen_y = target->y - g_camera_y - 14;
        int16_t draw_y = screen_y;
        uint8_t x_offset;
        uint8_t clip_top = 0;
        uint8_t clip_bottom = 0;
        uint16_t vram;

        if (screen_y < 0) {
            clip_top = (uint8_t)(-screen_y);
            draw_y = 0;
        }
        if (screen_y + TILE_SIZE > GAME_HEIGHT)
            clip_bottom = (uint8_t)(
                screen_y + TILE_SIZE - GAME_HEIGHT);
        if (screen_x > -TILE_SIZE && screen_x < SCREEN_WIDTH &&
            clip_top < TILE_SIZE && clip_bottom < TILE_SIZE &&
            g_batch.ram_count + 2u <= g_batch.ram_capacity) {
            vram = retro_pageflip_calc_sprite_vram_ex(
                &g_pageflip, page, screen_x, draw_y,
                page_scroll_x(page), page_scroll_y(page), &x_offset);
            retro_pageflip_sprite_add(
                &g_interaction_marker, &g_batch, page, vram,
                g_interaction_marker_pixels, x_offset,
                clip_top, clip_bottom);
            stats->submitted++;
            g_interaction_marker_frames++;
            return;
        }
    }
    retro_pageflip_sprite_restore(&g_interaction_marker, &g_batch, page);
}

static void draw_initial_depth(void)
{
    retro_depth_batch_stats_t stats;
    uint8_t page;
    uint8_t page_count = g_transition_bridge_active ? 1 : 2;

    for (page = 0; page < page_count; page++) {
        if (!draw_page_tiles(page)) g_auto_failed = 1;
        build_depth_page_batch(page, &stats);
        retro_sprite_batch_execute_save_draw(&g_batch);
        speech_draw_page(page, &stats);
        if (stats.dropped) g_auto_failed = 1;
    }
}

static void init_segment_tilemap(const room_content_t *content,
                                 const retro_level_room_t *room)
{
    retro_modex_tilemap_config_t config;

    memset(&config, 0, sizeof(config));
    config.map_width = room->world_width / TILE_SIZE;
    config.map_height = room->world_height / TILE_SIZE;
    config.tile_size = TILE_SIZE;
    config.screen_width = SCREEN_WIDTH;
    config.screen_height = GAME_HEIGHT;
    config.screen_stride = g_screen_stride;
    config.tile_cache_addr = g_tile_cache[0];
    config.tile_stride = 64;
    config.tile_offsets = g_tile_cache;
    if (g_render_mode == ROOM_RENDER_HORIZONTAL) {
        config.buffer_tiles_x = HORIZONTAL_TILE_COLUMNS;
        config.primary_bytes = HORIZONTAL_PRIMARY_BYTES;
    } else {
        config.buffer_tiles_x =
            (uint8_t)(content->vertical_layout.page_width / 4);
        config.primary_bytes = VERTICAL_SCREEN_STRIDE;
        config.buffer_pixel_rows = VERTICAL_BUFFER_ROWS;
    }
    config.map_data = content->map;
    retro_modex_tilemap_init(&g_tilemap, &config);
    retro_modex_tilemap_set_padding_tile(&g_tilemap, TILE_PADDING_BLACK);
}

static void upload_turn_tile_cache(void)
{
    if (g_render_mode == ROOM_RENDER_HORIZONTAL) {
        retro_modex_vram_write_rect_planar(
            g_tile_cache[0], &g_turn_packed_tiles[0][0],
            TURN_TILE_CACHE_PLANE_BYTES, 1,
            TURN_TILE_CACHE_PLANE_BYTES,
            TURN_TILE_CACHE_PLANE_BYTES,
            TURN_TILE_CACHE_PLANE_BYTES);
    } else {
        retro_modex_vram_write_rect_planar(
            g_tile_cache[0], &g_turn_vertical_tiles[0][0],
            TURN_VERTICAL_TILE_WIDTH, TILE_SIZE,
            VERTICAL_SCREEN_STRIDE, TURN_VERTICAL_TILE_WIDTH,
            TURN_TILE_CACHE_PLANE_BYTES);
    }
}

static void record_turn_tile_mismatch(turn_tile_verify_t *result,
                                      uint16_t addr, uint8_t plane,
                                      uint8_t expected, uint8_t actual)
{
    if (result->mismatches == 0) {
        result->first_addr = addr;
        result->first_plane = plane;
        result->first_expected = expected;
        result->first_actual = actual;
    }
    result->mismatches++;
}

static void verify_turn_tile_page(uint8_t page, uint8_t horizontal,
                                  turn_tile_verify_t *result)
{
    uint16_t page_base = retro_pageflip_get_page_col(&g_pageflip, page);
    uint8_t tile_rows = horizontal
        ? TURN_MAP_HEIGHT : VERTICAL_VISIBLE_TILE_ROWS;
    uint8_t tile_columns = horizontal
        ? HORIZONTAL_TILE_COLUMNS : SHAFT_MAP_WIDTH;
    uint8_t plane;
    uint8_t tile_row;
    uint8_t tile_column;

    memset(result, 0, sizeof(*result));
    outp(0x3CE, 0x05); outp(0x3CF, 0x40);
    for (plane = 0; plane < 4; plane++) {
        outp(0x3CE, 0x04); outp(0x3CF, plane);
        for (tile_row = 0; tile_row < tile_rows; tile_row++) {
            uint16_t map_y = horizontal
                ? tile_row : TURN_SOURCE_TILE_Y + tile_row;

            for (tile_column = 0;
                 tile_column < tile_columns; tile_column++) {
                uint8_t tile = horizontal
                    ? g_room_map_turn[
                        map_y * TURN_MAP_WIDTH + tile_column]
                    : (map_y < SHAFT_MAP_HEIGHT
                        ? g_room_map_shaft[
                            map_y * SHAFT_MAP_WIDTH + tile_column]
                        : TILE_PADDING_BLACK);
                uint16_t tile_dest = horizontal
                    ? page_base + map_y * TILE_SIZE *
                        HORIZONTAL_SCREEN_STRIDE + tile_column * 4
                    : page_base + vertical_tile_dest_row((int16_t)map_y) *
                        VERTICAL_SCREEN_STRIDE + tile_column * 4;
                uint8_t pixel_row;
                uint8_t byte_column;

                for (pixel_row = 0; pixel_row < TILE_SIZE; pixel_row++) {
                    for (byte_column = 0; byte_column < 4; byte_column++) {
                        uint16_t addr = tile_dest +
                            (uint16_t)pixel_row * g_screen_stride +
                            byte_column;
                        uint8_t expected = g_tile_data[tile][pixel_row]
                            [byte_column * 4 + plane];
                        uint8_t actual = g_vram[addr];

                        if (actual != expected)
                            record_turn_tile_mismatch(
                                result, addr, plane, expected, actual);
                    }
                }
            }
        }
    }
    outp(0x3CE, 0x04); outp(0x3CF, 0x00);
}

static void upload_turn_horizontal_page(uint8_t page)
{
    uint16_t page_base = retro_pageflip_get_page_col(&g_pageflip, page);
    uint16_t index = 0;
    uint8_t map_y;
    uint8_t map_x;

    for (map_y = 0; map_y < TURN_MAP_HEIGHT; map_y++) {
        for (map_x = 0; map_x < HORIZONTAL_TILE_COLUMNS; map_x++) {
            uint8_t tile = g_room_map_turn[
                (uint16_t)map_y * TURN_MAP_WIDTH + map_x];

            g_turn_horizontal_tiles[index].dest_vram = page_base +
                (uint16_t)map_y * TILE_SIZE * HORIZONTAL_SCREEN_STRIDE +
                (uint16_t)map_x * 4;
            g_turn_horizontal_tiles[index].src_vram = g_tile_cache[tile];
            index++;
        }
    }
    modex_set_write_mode_1();
    modex_batch_copy_tiles_packed_no_mode(
        g_turn_horizontal_tiles, TURN_HORIZONTAL_TILE_COUNT,
        HORIZONTAL_SCREEN_STRIDE);
    modex_restore_write_mode_0();
}

static void upload_turn_vertical_page(uint8_t page)
{
    uint16_t page_col = retro_pageflip_get_page_col(&g_pageflip, page);
    uint16_t index = 0;
    uint8_t row;
    uint8_t map_x;

    for (row = 0; row < VERTICAL_VISIBLE_TILE_ROWS; row++) {
        uint16_t map_y = TURN_SOURCE_TILE_Y + row;

        for (map_x = 0; map_x < SHAFT_MAP_WIDTH; map_x++) {
            uint8_t tile = map_y < SHAFT_MAP_HEIGHT
                ? g_room_map_shaft[map_y * SHAFT_MAP_WIDTH + map_x]
                : TILE_PADDING_BLACK;

            g_turn_vertical_page_tiles[index].dest_vram = page_col +
                vertical_tile_dest_row((int16_t)map_y) *
                    VERTICAL_SCREEN_STRIDE + (uint16_t)map_x * 4;
            g_turn_vertical_page_tiles[index].src_vram =
                g_tile_cache[tile];
            index++;
        }
    }
    modex_set_write_mode_1();
    modex_batch_copy_tiles_interleaved_no_mode(
        g_turn_vertical_page_tiles, TURN_VERTICAL_TILE_COUNT,
        VERTICAL_SCREEN_STRIDE);
    modex_restore_write_mode_0();
}

static void set_preloaded_page_current(uint8_t page)
{
    g_page_tile_x[page] = camera_tile_index(g_camera_x);
    g_page_tile_y[page] = camera_tile_index(g_camera_y);
    g_page_tiles_valid[page] = 1;
}

static void clone_depth_page_state(uint8_t source_page,
                                   uint8_t target_page,
                                   uint16_t vram_delta)
{
    uint8_t i;

    for (i = 0; i < g_part_count; i++) {
        retro_pageflip_sprite_t *state =
            &g_depth_sprites[i].page_state;

        if (!state->was_visible[source_page]) {
            retro_pageflip_sprite_invalidate(state, target_page);
            continue;
        }
        retro_modex_vram_copy_rect(
            state->background_vram[target_page],
            state->background_vram[source_page],
            DEPTH_BG_SLOT_BYTES, TILE_SIZE,
            g_screen_stride, g_screen_stride);
        state->vram_addr[target_page] =
            state->vram_addr[source_page] + vram_delta;
        state->was_visible[target_page] = 1;
        state->clip_top[target_page] = state->clip_top[source_page];
        state->clip_bottom[target_page] = state->clip_bottom[source_page];
        state->x_offset[target_page] = state->x_offset[source_page];
    }
}

static int switch_shaft_orientation(uint8_t horizontal)
{
    const retro_level_room_t *shaft_room =
        retro_level_find_room(&g_level, ROOM_SHAFT);
    const room_content_t *content = horizontal
        ? &g_turn_content : &g_room_content[4];
    const retro_level_room_t *layout_room = horizontal
        ? &g_turn_room : shaft_room;
    retro_depth_batch_stats_t stats;
    uint32_t started;
    uint32_t elapsed;
    uint32_t verify_started;
    uint32_t verify_elapsed = 0;
    uint16_t page0;
    uint16_t page1;
    uint16_t page_delta;
    int16_t source_screen_x;
    int16_t source_screen_y;
    int16_t screen_delta;
    uint16_t target_cache_end_row = horizontal ? 0 :
        content->vertical_layout.cache_end_row;

    if (!shaft_room || !layout_room ||
        !shaft_handoff_cameras_align(horizontal)) return 0;
    source_screen_x = g_player.x - g_camera_x;
    source_screen_y = g_player.y - g_camera_y;
    started = read_bios_ticks();
    if (
        !stage_transition_bridge_for_layout(target_cache_end_row))
        return 0;
    if (horizontal) {
        g_player.y -= TURN_SOURCE_TILE_Y * TILE_SIZE;
        g_camera_y -= SHAFT_BRIDGE_CAMERA_Y;
    } else {
        g_player.y += TURN_SOURCE_TILE_Y * TILE_SIZE;
        g_camera_y += SHAFT_BRIDGE_CAMERA_Y;
    }
    screen_delta = g_player.x - g_camera_x - source_screen_x;
    if (screen_delta < 0) screen_delta = -screen_delta;
    if ((uint16_t)screen_delta > g_turn_screen_jump_max)
        g_turn_screen_jump_max = (uint16_t)screen_delta;
    screen_delta = g_player.y - g_camera_y - source_screen_y;
    if (screen_delta < 0) screen_delta = -screen_delta;
    if ((uint16_t)screen_delta > g_turn_screen_jump_max)
        g_turn_screen_jump_max = (uint16_t)screen_delta;
    if (g_auto_mode && g_turn_screen_jump_max) g_auto_failed = 1;
    update_character_parts(&g_player);
    if (!configure_room_layout(content, layout_room)) return 0;
    init_segment_tilemap(content, layout_room);
    upload_turn_tile_cache();
    if (horizontal) upload_turn_horizontal_page(0);
    else upload_turn_vertical_page(0);
    if (g_turn_verify_mode) {
        verify_started = read_bios_ticks();
        if (horizontal) {
            verify_turn_tile_page(0, 1, &g_turn_packed_verify);
            g_turn_packed_verified++;
        } else {
            verify_turn_tile_page(0, 0, &g_turn_interleaved_verify);
            g_turn_interleaved_verified++;
        }
        verify_elapsed = elapsed_bios_ticks(
            verify_started, read_bios_ticks());
    }
    set_preloaded_page_current(0);

    draw_hud_background();
    update_hud();
    memset(&stats, 0, sizeof(stats));
    build_depth_page_batch(0, &stats);
    retro_sprite_batch_execute_save_draw(&g_batch);
    if (stats.dropped) return 0;

    retro_vga_flip_to_page(retro_pageflip_calc_start_addr(
        &g_pageflip, 0, page_scroll_x(0), page_scroll_y(0)));
    retro_modex_set_stride(g_screen_stride);
    retro_splitscreen_set(GAME_HEIGHT, 1);
    retro_vga_set_pel_pan_modex((uint8_t)(page_scroll_x(0) & 3));
    g_transition_bridge_active = 0;

    page0 = retro_pageflip_get_page_col(&g_pageflip, 0);
    page1 = retro_pageflip_get_page_col(&g_pageflip, 1);
    page_delta = page1 - page0;
    if (horizontal) {
        retro_modex_vram_copy_rect(
            page1, page0, HORIZONTAL_PRIMARY_BYTES,
            HORIZONTAL_PAGE_ROWS, HORIZONTAL_SCREEN_STRIDE,
            HORIZONTAL_SCREEN_STRIDE);
        g_turn_mirror_pending = 0x03;
    } else {
        retro_modex_vram_copy_rect(
            page1, page0, g_pageflip.page_width,
            VERTICAL_BUFFER_ROWS, VERTICAL_SCREEN_STRIDE,
            VERTICAL_SCREEN_STRIDE);
        g_turn_mirror_pending = 0;
    }
    clone_depth_page_state(0, 1, page_delta);
    set_preloaded_page_current(1);
    retro_pageflip_sprite_init(
        &g_interaction_marker,
        g_interaction_marker_backgrounds[0],
        g_interaction_marker_backgrounds[1]);
    g_speech_pages[0].visible = g_speech_pages[1].visible = 0;
    g_pageflip.show_page = 0;
    g_pageflip.draw_page = 1;
    g_page_full_redraws += 2;
    configure_shaft_collision(horizontal);
    g_shaft_horizontal = horizontal;
    g_directional_seam_transitions++;
    g_turn_handoffs++;

    elapsed = elapsed_bios_ticks(started, read_bios_ticks());
    if (elapsed >= verify_elapsed) elapsed -= verify_elapsed;
    else elapsed = 0;
    if (elapsed > 0xFFFFUL) elapsed = 0xFFFFUL;
    if ((uint16_t)elapsed > g_turn_handoff_ticks_max)
        g_turn_handoff_ticks_max = (uint16_t)elapsed;
    if (g_auto_mode && elapsed > TURN_HANDOFF_BIOS_TICK_BUDGET)
        g_auto_failed = 1;
    return 1;
}

static int load_room(uint8_t level_id, const retro_level_room_t *room,
                     void *user_data)
{
    const room_content_t *content;
    retro_modex_tilemap_config_t config;
    int i;

    (void)level_id;
    if (user_data != &g_world || !retro_world_is_transitioning(&g_world))
        g_auto_failed = 1;
    content = (const room_content_t *)room->content;
    g_room_visit_mask |= (uint8_t)(1u << (room->id - 1));
    clear_room_depth();
    populate_room(room->id);
    update_camera();
    if (!configure_room_layout(content, room)) {
        printf("ERROR: room does not fit its Mode X layout\n");
        g_auto_failed = 1;
        retro_modex_set_display_enabled(1);
        return 0;
    }

    memset(&config, 0, sizeof(config));
    config.map_width = room->world_width / TILE_SIZE;
    config.map_height = room->world_height / TILE_SIZE;
    config.tile_size = TILE_SIZE;
    config.screen_width = SCREEN_WIDTH;
    config.screen_height = GAME_HEIGHT;
    config.screen_stride = g_screen_stride;
    config.tile_cache_addr = g_tile_cache[0];
    config.tile_stride = 64;
    config.tile_offsets = g_tile_cache;
    if (g_render_mode == ROOM_RENDER_HORIZONTAL) {
        config.buffer_tiles_x = HORIZONTAL_TILE_COLUMNS;
        config.primary_bytes = HORIZONTAL_PRIMARY_BYTES;
    } else if (g_render_mode == ROOM_RENDER_VERTICAL) {
        config.buffer_tiles_x =
            (uint8_t)(content->vertical_layout.page_width / 4);
        config.primary_bytes = VERTICAL_SCREEN_STRIDE;
        config.buffer_pixel_rows = VERTICAL_BUFFER_ROWS;
    }
    config.map_data = content->map;
    retro_modex_tilemap_init(&g_tilemap, &config);
    retro_modex_tilemap_set_padding_tile(&g_tilemap, TILE_PADDING_BLACK);
    for (i = 0; i < content->tile_count; i++)
        retro_modex_tilemap_upload_tile(&g_tilemap, (uint8_t)i,
                                        g_tile_data[i]);

    g_page_tiles_valid[0] = g_page_tiles_valid[1] = 0;
    draw_hud_background();
    draw_initial_depth();
    update_hud();
    g_pageflip.show_page = 0;
    g_pageflip.draw_page = 1;
    if (g_transition_bridge_active) {
        uint16_t start_addr = retro_pageflip_calc_start_addr(
            &g_pageflip, 0, page_scroll_x(0), page_scroll_y(0));
        retro_depth_batch_stats_t stats;

        retro_vga_flip_to_page(start_addr);
        retro_modex_set_stride(g_screen_stride);
        retro_splitscreen_set(GAME_HEIGHT, 1);
        retro_vga_set_pel_pan_modex((uint8_t)(page_scroll_x(0) & 3));
        g_transition_bridge_active = 0;
        if (!draw_page_tiles(1)) g_auto_failed = 1;
        build_depth_page_batch(1, &stats);
        retro_sprite_batch_execute_save_draw(&g_batch);
        if (stats.dropped) g_auto_failed = 1;
    } else {
        retro_vga_flip_to_page(retro_pageflip_calc_start_addr(
            &g_pageflip, 0, page_scroll_x(0), page_scroll_y(0)));
        retro_vga_set_pel_pan_modex((uint8_t)(page_scroll_x(0) & 3));
        retro_modex_set_display_enabled(1);
    }
    return 1;
}

static void unload_room(uint8_t level_id, const retro_level_room_t *room,
                        void *user_data)
{
    (void)level_id;
    (void)room;
    (void)user_data;
    clear_room_depth();
}

static int plan_room_vram(room_content_t *content,
                          const retro_level_room_t *room)
{
    retro_pageflip_vertical_room_config_t config;
    retro_pageflip_layout_error_t error;

    memset(&content->vertical_layout, 0, sizeof(content->vertical_layout));
    if (content->render_mode != ROOM_RENDER_VERTICAL) return 1;

    memset(&config, 0, sizeof(config));
    config.room_width_pixels = room->world_width;
    config.viewport_width_pixels = SCREEN_WIDTH;
    config.hud_width_pixels = SCREEN_WIDTH;
    config.hud_height_rows = HUD_HEIGHT;
    config.tile_count = content->tile_count;
    config.scratch_slots = content->scratch_slots;
    config.tile_width_bytes = 4;
    config.tile_height_rows = TILE_SIZE;
    config.scratch_width_bytes = DEPTH_BG_SLOT_BYTES;
    config.scratch_height_rows = TILE_SIZE;
    error = retro_pageflip_plan_vertical_room(
        &config, &content->vertical_layout);
    if (error != RETRO_PAGEFLIP_LAYOUT_OK) {
        printf("ERROR: room %u VRAM plan failed (%u)\n",
               room->id, (unsigned)error);
        return 0;
    }
    if (g_auto_mode) {
        printf("ROOM VRAM id=%u width=%u page=%u cache=%lu tiles=%lu scratch=%lu free=%lu hidden=%lu\n",
               room->id, room->world_width,
               content->vertical_layout.page_width,
               (unsigned long)content->vertical_layout.cache_bytes,
               (unsigned long)content->vertical_layout.tile_bytes,
               (unsigned long)content->vertical_layout.scratch_bytes,
               (unsigned long)content->vertical_layout.free_bytes,
               (unsigned long)content->vertical_layout.hud_hidden_bytes);
    }
    return 1;
}

static int init_room_definitions(void)
{
    uint8_t i;

    g_room_content[0].map = g_room_map_garden;
    g_room_content[0].style = 0;
    g_room_content[0].render_mode = ROOM_RENDER_HORIZONTAL;
    g_room_content[0].tile_count = NUM_TILES;
    g_room_content[0].scratch_slots = GARDEN_DEPTH_PARTS;
    g_room_content[1].map = g_room_map_hall;
    g_room_content[1].style = 1;
    g_room_content[1].render_mode = ROOM_RENDER_HORIZONTAL;
    g_room_content[1].tile_count = NUM_TILES;
    g_room_content[1].scratch_slots = STANDARD_DEPTH_PARTS;
    g_room_content[2].map = g_room_map_tower;
    g_room_content[2].style = 2;
    g_room_content[2].render_mode = ROOM_RENDER_VERTICAL;
    g_room_content[2].tile_count = NUM_TILES;
    g_room_content[2].scratch_slots = STANDARD_DEPTH_PARTS;
    g_room_content[3].map = g_room_map_gallery;
    g_room_content[3].style = 3;
    g_room_content[3].render_mode = ROOM_RENDER_HORIZONTAL;
    g_room_content[3].tile_count = NUM_TILES;
    g_room_content[3].scratch_slots = STANDARD_DEPTH_PARTS;
    g_room_content[4].map = g_room_map_shaft;
    g_room_content[4].style = 4;
    g_room_content[4].render_mode = ROOM_RENDER_VERTICAL;
    g_room_content[4].tile_count = NUM_TILES;
    g_room_content[4].scratch_slots = CHARACTER_PARTS;
    g_turn_content.map = g_room_map_turn;
    g_turn_content.style = 4;
    g_turn_content.render_mode = ROOM_RENDER_HORIZONTAL;
    g_turn_content.tile_count = NUM_TILES;
    g_turn_content.scratch_slots = CHARACTER_PARTS;

    g_rooms[0].id = ROOM_GARDEN;
    g_rooms[0].world_x = 0;
    g_rooms[0].world_y = 0;
    g_rooms[0].world_width = WORLD_WIDTH;
    g_rooms[0].world_height = WORLD_HEIGHT;
    g_rooms[0].spawn_x = 160;
    g_rooms[0].spawn_y = 72;
    g_rooms[0].content = &g_room_content[0];

    g_rooms[1].id = ROOM_HALL;
    g_rooms[1].world_x = 0;
    g_rooms[1].world_y = 0;
    g_rooms[1].world_width = HALL_WORLD_WIDTH;
    g_rooms[1].world_height = HALL_WORLD_HEIGHT;
    g_rooms[1].spawn_x = HALL_DOOR_X + 8;
    g_rooms[1].spawn_y = HALL_WORLD_HEIGHT - 64;
    g_rooms[1].content = &g_room_content[1];

    g_rooms[2].id = ROOM_TOWER;
    g_rooms[2].world_x = 0;
    g_rooms[2].world_y = 0;
    g_rooms[2].world_width = TOWER_WORLD_WIDTH;
    g_rooms[2].world_height = TOWER_WORLD_HEIGHT;
    g_rooms[2].spawn_x = TOWER_DOOR_X + 8;
    g_rooms[2].spawn_y = TOWER_WORLD_HEIGHT - 64;
    g_rooms[2].content = &g_room_content[2];

    g_rooms[3].id = ROOM_GALLERY;
    g_rooms[3].world_x = 0;
    g_rooms[3].world_y = 0;
    g_rooms[3].world_width = GALLERY_WORLD_WIDTH;
    g_rooms[3].world_height = GALLERY_WORLD_HEIGHT;
    g_rooms[3].spawn_x = 2 * TILE_SIZE;
    g_rooms[3].spawn_y = GALLERY_DOOR_Y;
    g_rooms[3].content = &g_room_content[3];

    g_rooms[4].id = ROOM_SHAFT;
    g_rooms[4].world_x = 0;
    g_rooms[4].world_y = 0;
    g_rooms[4].world_width = SHAFT_WORLD_WIDTH;
    g_rooms[4].world_height = SHAFT_WORLD_HEIGHT;
    g_rooms[4].spawn_x = SHAFT_TURN_X;
    g_rooms[4].spawn_y = TILE_SIZE;
    g_rooms[4].content = &g_room_content[4];

    g_turn_room.id = ROOM_SHAFT;
    g_turn_room.world_x = 0;
    g_turn_room.world_y = 0;
    g_turn_room.world_width = TURN_WORLD_WIDTH;
    g_turn_room.world_height = TURN_WORLD_HEIGHT;
    g_turn_room.spawn_x = SHAFT_TURN_X;
    g_turn_room.spawn_y = TURN_TURN_Y;
    g_turn_room.content = &g_turn_content;

    for (i = 0; i < 5; i++) {
        if (!plan_room_vram(&g_room_content[i], &g_rooms[i])) return 0;
    }
    return 1;
}

static void auto_interact_npc(uint8_t index)
{
    uint8_t interactions = g_npc_interactions;
    uint8_t services = g_npc_service_events;

    if (index >= 2 || !g_npc_brains[index]) {
        g_auto_failed = 1;
        return;
    }
    g_player.x = g_npc_brains[index]->x;
    g_player.y = g_npc_brains[index]->y;
    update_character_parts(&g_player);
    interact_world();
    if (g_npc_interactions != (uint8_t)(interactions + 1) ||
        g_npc_service_events != (uint8_t)(services + 1))
        g_auto_failed = 1;
}

static void update_auto_input(void)
{
    uint16_t phase = g_frame % 210;

    if (g_seam_auto_mode) {
        if (g_frame < SEAM_AUTO_DESCENT_FRAMES) {
            if (g_frame == 0 &&
                (retro_world_get_current_room_id(&g_world) != ROOM_SHAFT ||
                 g_player.x != SHAFT_TURN_X ||
                 g_player.y != TILE_SIZE))
                g_auto_failed = 1;
            move_player(0, 2);
            return;
        }
        if (g_frame == SEAM_AUTO_DESCENT_FRAMES) {
            if (retro_world_get_current_room_id(&g_world) != ROOM_SHAFT ||
                g_player.x != SHAFT_TURN_X ||
                g_player.y != SHAFT_BRIDGE_ENTRY_Y ||
                g_camera_x != 0 ||
                g_camera_y != SHAFT_BOTTOM_CAMERA_Y)
                g_auto_failed = 1;
            move_player(2, 0);
            return;
        }
        if (g_frame < SEAM_AUTO_SWITCH_FRAME) {
            if (g_shaft_horizontal ||
                g_player.y != SHAFT_BRIDGE_ENTRY_Y ||
                g_camera_x != 0 ||
                g_camera_y != SHAFT_BOTTOM_CAMERA_Y)
                g_auto_failed = 1;
            move_player(2, 0);
            return;
        }
        if (g_frame == SEAM_AUTO_SWITCH_FRAME) {
            if (retro_world_get_current_room_id(&g_world) != ROOM_SHAFT ||
                !g_shaft_horizontal ||
                g_player.x != SHAFT_SCROLL_START_X ||
                g_player.y != TURN_BRIDGE_ENTRY_Y ||
                g_player.facing != RETRO_FACING_EAST ||
                g_camera_x != 0 ||
                g_camera_y != TURN_BRIDGE_CAMERA_Y ||
                !room_pages_current())
                g_auto_failed = 1;
            move_player(2, 0);
            return;
        }
        if (g_frame == SEAM_AUTO_SWITCH_FRAME + 1 &&
            (retro_world_get_current_room_id(&g_world) != ROOM_SHAFT ||
             !g_shaft_horizontal ||
             g_player.x != SHAFT_SCROLL_START_X + 2 ||
             g_player.y != TURN_BRIDGE_ENTRY_Y ||
             g_player.facing != RETRO_FACING_EAST ||
             g_camera_x != 2 ||
             g_camera_y != TURN_BRIDGE_CAMERA_Y ||
             !room_pages_current()))
            g_auto_failed = 1;
        if (g_frame < SEAM_AUTO_OUT_END_FRAME) {
            move_player(2, 0);
            return;
        }
        if (g_frame == SEAM_AUTO_OUT_END_FRAME) {
            if (!g_shaft_horizontal ||
                g_player.x != SEAM_AUTO_OUT_X ||
                g_player.y != TURN_BRIDGE_ENTRY_Y ||
                g_camera_x == 0)
                g_auto_failed = 1;
            move_player(-2, 0);
            return;
        }
        if (g_frame < SEAM_AUTO_BACK_END_FRAME) {
            move_player(-2, 0);
            return;
        }
        if (g_frame == SEAM_AUTO_BACK_END_FRAME) {
            if (retro_world_get_current_room_id(&g_world) != ROOM_SHAFT ||
                g_shaft_horizontal ||
                g_player.x != SHAFT_SCROLL_START_X ||
                g_player.y != SHAFT_BRIDGE_ENTRY_Y ||
                g_camera_x != 0 ||
                g_camera_y != SHAFT_BOTTOM_CAMERA_Y ||
                !room_pages_current())
                g_auto_failed = 1;
            move_player(0, -2);
            return;
        }
        if (g_frame == SEAM_AUTO_BACK_END_FRAME + 1) {
            if (retro_world_get_current_room_id(&g_world) != ROOM_SHAFT ||
                g_shaft_horizontal ||
                g_player.x != SHAFT_SCROLL_START_X ||
                g_player.y != SHAFT_BRIDGE_ENTRY_Y - 2 ||
                g_player.facing != RETRO_FACING_NORTH ||
                g_camera_x != 0 ||
                g_camera_y != SHAFT_BOTTOM_CAMERA_Y - 2)
                g_auto_failed = 1;
            return;
        }
        if (g_frame == SEAM_AUTO_BACK_END_FRAME + 2) {
            if (retro_world_get_current_room_id(&g_world) != ROOM_SHAFT ||
                g_shaft_horizontal ||
                g_player.x != SHAFT_SCROLL_START_X ||
                g_player.y != SHAFT_BRIDGE_ENTRY_Y - 2 ||
                g_camera_x != 0 ||
                g_camera_y != SHAFT_BOTTOM_CAMERA_Y - 2 ||
                !room_pages_current())
                g_auto_failed = 1;
            else
                g_seam_auto_complete = 1;
        }
        return;
    }

    if ((g_frame == 122 || g_frame == 182 ||
         g_frame == 242 || g_frame == 322 || g_frame == 382) &&
        (g_pending_exit || !room_pages_current()))
        g_auto_failed = 1;

    if (g_frame == 320 &&
        (retro_world_get_current_room_id(&g_world) != ROOM_GALLERY ||
         g_camera_x != GALLERY_WORLD_WIDTH - SCREEN_WIDTH ||
         g_player.x != GALLERY_SEAM_X))
        g_auto_failed = 1;
    if (g_frame == 321 &&
        (retro_world_get_current_room_id(&g_world) != ROOM_TOWER ||
         g_player.x != TOWER_SEAM_X ||
         g_player.y != TOWER_SEAM_Y + TILE_SIZE ||
         g_player.facing != RETRO_FACING_NORTH ||
         g_camera_x != -16 || g_camera_y != 216))
        g_auto_failed = 1;
    if (g_frame == 381 &&
        (retro_world_get_current_room_id(&g_world) != ROOM_GALLERY ||
         g_player.x != GALLERY_SEAM_X ||
         g_player.y != GALLERY_DOOR_Y + 24 ||
         g_player.facing != RETRO_FACING_SOUTH ||
         g_camera_x != GALLERY_WORLD_WIDTH - SCREEN_WIDTH ||
         g_camera_y != -12))
        g_auto_failed = 1;

    if (g_frame == 8 || g_frame == 9) {
        g_player.x = g_npc_brains[0]->x;
        g_player.y = g_npc_brains[0]->y;
        update_character_parts(&g_player);
        return;
    }

    if (g_frame == 10 || g_frame == 12) {
        auto_interact_npc(0);
        return;
    }

    if (g_frame == 20) {
        g_player.x = GARDEN_DOOR_X + 8;
        g_player.y = GARDEN_DOOR_Y;
        update_character_parts(&g_player);
        try_room_exit();
        if (retro_world_get_current_room_id(&g_world) != ROOM_GARDEN ||
            g_room_transitions != 0)
            g_auto_failed = 1;
        return;
    }
    if (g_frame == 60) {
        g_player.x = CHEST_X - CHARACTER_GROUND_X;
        g_player.y = CHEST_Y + TILE_SIZE;
        update_character_parts(&g_player);
        interact_world();
        return;
    }
    if (g_frame == 70 || g_frame == 72 || g_frame == 74) {
        auto_interact_npc(1);
        return;
    }
    if (g_frame == 119) {
        g_player.x = GARDEN_DOOR_X + 9;
        g_player.y = GARDEN_DOOR_Y;
        update_character_parts(&g_player);
        return;
    }
    if (g_frame == 120) {
        g_player.x = GARDEN_DOOR_X + 9;
        g_player.y = GARDEN_DOOR_Y;
        update_character_parts(&g_player);
        try_room_exit();
        return;
    }
    if (g_frame == 130 || g_frame == 132 || g_frame == 134) {
        auto_interact_npc(0);
        return;
    }
    if (g_frame == 150 || g_frame == 152) {
        auto_interact_npc(1);
        return;
    }
    if (g_frame == 180) {
        g_player.x = HALL_NORTH_DOOR_X + 8;
        g_player.y = 0;
        update_character_parts(&g_player);
        try_room_exit();
        return;
    }
    if (g_frame == 290 || g_frame == 292) {
        auto_interact_npc(0);
        return;
    }
    if (g_frame == 294 || g_frame == 296) {
        auto_interact_npc(1);
        return;
    }
    if (g_frame == 240) {
        g_player.x = TOWER_DOOR_X + 8;
        g_player.y = 0;
        update_character_parts(&g_player);
        try_room_exit();
        return;
    }
    if (g_frame == 241) {
        g_player.x = 144;
        g_player.y = GALLERY_DOOR_Y;
        update_character_parts(&g_player);
        return;
    }
    if (g_frame == 300) {
        g_player.x = GALLERY_SEAM_X;
        g_player.y = GALLERY_DOOR_Y + TILE_SIZE;
        update_character_parts(&g_player);
        return;
    }
    if (g_frame == 320) {
        move_player(0, -2);
        return;
    }
    if (g_frame == 379) {
        g_player.x = TOWER_SEAM_X;
        g_player.y = TOWER_SEAM_Y + 24;
        update_character_parts(&g_player);
        return;
    }
    if (g_frame == 380) {
        move_player(0, 2);
        return;
    }
    if (g_frame > 380) move_player(-2, 0);
    else if (g_frame > 320) move_player(0, -2);
    else if (g_frame > 240) move_player(2, 0);
    else if (g_frame > 180) move_player(0, -2);
    else if (g_frame > 120) move_player(0, -2);
    else if (phase < 80) move_player(0, 2);
    else if (phase < 120) move_player(2, 0);
    else if (phase < 200) move_player(0, -2);
    else move_player(-2, 0);

}

static void update_manual_input(int *running)
{
    if (retro_key_down(KEY_ESC)) {
        *running = 0;
        return;
    }
    if (retro_key_down(KEY_LEFT)) move_player(-2, 0);
    if (retro_key_down(KEY_RIGHT)) move_player(2, 0);
    if (retro_key_down(KEY_UP)) move_player(0, -2);
    if (retro_key_down(KEY_DOWN)) move_player(0, 2);
    if (retro_key_pressed(KEY_SPACE)) {
        interact_world();
        return;
    }
    if (retro_key_pressed(KEY_ENTER) ||
        retro_key_pressed(KEY_NUMPAD_ENTER)) try_room_exit();
}

static int depth_order_valid(void)
{
    uint8_t position;

    for (position = 1; position < g_depth_scene.count; position++) {
        const retro_depth_item_t *left = &g_depth_scene.items[
            g_depth_scene.order[position - 1]];
        const retro_depth_item_t *right = &g_depth_scene.items[
            g_depth_scene.order[position]];
        if (left->plane > right->plane) return 0;
        if (left->plane == right->plane && left->depth_y > right->depth_y)
            return 0;
        if (left->plane == right->plane && left->depth_y == right->depth_y &&
            left->suborder > right->suborder) return 0;
    }
    return 1;
}

static uint16_t read_pit(void)
{
    uint16_t count;

    outp(PIT_COMMAND, 0x00);
    count = inp(PIT_CHANNEL_0);
    count |= (uint16_t)inp(PIT_CHANNEL_0) << 8;
    return count;
}

static uint32_t read_bios_ticks(void)
{
    union REGS regs;

    regs.h.ah = 0;
    int86(0x1A, &regs, &regs);
    return ((uint32_t)regs.x.cx << 16) | regs.x.dx;
}

static uint32_t elapsed_bios_ticks(uint32_t started, uint32_t ended)
{
    if (ended >= started) return ended - started;
    return BIOS_TICKS_PER_DAY - started + ended;
}

static void profile_timer_start(void)
{
    volatile uint8_t delay;

    _disable();
    outp(PIT_COMMAND, 0x34);
    outp(PIT_CHANNEL_0, 0);
    outp(PIT_CHANNEL_0, 0);
    delay = inp(0x61);
    delay = inp(0x61);
    delay = inp(0x61);
    (void)delay;
    _enable();
}

static void profile_timer_stop(void)
{
    _disable();
    outp(PIT_COMMAND, 0x36);
    outp(PIT_CHANNEL_0, 0);
    outp(PIT_CHANNEL_0, 0);
    _enable();
}

static uint16_t elapsed_ticks(uint16_t start, uint16_t end)
{
    return (uint16_t)(start - end);
}

static void profile_max(uint16_t *maximum, uint16_t start)
{
    uint16_t elapsed = elapsed_ticks(start, read_pit());

    if (elapsed > *maximum) *maximum = elapsed;
}

static void render_frame(void)
{
    retro_depth_batch_stats_t stats;
    page_tile_update_t tile_update;
    uint16_t frame_start = 0;
    uint16_t phase_start = 0;
    uint8_t page;
    uint8_t update_tiles;

    if (g_auto_mode) frame_start = read_pit();
    page = (uint8_t)retro_pageflip_get_draw_page(&g_pageflip);
    plan_page_tile_update(page, &tile_update);
    update_tiles = tile_update.full ||
                   tile_update.delta_x || tile_update.delta_y;
    if (tile_update.full) {
        invalidate_depth_page(page);
        if (g_auto_mode) phase_start = read_pit();
        if (!draw_page_tiles(page)) g_auto_failed = 1;
        if (g_auto_mode) profile_max(&g_profile_tiles_max, phase_start);
    } else {
        g_page_tile_x[page] = tile_update.tile_x;
        g_page_tile_y[page] = tile_update.tile_y;
    }
    if (g_auto_mode) phase_start = read_pit();
    build_depth_page_batch(page, &stats);
    if (g_auto_mode) profile_max(&g_profile_build_max, phase_start);

    if (!tile_update.full) {
        if (g_auto_mode) phase_start = read_pit();
        speech_restore_page(page);
        retro_sprite_batch_execute_restore(&g_batch);
        if (g_auto_mode) profile_max(&g_profile_restore_max, phase_start);
    }
    if (!tile_update.full && g_shaft_horizontal &&
        (g_turn_mirror_pending & (uint8_t)(1u << page))) {
        uint16_t page_base = retro_pageflip_get_page_col(
            &g_pageflip, page);

        retro_modex_vram_copy_rect(
            page_base + HORIZONTAL_PRIMARY_BYTES, page_base,
            HORIZONTAL_PRIMARY_BYTES, HORIZONTAL_PAGE_ROWS,
            HORIZONTAL_SCREEN_STRIDE, HORIZONTAL_SCREEN_STRIDE);
        g_turn_mirror_pending &= (uint8_t)~(1u << page);
    }
    if (!tile_update.full && update_tiles) {
        if (g_auto_mode) phase_start = read_pit();
        if (!stream_page_tile_edges(page, &tile_update)) g_auto_failed = 1;
        if (g_auto_mode) profile_max(&g_profile_tiles_max, phase_start);
    }
    if (g_auto_mode) phase_start = read_pit();
    retro_sprite_batch_execute_save_draw(&g_batch);
    speech_draw_page(page, &stats);
    if (g_auto_mode) {
        uint16_t frame_ticks;
        uint16_t save_draw_ticks = elapsed_ticks(phase_start, read_pit());

        if (save_draw_ticks > g_profile_save_draw_max)
            g_profile_save_draw_max = save_draw_ticks;
        if (g_speech.active) {
            if (save_draw_ticks > g_profile_speech_save_draw_max)
                g_profile_speech_save_draw_max = save_draw_ticks;
        } else if (save_draw_ticks > g_profile_quiet_save_draw_max) {
            g_profile_quiet_save_draw_max = save_draw_ticks;
        }
        frame_ticks = elapsed_ticks(frame_start, read_pit());
        if (update_tiles) {
            g_profile_redraw_frames++;
            if (frame_ticks > g_profile_redraw_max)
                g_profile_redraw_max = frame_ticks;
        } else if (frame_ticks > g_profile_steady_max) {
            g_profile_steady_max = frame_ticks;
        }
    }
    retro_pageflip_flip(&g_pageflip,
                        page_scroll_x(page), page_scroll_y(page));
    update_hud();
    if (stats.submitted > g_max_visible) g_max_visible = stats.submitted;
    if (stats.dropped || !depth_order_valid()) g_auto_failed = 1;
}

static void init_engine(void)
{
    uint8_t initial_room;
    uint8_t initial_entrance;

    build_tiles();
    if (g_auto_mode && !padding_tile_is_black()) g_auto_failed = 1;
    build_room_maps();
    build_turn_preload();
    build_character(0, g_character_pixels[0]);
    build_character(1, g_character_pixels[1]);
    build_character(2, g_character_pixels[2]);
    build_tree();
    build_arch();
    build_chest();
    build_interaction_marker();
    if (!init_room_definitions()) exit(1);
    retro_viewport_init(&g_room_viewport, 0, 0,
                        SCREEN_WIDTH, GAME_HEIGHT);

    retro_modex_init_ex(SCREEN_HEIGHT, HORIZONTAL_SCREEN_STRIDE, 0);
    retro_splitscreen_set(GAME_HEIGHT, 1);
    set_palette();
    retro_keyboard_init();
    retro_depth_scene_init(&g_depth_scene, g_depth_items,
                           g_depth_order, g_depth_positions,
                           DEPTH_CAPACITY);
    if (retro_npc_manager_init(&g_npc_manager, g_npc_definitions,
                               NPC_DEFINITION_COUNT) != 0) {
        printf("ERROR: NPC manager initialization failed\n");
        exit(1);
    }
    retro_npc_manager_set_callbacks(
        &g_npc_manager, move_npc, handle_npc_event, think_npc, NULL);
    init_depth_sprites();
    retro_pageflip_sprite_init(
        &g_interaction_marker,
        g_interaction_marker_backgrounds[0],
        g_interaction_marker_backgrounds[1]);
    speech_init();

    retro_goal_init_reach(&g_goal, GARDEN_DOOR_X,
                          GARDEN_DOOR_Y, DOOR_WIDTH, TILE_SIZE);
    retro_goal_set_id(&g_goal, 1);
    retro_goal_set_description(&g_goal, "Reach the far doorway");
    retro_level_init(&g_level, &g_goal, 1, 1);
    retro_level_set_id(&g_level, LEVEL_RPG_DEMO);
    retro_level_set_rooms(&g_level, g_rooms, 5,
                          load_room, unload_room, &g_world);
    if (g_auto_mode && !g_seam_auto_mode) {
        initial_room = ROOM_GARDEN;
        initial_entrance = ENTRANCE_GARDEN_START;
    } else {
        initial_room = ROOM_SHAFT;
        initial_entrance = ENTRANCE_SHAFT_START;
    }
    if (!retro_world_init(&g_world, g_world_levels, 1,
                          g_world_flags, WORLD_FLAG_COUNT) ||
        !retro_world_enter(&g_world, LEVEL_RPG_DEMO, initial_room,
                           initial_entrance)) {
        printf("ERROR: initial world load failed\n");
        exit(1);
    }
    retro_level_start(&g_level);
}

int main(int argc, char **argv)
{
    int running = 1;

    if (!retro_require_386()) return 1;

    if (argc > 1 && strcmp(argv[1], "-auto") == 0) {
        g_auto_mode = 1;
    } else if (argc > 1 && strcmp(argv[1], "-seam-auto") == 0) {
        g_auto_mode = 1;
        g_seam_auto_mode = 1;
    } else if (argc > 1 && strcmp(argv[1], "-verify-turn") == 0) {
        g_auto_mode = 1;
        g_seam_auto_mode = 1;
        g_turn_verify_mode = 1;
    }
    if (g_auto_mode) setvbuf(stdout, 0, _IONBF, 0);
    printf("Top-down 2.5D depth demo\n");
    printf("Arrow keys move, Space interacts, Enter uses room exits.\n");
    printf("In the shaft, move Down then Right; return to the corner and move Up.\n");
    printf("The garden key unlocks the stone house at the east end of the path.\n");
    if (!g_auto_mode) {
        printf("Press any key to start...\n");
        getch();
    }

    init_engine();
    if (g_auto_mode) profile_timer_start();
    while (running) {
        uint8_t advance_game = (uint8_t)!speech_blocks_game();

        retro_keyboard_update();
        if (advance_game) {
            if (g_auto_mode) update_auto_input();
            else update_manual_input(&running);
        } else {
            if (!g_auto_mode && retro_key_down(KEY_ESC)) running = 0;
            speech_count_frame();
            if (g_speech.active && speech_pages_current() &&
                (g_auto_mode || retro_key_pressed(KEY_SPACE)))
                speech_advance();
        }
        if (!running) break;
        if (advance_game && !g_speech.active) {
            update_npcs();
            if (!g_speech.active) {
                if (player_is_on_bridge())
                    set_character_plane(&g_player, RETRO_DEPTH_PLANE_UPPER);
                else
                    set_character_plane(&g_player, RETRO_DEPTH_PLANE_WORLD);
                update_camera();
            }
        }
        if (speech_blocks_game() && speech_pages_current())
            retro_modex_wait_vblank();
        else
            render_frame();
        if (advance_game && !g_speech.active) {
            process_pending_exit();
            retro_level_check_reach_goals(&g_level,
                g_player.x + 3, g_player.y + 25, 10, 7);
            retro_level_update(&g_level);
        }
        if (advance_game) {
            g_frame++;
            if (g_auto_mode && (g_frame % 70) == 0) {
                printf("AUTO FRAME %u\n", g_frame);
                fflush(stdout);
            }
        }
        if (g_auto_mode &&
            g_frame >= (g_seam_auto_mode ? SEAM_AUTO_FRAMES : AUTO_FRAMES))
            running = 0;
    }
    if (g_auto_mode) profile_timer_stop();

    retro_level_leave_room(&g_level);
    retro_keyboard_shutdown();
    retro_splitscreen_disable();
    retro_modex_shutdown();
    if (g_auto_mode) {
        if (g_seam_auto_mode) {
            if (!g_seam_auto_complete || g_room_transitions != 0 ||
                g_bridge_transitions != 2 ||
                g_directional_seam_transitions != 2 ||
                g_turn_handoffs != 2 ||
                g_room_visit_mask != 0x10 || g_pending_exit ||
                g_pending_shaft_orientation ||
                g_transition_bridge_active || g_seam_spawn_pending ||
                g_turn_screen_jump_max != 0 ||
                g_turn_handoff_ticks_max >
                    TURN_HANDOFF_BIOS_TICK_BUDGET ||
                                (g_turn_verify_mode &&
                                 (g_turn_packed_verified != 1 ||
                                    g_turn_interleaved_verified != 1 ||
                                    g_turn_packed_verify.mismatches != 0 ||
                                    g_turn_interleaved_verify.mismatches != 0)) ||
                g_display_blanks != 1 ||
                retro_world_get_current_room_id(&g_world) != ROOM_SHAFT)
                g_auto_failed = 1;
                 printf("SEAM %s frames=%u rooms=%u bridges=%u seams=%u turns=%u ticks=%u jump=%u visited=%u blanks=%u\n",
                   g_auto_failed ? "FAIL" : "PASS", g_frame,
                   g_room_transitions, g_bridge_transitions,
                   g_directional_seam_transitions,
                   g_turn_handoffs, g_turn_handoff_ticks_max,
                     g_turn_screen_jump_max, g_room_visit_mask,
                     g_display_blanks);
            if (g_turn_verify_mode) {
                printf("TURN VERIFY %s packed=%lu interleaved=%lu",
                       g_auto_failed ? "FAIL" : "PASS",
                       g_turn_packed_verify.mismatches,
                       g_turn_interleaved_verify.mismatches);
                if (g_turn_packed_verify.mismatches)
                    printf(" packed_first=%04X/%u/%02X/%02X",
                           g_turn_packed_verify.first_addr,
                           g_turn_packed_verify.first_plane,
                           g_turn_packed_verify.first_expected,
                           g_turn_packed_verify.first_actual);
                if (g_turn_interleaved_verify.mismatches)
                    printf(" interleaved_first=%04X/%u/%02X/%02X",
                           g_turn_interleaved_verify.first_addr,
                           g_turn_interleaved_verify.first_plane,
                           g_turn_interleaved_verify.first_expected,
                           g_turn_interleaved_verify.first_actual);
                printf("\n");
            }
        } else {
        if (!retro_world_get_flag(&g_world, WORLD_FLAG_GARDEN_KEY) ||
            g_room_transitions != 5 || g_room_visit_mask != 0x0F ||
            !g_small_room_centered || !g_tower_vertical_scroll_seen ||
            !g_gallery_horizontal_scroll_seen || g_hud_updates < 5 ||
            g_hud_tile_updates != g_room_transitions + 2 ||
            g_max_camera_x <= 32 ||
            g_npc_interactions != 14 || g_npc_service_events != 14 ||
            !g_npc_motion_seen ||
            g_npc_event_mask != NPC_SEEN_REQUIRED ||
            g_npc_behavior_mask != NPC_BEHAVIORS_REQUIRED ||
            !g_npc_melee_events || !g_npc_ranged_events ||
            g_npc_arrivals != 1 || !g_npc_custom_events ||
            !g_demo_trade_done || !g_demo_gift_received ||
            !g_demo_theft_seen || !g_demo_quest_started ||
            !g_demo_quest_done || !g_page_edge_columns ||
            !g_page_edge_rows || g_pending_exit ||
            g_transition_bridge_active ||
            g_seam_spawn_pending ||
            g_bridge_transitions != g_room_transitions ||
            g_directional_seam_transitions != 2 ||
            !g_panned_bridge_transitions || g_display_blanks != 1 ||
            !g_player_speech_frames || !g_npc_speech_frames ||
            g_speech_max_pieces < 2 || !g_speech_continuations ||
            g_interaction_marker_frames < 2 ||
            retro_world_get_current_room_id(&g_world) != ROOM_GALLERY)
            g_auto_failed = 1;
        printf("AUTO %s frames=%u visible=%u shifts=%u rooms=%u bridges=%u seams=%u panned=%u blanks=%u visited=%u hud=%u tiles=%u camera_x=%d npc=%u services=%u speech=%u/%u/%u/%u marker=%u events=%04X behavior=%02X combat=%u/%u errand=%u custom=%u pages=%u edges=%u/%u\n",
               g_auto_failed ? "FAIL" : "PASS",
               g_frame, g_max_visible, g_total_depth_shifts,
               g_room_transitions, g_bridge_transitions,
               g_directional_seam_transitions,
               g_panned_bridge_transitions, g_display_blanks,
               g_room_visit_mask, g_hud_updates,
               g_hud_tile_updates, g_max_camera_x, g_npc_interactions,
               g_npc_service_events, g_player_speech_frames,
               g_npc_speech_frames, g_speech_max_pieces,
               g_speech_continuations, g_interaction_marker_frames,
               g_npc_event_mask,
               g_npc_behavior_mask, g_npc_melee_events,
               g_npc_ranged_events, g_npc_arrivals,
               g_npc_custom_events, g_page_full_redraws,
               g_page_edge_columns, g_page_edge_rows);
                                 printf("PROFILE ticks build=%u restore=%u tiles=%u save_draw=%u/%u/%u steady=%u redraw=%u redraw_frames=%u\n",
                   g_profile_build_max, g_profile_restore_max,
                     g_profile_tiles_max, g_profile_save_draw_max,
                                         g_profile_quiet_save_draw_max,
                                         g_profile_speech_save_draw_max,
                     g_profile_steady_max,
                   g_profile_redraw_max, g_profile_redraw_frames);
                }
    }
    return g_auto_failed ? 1 : 0;
}
