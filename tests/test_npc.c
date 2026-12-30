#include <stdio.h>
#include <string.h>

#include "retro/npc.h"

static int tests_run;
static int tests_passed;
static uint8_t last_event;
static uint16_t last_service;
static uint16_t last_payload;
static retro_npc_t *last_event_npc;
static uint8_t event_count;
static uint8_t clamp_movement;
static uint8_t block_movement;

#define CHECK(condition, message) do { \
    tests_run++; \
    if (condition) tests_passed++; \
    else printf("FAIL: %s\n", message); \
} while (0)

static void on_move(
    retro_npc_t *npc,
    int16_t dx,
    int16_t dy,
    int16_t *result_x,
    int16_t *result_y,
    void *user_data)
{
    (void)npc;
    (void)dx;
    (void)dy;
    (void)user_data;
      if (block_movement) {
            *result_x = npc->x;
            *result_y = npc->y;
            return;
      }
    if (clamp_movement && *result_x > 2) *result_x = 2;
    if (clamp_movement && *result_y > 2) *result_y = 2;
}

static void on_event(const retro_npc_event_t *event, void *user_data)
{
    (void)user_data;
    last_event = event->type;
    last_service = event->service;
    last_payload = event->payload;
    last_event_npc = event->npc;
    event_count++;
}

static void on_think(
    retro_npc_t *npc,
    const retro_npc_target_t *target,
    retro_npc_intent_t *intent,
    void *user_data)
{
    (void)npc;
    (void)target;
    (void)user_data;
    intent->dx = 4;
    intent->dy = 3;
    intent->event = RETRO_NPC_EVENT_CUSTOM;
    intent->payload = 99;
}

static void clear_events(void)
{
    last_event = RETRO_NPC_EVENT_NONE;
    last_service = 0;
    last_payload = 0;
    last_event_npc = NULL;
    event_count = 0;
}

int main(void)
{
    static const retro_npc_definition_t definitions[] = {
        { 1, RETRO_NPC_BEHAVIOR_IDLE, RETRO_NPC_FRIENDLY, 0,
          RETRO_NPC_SERVICE_TALK | RETRO_NPC_SERVICE_HINT,
          RETRO_NPC_SERVICE_TALK, 24, 0, 0, 0, 0, 0, 101 },
        { 2, RETRO_NPC_BEHAVIOR_FOLLOW, RETRO_NPC_NEUTRAL, 2,
          0, 0, 3, 0, 0, 0, 0, 0, 202 },
        { 3, RETRO_NPC_BEHAVIOR_FLEE, RETRO_NPC_NEUTRAL, 2,
          0, 0, 0, 20, 0, 0, 0, 0, 303 },
        { 4, RETRO_NPC_BEHAVIOR_GUARD, RETRO_NPC_HOSTILE, 1,
          RETRO_NPC_SERVICE_MELEE | RETRO_NPC_SERVICE_RANGED,
          0, 0, 20, 2, 8, 3, 0, 404 },
        { 5, RETRO_NPC_BEHAVIOR_PATH, RETRO_NPC_FRIENDLY, 1,
          RETRO_NPC_SERVICE_QUEST, RETRO_NPC_SERVICE_QUEST,
          16, 0, 0, 0, 0, 0, 505 },
        { 6, RETRO_NPC_BEHAVIOR_CUSTOM, RETRO_NPC_NEUTRAL, 1,
          0, 0, 0, 0, 0, 0, 0, 0, 606 },
        { 7, RETRO_NPC_BEHAVIOR_WANDER, RETRO_NPC_NEUTRAL, 1,
          0, 0, 0, 0, 0, 0, 0, 4, 707 }
    };
    static const retro_path_keyframe_t errand_path[] = {
        { 0, 0, 0 }, { 6, 0, 3 }
    };
    retro_npc_manager_t manager;
    retro_npc_target_t target;
    retro_npc_t *villager;
    retro_npc_t *nearer_villager;
    retro_npc_t *follower;
    retro_npc_t *runner;
    retro_npc_t *guard;
    retro_npc_t *errand;
    retro_npc_t *custom;
    retro_npc_t *wanderer;
    int index;

    CHECK(retro_npc_manager_init(&manager, definitions, 7) == 0,
          "manager accepts valid definitions");
    retro_npc_manager_set_callbacks(
        &manager, on_move, on_event, on_think, NULL);
    memset(&target, 0, sizeof(target));
    target.active = 1;
    target.user_data = 77;

    villager = retro_npc_spawn(&manager, 1, 10, 10);
    nearer_villager = retro_npc_spawn(&manager, 1, 20, 10);
    CHECK(villager != NULL && nearer_villager != NULL,
          "NPC instances spawn from shared definitions");
    CHECK(retro_npc_manager_active_count(&manager) == 2,
          "active count tracks spawns");

    target.x = 18;
    target.y = 10;
    clear_events();
      CHECK(retro_npc_manager_find_interaction(
                    &manager, &target) == nearer_villager &&
              last_event == RETRO_NPC_EVENT_NONE,
              "interaction query selects without emitting an event");
    CHECK(retro_npc_manager_interact(&manager, &target) == nearer_villager,
          "interaction selects nearest in-range NPC");
    CHECK(last_event == RETRO_NPC_EVENT_INTERACT &&
          last_service == RETRO_NPC_SERVICE_TALK &&
          last_payload == 101 && last_event_npc == nearer_villager,
          "interaction reports primary service and definition payload");
    CHECK(retro_npc_request_service(&manager, nearer_villager, &target,
                                    RETRO_NPC_SERVICE_HINT) == 1 &&
          last_event == RETRO_NPC_EVENT_SERVICE &&
          last_service == RETRO_NPC_SERVICE_HINT,
          "supported service dispatches a semantic event");
    CHECK(retro_npc_request_service(&manager, nearer_villager, &target,
                                    RETRO_NPC_SERVICE_TRADE) == 0,
          "unsupported service is rejected");

    follower = retro_npc_spawn(&manager, 2, 0, 0);
    target.x = 10;
    target.y = 0;
    retro_npc_manager_update(&manager, &target);
    CHECK(follower->x == 2 && follower->y == 0 &&
          follower->facing == RETRO_NPC_FACING_EAST,
          "follow behavior approaches and faces the target");

    runner = retro_npc_spawn(&manager, 3, 10, 10);
    target.x = 5;
    target.y = 10;
    retro_npc_manager_update(&manager, &target);
    CHECK(runner->x == 12 && runner->facing == RETRO_NPC_FACING_EAST,
          "flee behavior moves away inside awareness range");

    guard = retro_npc_spawn(&manager, 4, 0, 0);
    target.x = 6;
    target.y = 0;
    clear_events();
    retro_npc_manager_update(&manager, &target);
    CHECK(last_event == RETRO_NPC_EVENT_RANGED &&
          last_service == RETRO_NPC_SERVICE_RANGED &&
          last_payload == 404 && guard->x == 0,
          "hostile guard emits ranged attack and holds position");
    clear_events();
    retro_npc_manager_update(&manager, &target);
    CHECK(event_count == 0, "attack cooldown suppresses repeated attacks");
    retro_npc_manager_update(&manager, &target);
    target.x = 2;
    retro_npc_manager_update(&manager, &target);
    CHECK(last_event == RETRO_NPC_EVENT_MELEE &&
          last_service == RETRO_NPC_SERVICE_MELEE,
          "melee attack takes priority at close range");

    errand = retro_npc_spawn(&manager, 5, 0, 0);
    CHECK(retro_npc_set_path(errand, errand_path, 2,
                             RETRO_PATH_ONCE) == 0,
          "errand NPC accepts a fixed path");
    clear_events();
    for (index = 0; index < 6; index++)
        retro_npc_manager_update(&manager, NULL);
    CHECK(errand->x == 6 && errand->y == 0 &&
          last_event == RETRO_NPC_EVENT_ARRIVED &&
          last_payload == 505,
          "one-shot path reaches its destination and emits arrival once");
    clear_events();
    retro_npc_manager_update(&manager, NULL);
    CHECK(event_count == 0, "finished path does not repeat arrival event");

    custom = retro_npc_spawn(&manager, 6, 0, 0);
    clamp_movement = 1;
    clear_events();
    retro_npc_manager_update(&manager, NULL);
    clamp_movement = 0;
    CHECK(custom->x == 2 && custom->y == 2,
          "movement callback resolves custom intent");
    CHECK(last_event == RETRO_NPC_EVENT_CUSTOM && last_payload == 99,
          "custom thinking emits game-defined action event");
    retro_npc_set_position(follower, 0, 0);
    target.x = 10;
    target.y = 0;
    block_movement = 1;
    retro_npc_manager_update(&manager, &target);
    block_movement = 0;
    CHECK(follower->x == 0 && follower->y == 0 &&
          follower->state == RETRO_NPC_STATE_IDLE,
          "blocked intent leaves NPC idle at its resolved position");

    retro_npc_set_services(nearer_villager, RETRO_NPC_SERVICE_HINT);
    target.x = nearer_villager->x;
    target.y = nearer_villager->y;
    clear_events();
    retro_npc_manager_interact(&manager, &target);
    CHECK(last_event == RETRO_NPC_EVENT_INTERACT && last_service == 0,
          "disabled primary service is not selected for interaction");

    wanderer = retro_npc_spawn(&manager, 7, 0, 0);
    for (index = 0; index < 80; index++)
        retro_npc_manager_update(&manager, NULL);
    CHECK(wanderer->x >= -4 && wanderer->x <= 4 &&
          wanderer->y >= -4 && wanderer->y <= 4,
          "wander behavior returns toward its home radius");

    retro_npc_despawn(&manager, villager);
    CHECK(!villager->active &&
          retro_npc_manager_active_count(&manager) == 7,
          "despawn releases a fixed pool slot");
    retro_npc_manager_reset(&manager);
    CHECK(retro_npc_manager_active_count(&manager) == 0,
          "manager reset clears runtime state");

    printf("NPC tests: %d/%d passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}