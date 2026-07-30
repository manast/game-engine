#include <stdio.h>
#include <string.h>

#include "retro/powerup.h"

static int tests_run;
static int tests_passed;
static uint8_t collected_type;
static uint8_t collected_level;
static uint16_t collected_data;
static uint8_t expired_type;

#define CHECK(condition, message) do { \
    tests_run++; \
    if (condition) { tests_passed++; } \
    else { printf("FAIL: %s\n", message); } \
} while (0)

static void on_collect(
    const retro_powerup_definition_t *definition,
    const retro_powerup_pickup_t *pickup,
    uint8_t level,
    void *user_data)
{
    (void)user_data;
    collected_type = definition->type;
    collected_level = level;
    collected_data = pickup->user_data;
}

static void on_expire(
    const retro_powerup_definition_t *definition,
    void *user_data)
{
    (void)user_data;
    expired_type = definition->type;
}

int main(void)
{
    static const retro_powerup_definition_t definitions[] = {
        { 1, RETRO_POWERUP_FLAG_STACK_LEVEL, 3, 12, 12,
          0, 1, 120, 0 },
        { 2, RETRO_POWERUP_FLAG_TIMED | RETRO_POWERUP_FLAG_ADD_TIME,
          1, 8, 8, 0, 0, 0, 3 },
        { 3, RETRO_POWERUP_FLAG_INSTANT, 1, 8, 8,
          0, 0, 0, 0 }
    };
    retro_powerup_manager_t manager;
    retro_powerup_pickup_t *pickup;
    int index;

    CHECK(retro_powerup_manager_init(&manager, definitions, 3) == 0,
          "valid definitions initialize");
    retro_powerup_manager_set_callbacks(&manager,
                                         on_collect, on_expire, NULL);

    pickup = retro_powerup_spawn(&manager, 1, 20, 10, 77);
    CHECK(pickup != NULL, "pickup spawns");
    CHECK(retro_powerup_active_pickups(&manager) == 1,
          "active count increments");
    retro_powerup_manager_update(&manager, 0, 0, 320, 200);
    CHECK(pickup->y == 11 && pickup->lifetime == 119,
          "pickup movement and lifetime update");
    CHECK(retro_powerup_manager_collect(&manager, 18, 9, 16, 16) == 1,
          "overlapping pickup collects");
    CHECK(collected_type == 1 && collected_level == 1 &&
          collected_data == 77, "collection callback receives state");
    CHECK(retro_powerup_get_level(&manager, 1) == 1,
          "permanent effect activates");

    retro_powerup_grant(&manager, 1, 0);
    retro_powerup_grant(&manager, 1, 0);
    retro_powerup_grant(&manager, 1, 0);
    CHECK(retro_powerup_get_level(&manager, 1) == 3,
          "stacking clamps at max level");

    retro_powerup_grant(&manager, 2, 0);
    CHECK(retro_powerup_get_time(&manager, 2) == 3,
          "timed effect starts at configured duration");
    retro_powerup_manager_update(&manager, 0, 0, 320, 200);
    retro_powerup_grant(&manager, 2, 0);
    CHECK(retro_powerup_get_time(&manager, 2) == 5,
          "add-time effect extends remaining duration");
    for (index = 0; index < 5; index++)
        retro_powerup_manager_update(&manager, 0, 0, 320, 200);
    CHECK(!retro_powerup_is_active(&manager, 2) && expired_type == 2,
          "timed effect expires and notifies");

    retro_powerup_grant(&manager, 3, 91);
    CHECK(collected_type == 3 && collected_level == 1 &&
          collected_data == 91, "instant grant invokes callback");
    CHECK(!retro_powerup_is_active(&manager, 3),
          "instant grant creates no persistent state");

    for (index = 0; index < RETRO_POWERUP_MAX_PICKUPS; index++)
        CHECK(retro_powerup_spawn(&manager, 1, 0, 0, 0) != NULL,
              "pickup pool accepts capacity");
    CHECK(retro_powerup_spawn(&manager, 1, 0, 0, 0) == NULL,
          "pickup pool rejects overflow");

    retro_powerup_manager_reset(&manager);
    CHECK(retro_powerup_active_pickups(&manager) == 0 &&
          !retro_powerup_is_active(&manager, 1),
          "reset clears pickups and effects");

    printf("Power-up tests: %d/%d passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}