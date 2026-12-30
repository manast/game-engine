#include <stdio.h>
#include <string.h>
#include "retro/level.h"
#include "retro/world.h"

#define FLAG_CHEST_OPEN 3
#define FLAG_DUNGEON_KEY 7

static const retro_level_room_t field_rooms[] = {
    { 1, 0, 0, 352, 512, 16, 32, 0 },
    { 2, 0, 0, 352, 512, 160, 400, 0 }
};

static const retro_level_room_t dungeon_rooms[] = {
    { 3, 0, 0, 352, 512, 176, 400, 0 },
    { 9, 0, 0, 352, 512, 32, 32, 0 }
};

static const retro_world_entrance_t field_entrances[] = {
    { 10, 1, 16, 32, RETRO_FACING_SOUTH },
    { 11, 1, 304, 32, RETRO_FACING_WEST },
    { 20, 2, 160, 400, RETRO_FACING_NORTH }
};

static const retro_world_exit_t field_exits[] = {
    { 1, 1, 100, 100, 24, 16, 1, 2, 20, RETRO_WORLD_FLAG_NONE },
    { 2, 2, 150, 32, 32, 16, 2, 3, 30, FLAG_DUNGEON_KEY }
};

static const retro_world_entrance_t dungeon_entrances[] = {
    { 30, 3, 176, 400, RETRO_FACING_NORTH },
    { 90, 9, 32, 32, RETRO_FACING_SOUTH }
};

static const retro_world_exit_t dungeon_exits[] = {
    { 3, 3, 24, 24, 16, 16, 2, 9, 90, RETRO_WORLD_FLAG_NONE }
};

static retro_level_t field_level;
static retro_level_t dungeon_level;
static retro_world_t world;
static uint8_t world_flags[2];
static uint8_t load_count;
static uint8_t unload_count;
static uint8_t callback_saw_transition;
static uint8_t callback_entrance_id;
static int failed;

static const retro_world_level_t world_levels[] = {
    { 1, &field_level, field_entrances, 3, field_exits, 2 },
    { 2, &dungeon_level, dungeon_entrances, 2, dungeon_exits, 1 }
};

#define CHECK(condition) do { \
    if (!(condition)) { \
        printf("FAIL line %d: %s\n", __LINE__, #condition); \
        failed = 1; \
        return; \
    } \
} while (0)

static int load_room(uint8_t level_id, const retro_level_room_t *room,
                     void *user_data)
{
    retro_world_t *active_world = (retro_world_t *)user_data;
    const retro_world_entrance_t *entrance;

    (void)level_id;
    load_count++;
    if (retro_world_is_transitioning(active_world))
        callback_saw_transition++;
    entrance = retro_world_get_current_entrance(active_world);
    callback_entrance_id = entrance ? entrance->id : RETRO_WORLD_NO_ENTRANCE;
    return room->id != 9;
}

static void unload_room(uint8_t level_id, const retro_level_room_t *room,
                        void *user_data)
{
    (void)level_id;
    (void)room;
    (void)user_data;
    unload_count++;
}

static void setup_world(void)
{
    memset(&field_level, 0, sizeof(field_level));
    memset(&dungeon_level, 0, sizeof(dungeon_level));
    memset(&world, 0, sizeof(world));
    memset(world_flags, 0xFF, sizeof(world_flags));
    load_count = 0;
    unload_count = 0;
    callback_saw_transition = 0;
    callback_entrance_id = RETRO_WORLD_NO_ENTRANCE;

    retro_level_init(&field_level, 0, 0, 0);
    retro_level_set_id(&field_level, 1);
    retro_level_set_rooms(&field_level, field_rooms, 2,
                          load_room, unload_room, &world);
    retro_level_init(&dungeon_level, 0, 0, 0);
    retro_level_set_id(&dungeon_level, 2);
    retro_level_set_rooms(&dungeon_level, dungeon_rooms, 2,
                          load_room, unload_room, &world);
    CHECK(retro_world_init(&world, world_levels, 2,
                           world_flags, 16));
}

static void test_entrances_exits_and_flags(void)
{
    const retro_world_entrance_t *entrance;
    const retro_world_exit_t *exit_def;

    setup_world();
    CHECK(!failed);
    CHECK(!retro_world_get_flag(&world, FLAG_CHEST_OPEN));
    CHECK(!retro_world_get_flag(&world, FLAG_DUNGEON_KEY));

    CHECK(retro_world_enter(&world, 1, 1, 10));
    entrance = retro_world_get_current_entrance(&world);
    CHECK(entrance && entrance->x == 16 && entrance->y == 32);
    CHECK(entrance->facing == RETRO_FACING_SOUTH);
    CHECK(callback_entrance_id == 10);

    exit_def = retro_world_find_exit_at(&world, 104, 104, 8, 8);
    CHECK(exit_def && exit_def->id == 1);
    CHECK(retro_world_follow_exit(&world, exit_def));
    CHECK(retro_world_get_current_level_id(&world) == 1);
    CHECK(retro_world_get_current_room_id(&world) == 2);
    CHECK(retro_world_get_current_entrance(&world)->id == 20);

    CHECK(retro_world_find_exit_at(&world, 154, 36, 8, 8) == 0);
    CHECK(retro_world_set_flag(&world, FLAG_CHEST_OPEN, 1));
    CHECK(retro_world_set_flag(&world, FLAG_DUNGEON_KEY, 1));
    CHECK(retro_world_get_flag(&world, FLAG_CHEST_OPEN));
    exit_def = retro_world_find_exit_at(&world, 154, 36, 8, 8);
    CHECK(exit_def && exit_def->id == 2);
    CHECK(retro_world_follow_exit(&world, exit_def));
    CHECK(retro_world_get_current_level_id(&world) == 2);
    CHECK(retro_world_get_current_room_id(&world) == 3);
    CHECK(retro_world_get_current_entrance(&world)->id == 30);
    CHECK(retro_world_get_flag(&world, FLAG_CHEST_OPEN));
    CHECK(callback_saw_transition == load_count);
}

static void test_failed_load_rolls_back(void)
{
    const retro_world_exit_t *exit_def;
    uint8_t old_load_count;

    setup_world();
    CHECK(!failed);
    CHECK(retro_world_enter(&world, 2, 3, 30));
    old_load_count = load_count;
    exit_def = retro_world_find_exit_at(&world, 28, 28, 8, 8);
    CHECK(exit_def && exit_def->id == 3);
    CHECK(!retro_world_follow_exit(&world, exit_def));
    CHECK(retro_world_get_current_level_id(&world) == 2);
    CHECK(retro_world_get_current_room_id(&world) == 3);
    CHECK(retro_world_get_current_entrance(&world)->id == 30);
    CHECK(retro_level_get_current_room(&dungeon_level)->id == 3);
    CHECK(load_count == (uint8_t)(old_load_count + 2));
    CHECK(!retro_world_is_transitioning(&world));
}

static void test_invalid_destination_preserves_room(void)
{
    uint8_t old_load_count;
    uint8_t old_unload_count;

    setup_world();
    CHECK(!failed);
    CHECK(retro_world_enter(&world, 1, 1, 11));
    old_load_count = load_count;
    old_unload_count = unload_count;
    CHECK(!retro_world_enter(&world, 1, 99, 11));
    CHECK(!retro_world_enter(&world, 1, 2, 99));
    CHECK(retro_world_get_current_room_id(&world) == 1);
    CHECK(retro_world_get_current_entrance(&world)->id == 11);
    CHECK(load_count == old_load_count);
    CHECK(unload_count == old_unload_count);
}

int main(void)
{
    printf("World graph and persistence tests\n");
    test_entrances_exits_and_flags();
    if (!failed) printf("  entrances, gated exits, flags      PASS\n");
    test_failed_load_rolls_back();
    if (!failed) printf("  failed load rollback               PASS\n");
    test_invalid_destination_preserves_room();
    if (!failed) printf("  invalid destination is atomic      PASS\n");
    printf("RESULT: %s\n", failed ? "FAIL" : "PASS");
    return failed ? 1 : 0;
}