#include <stdio.h>
#include <string.h>
#include "retro/level.h"

static const uint8_t room_content_a = 11;
static const uint8_t room_content_b = 22;
static const retro_level_room_t rooms[] = {
    { 3, 0, 0, 640, 400, 32, 48, &room_content_a },
    { 7, 640, 0, 320, 240, 672, 64, &room_content_b },
    { 9, 0, 400, 320, 240, 32, 432, 0 }
};

static char events[16];
static uint8_t event_count;
static uint8_t callback_transitioning;
static int failed;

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
    retro_level_t *level = (retro_level_t *)user_data;
    if (level_id != 4) {
        printf("FAIL line %d: level_id == 4\n", __LINE__);
        failed = 1;
        return 0;
    }
    if (retro_level_is_room_transitioning(level)) callback_transitioning++;
    events[event_count++] = (char)('A' + room->id);
    return room->id != 9;
}

static void unload_room(uint8_t level_id, const retro_level_room_t *room,
                        void *user_data)
{
    retro_level_t *level = (retro_level_t *)user_data;
    CHECK(level_id == 4);
    if (retro_level_is_room_transitioning(level)) callback_transitioning++;
    events[event_count++] = (char)('a' + room->id);
}

static void test_room_lifecycle(void)
{
    retro_level_t level;
    const retro_level_room_t *room;

    memset(events, 0, sizeof(events));
    event_count = 0;
    callback_transitioning = 0;
    retro_level_init(&level, 0, 0, 0);
    retro_level_set_id(&level, 4);
    retro_level_set_rooms(&level, rooms, 3, load_room, unload_room, &level);

    CHECK(retro_level_get_current_room(&level) == 0);
    CHECK(retro_level_enter_room(&level, 3));
    room = retro_level_get_current_room(&level);
    CHECK(room == &rooms[0]);
    CHECK(room->world_width == 640);
    CHECK(room->spawn_x == 32);
    CHECK(room->content == &room_content_a);
    CHECK(event_count == 1 && events[0] == 'D');

    CHECK(retro_level_enter_room(&level, 3));
    CHECK(event_count == 1);

    retro_level_start(&level);
    CHECK(retro_level_is_playing(&level));
    CHECK(retro_level_enter_room(&level, 7));
    CHECK(retro_level_is_playing(&level));
    CHECK(retro_level_get_current_room(&level) == &rooms[1]);
    CHECK(event_count == 3);
    CHECK(events[1] == 'd' && events[2] == 'H');

    CHECK(!retro_level_enter_room(&level, 9));
    CHECK(retro_level_get_current_room(&level) == 0);
    CHECK(event_count == 5);
    CHECK(events[3] == 'h' && events[4] == 'J');
    CHECK(callback_transitioning == 5);
    CHECK(!retro_level_is_room_transitioning(&level));
}

static void test_find_leave_and_reconfigure(void)
{
    retro_level_t level;

    event_count = 0;
    callback_transitioning = 0;
    retro_level_init(&level, 0, 0, 0);
    retro_level_set_id(&level, 4);
    retro_level_set_rooms(&level, rooms, 3, load_room, unload_room, &level);
    CHECK(retro_level_find_room(&level, 7) == &rooms[1]);
    CHECK(retro_level_find_room(&level, 99) == 0);
    CHECK(retro_level_enter_room(&level, 7));
    retro_level_leave_room(&level);
    CHECK(retro_level_get_current_room(&level) == 0);
    CHECK(event_count == 2);
    CHECK(events[0] == 'H' && events[1] == 'h');

    retro_level_set_rooms(&level, 0, 0, 0, 0, 0);
    CHECK(!retro_level_enter_room(&level, 7));
}

int main(void)
{
    printf("Level room lifecycle tests\n");
    test_room_lifecycle();
    if (!failed) printf("  room lifecycle and failure       PASS\n");
    test_find_leave_and_reconfigure();
    if (!failed) printf("  find, leave, and reconfigure     PASS\n");
    printf("RESULT: %s\n", failed ? "FAIL" : "PASS");
    return failed ? 1 : 0;
}