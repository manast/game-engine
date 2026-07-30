/*
 * test_actor_visibility.c - Unit tests for actor visibility state machine
 * 
 * These tests run on the host (macOS/Linux) to verify the state machine
 * logic without needing DOS/VGA hardware.
 * 
 * Build: cc -o test_actor tests/test_actor_visibility.c engine/src/actor/actor.c engine/src/viewport/viewport.c -Iengine/include
 * Run: ./test_actor
 */

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "retro/actor.h"
#include "retro/viewport.h"

/* Test counters */
static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) do { \
    printf("  [TEST] %s... ", name); \
    tests_run++; \
} while(0)

#define PASS() do { \
    printf("PASS\n"); \
    tests_passed++; \
} while(0)

#define FAIL(msg) do { \
    printf("FAIL: %s\n", msg); \
} while(0)

#define ASSERT_EQ(expected, actual, msg) do { \
    if ((expected) != (actual)) { \
        FAIL(msg); \
        printf("      Expected: %d, Got: %d\n", (int)(expected), (int)(actual)); \
        return; \
    } \
} while(0)

/*============================================================================
 * VIEWPORT TESTS
 *============================================================================*/

void test_viewport_init(void)
{
    retro_viewport_t vp;
    
    TEST("viewport_init");
    
    retro_viewport_init(&vp, 100, 50, 320, 200);
    
    ASSERT_EQ(100, vp.x, "x mismatch");
    ASSERT_EQ(50, vp.y, "y mismatch");
    ASSERT_EQ(320, vp.width, "width mismatch");
    ASSERT_EQ(200, vp.height, "height mismatch");
    
    PASS();
}

void test_viewport_intersects_fully_inside(void)
{
    retro_viewport_t vp;
    retro_rect_t rect;
    
    TEST("viewport_intersects (fully inside)");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    rect.x = 100;
    rect.y = 100;
    rect.width = 16;
    rect.height = 16;
    
    ASSERT_EQ(1, retro_viewport_intersects(&vp, &rect), "should intersect");
    
    PASS();
}

void test_viewport_intersects_partial_left(void)
{
    retro_viewport_t vp;
    retro_rect_t rect;
    
    TEST("viewport_intersects (partial left edge)");
    
    retro_viewport_init(&vp, 100, 0, 320, 200);
    rect.x = 90;   /* Partially outside left */
    rect.y = 100;
    rect.width = 16;
    rect.height = 16;
    
    ASSERT_EQ(1, retro_viewport_intersects(&vp, &rect), "should intersect");
    
    PASS();
}

void test_viewport_intersects_completely_left(void)
{
    retro_viewport_t vp;
    retro_rect_t rect;
    
    TEST("viewport_intersects (completely left)");
    
    retro_viewport_init(&vp, 100, 0, 320, 200);
    rect.x = 50;   /* Completely outside left */
    rect.y = 100;
    rect.width = 16;
    rect.height = 16;
    
    ASSERT_EQ(0, retro_viewport_intersects(&vp, &rect), "should not intersect");
    
    PASS();
}

void test_viewport_intersects_completely_right(void)
{
    retro_viewport_t vp;
    retro_rect_t rect;
    
    TEST("viewport_intersects (completely right)");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    rect.x = 400;  /* Completely outside right */
    rect.y = 100;
    rect.width = 16;
    rect.height = 16;
    
    ASSERT_EQ(0, retro_viewport_intersects(&vp, &rect), "should not intersect");
    
    PASS();
}

void test_viewport_intersects_touching_right_edge(void)
{
    retro_viewport_t vp;
    retro_rect_t rect;
    
    TEST("viewport_intersects (touching right edge - just outside)");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    rect.x = 320;  /* Just touching right edge */
    rect.y = 100;
    rect.width = 16;
    rect.height = 16;
    
    /* At x=320, rect starts exactly where viewport ends - no overlap */
    ASSERT_EQ(0, retro_viewport_intersects(&vp, &rect), "should not intersect");
    
    PASS();
}

void test_viewport_intersects_one_pixel_in(void)
{
    retro_viewport_t vp;
    retro_rect_t rect;
    
    TEST("viewport_intersects (one pixel overlap right)");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    rect.x = 319;  /* 1 pixel inside right edge */
    rect.y = 100;
    rect.width = 16;
    rect.height = 16;
    
    ASSERT_EQ(1, retro_viewport_intersects(&vp, &rect), "should intersect");
    
    PASS();
}

/*============================================================================
 * ACTOR VISIBILITY STATE MACHINE TESTS
 *============================================================================*/

void test_actor_starts_hidden(void)
{
    retro_actor_t actor;
    
    TEST("actor starts hidden");
    
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    ASSERT_EQ(ACTOR_HIDDEN, actor.state, "initial state should be HIDDEN");
    ASSERT_EQ(0, actor.was_visible, "was_visible should be 0");
    
    PASS();
}

void test_actor_enters_viewport(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("actor enters viewport -> DRAW");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    result = retro_actor_update_visibility(&actor, &vp);
    
    ASSERT_EQ(ACTOR_UPDATE_DRAW, result, "should need DRAW");
    ASSERT_EQ(ACTOR_ENTERING, actor.state, "state should be ENTERING");
    
    PASS();
}

void test_actor_after_commit_becomes_visible(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    
    TEST("actor commit after entering -> VISIBLE");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    retro_actor_update_visibility(&actor, &vp);
    retro_actor_commit(&actor);
    
    ASSERT_EQ(ACTOR_VISIBLE, actor.state, "state should be VISIBLE");
    ASSERT_EQ(1, actor.was_visible, "was_visible should be 1");
    
    PASS();
}

void test_actor_visible_no_move(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("actor visible + no move -> NONE");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    /* Frame 1: Enter */
    retro_actor_update_visibility(&actor, &vp);
    retro_actor_commit(&actor);
    
    /* Frame 2: Same position */
    result = retro_actor_update_visibility(&actor, &vp);
    
    ASSERT_EQ(ACTOR_UPDATE_NONE, result, "should need NONE");
    ASSERT_EQ(ACTOR_VISIBLE, actor.state, "state should be VISIBLE");
    
    PASS();
}

void test_actor_visible_moved(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("actor visible + moved -> MOVE");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    /* Frame 1: Enter */
    retro_actor_update_visibility(&actor, &vp);
    retro_actor_commit(&actor);
    
    /* Frame 2: Move actor */
    retro_actor_move(&actor, 10, 0);
    result = retro_actor_update_visibility(&actor, &vp);
    
    ASSERT_EQ(ACTOR_UPDATE_MOVE, result, "should need MOVE");
    ASSERT_EQ(ACTOR_VISIBLE, actor.state, "state should be VISIBLE");
    
    PASS();
}

void test_actor_exits_viewport(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("actor exits viewport -> RESTORE");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    /* Frame 1: Enter */
    retro_actor_update_visibility(&actor, &vp);
    retro_actor_commit(&actor);
    
    /* Frame 2: Scroll viewport so actor is outside */
    retro_viewport_set_position(&vp, 200, 0);  /* Actor at 100, viewport at 200-520 */
    result = retro_actor_update_visibility(&actor, &vp);
    
    ASSERT_EQ(ACTOR_UPDATE_RESTORE, result, "should need RESTORE");
    ASSERT_EQ(ACTOR_EXITING, actor.state, "state should be EXITING");
    
    PASS();
}

void test_actor_after_exit_becomes_hidden(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    
    TEST("actor commit after exiting -> HIDDEN");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    /* Frame 1: Enter */
    retro_actor_update_visibility(&actor, &vp);
    retro_actor_commit(&actor);
    
    /* Frame 2: Exit */
    retro_viewport_set_position(&vp, 200, 0);
    retro_actor_update_visibility(&actor, &vp);
    retro_actor_commit(&actor);
    
    ASSERT_EQ(ACTOR_HIDDEN, actor.state, "state should be HIDDEN");
    ASSERT_EQ(0, actor.was_visible, "was_visible should be 0");
    
    PASS();
}

/*============================================================================
 * THE BUG TEST: Re-entry after scrolling away and back
 *============================================================================*/

void test_actor_reentry_after_scroll_away_and_back(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("BUG TEST: actor re-enters after scroll away and back -> DRAW");
    
    /* Setup: viewport at origin, actor at (65, 100) */
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 65, 100, 16, 16, 0);
    
    printf("\n");
    
    /* Frame 1: Actor enters viewport */
    printf("      Frame 1: Actor at (%d,%d), Viewport at (%d,%d)\n",
           actor.world_x, actor.world_y, vp.x, vp.y);
    result = retro_actor_update_visibility(&actor, &vp);
    printf("      -> state=%s, update=%s, was_visible=%d\n",
           retro_actor_state_name(actor.state),
           retro_actor_update_name(result),
           actor.was_visible);
    ASSERT_EQ(ACTOR_UPDATE_DRAW, result, "frame 1: should need DRAW");
    retro_actor_commit(&actor);
    printf("      After commit: state=%s, was_visible=%d\n",
           retro_actor_state_name(actor.state), actor.was_visible);
    
    /* Frame 2: Scroll right, actor still visible */
    retro_viewport_set_position(&vp, 50, 0);
    printf("      Frame 2: Actor at (%d,%d), Viewport at (%d,%d)\n",
           actor.world_x, actor.world_y, vp.x, vp.y);
    result = retro_actor_update_visibility(&actor, &vp);
    printf("      -> state=%s, update=%s\n",
           retro_actor_state_name(actor.state),
           retro_actor_update_name(result));
    retro_actor_commit(&actor);
    
    /* Frame 3: Scroll more, actor exits (screen_x = 65 - 90 = -25, < -16) */
    retro_viewport_set_position(&vp, 90, 0);
    printf("      Frame 3: Actor at (%d,%d), Viewport at (%d,%d)\n",
           actor.world_x, actor.world_y, vp.x, vp.y);
    result = retro_actor_update_visibility(&actor, &vp);
    printf("      -> state=%s, update=%s\n",
           retro_actor_state_name(actor.state),
           retro_actor_update_name(result));
    ASSERT_EQ(ACTOR_UPDATE_RESTORE, result, "frame 3: should need RESTORE");
    retro_actor_commit(&actor);
    printf("      After commit: state=%s, was_visible=%d\n",
           retro_actor_state_name(actor.state), actor.was_visible);
    ASSERT_EQ(ACTOR_HIDDEN, actor.state, "frame 3: state should be HIDDEN");
    ASSERT_EQ(0, actor.was_visible, "frame 3: was_visible should be 0");
    
    /* Frame 4: Actor stays outside */
    retro_viewport_set_position(&vp, 100, 0);
    printf("      Frame 4: Actor at (%d,%d), Viewport at (%d,%d)\n",
           actor.world_x, actor.world_y, vp.x, vp.y);
    result = retro_actor_update_visibility(&actor, &vp);
    printf("      -> state=%s, update=%s\n",
           retro_actor_state_name(actor.state),
           retro_actor_update_name(result));
    ASSERT_EQ(ACTOR_UPDATE_NONE, result, "frame 4: should need NONE");
    retro_actor_commit(&actor);
    
    /* Frame 5: Scroll back, actor re-enters! */
    retro_viewport_set_position(&vp, 0, 0);
    printf("      Frame 5: Actor at (%d,%d), Viewport at (%d,%d)\n",
           actor.world_x, actor.world_y, vp.x, vp.y);
    printf("      Before update: state=%s, was_visible=%d\n",
           retro_actor_state_name(actor.state), actor.was_visible);
    result = retro_actor_update_visibility(&actor, &vp);
    printf("      -> state=%s, update=%s\n",
           retro_actor_state_name(actor.state),
           retro_actor_update_name(result));
    
    /* THIS IS THE BUG TEST - actor should need DRAW on re-entry */
    ASSERT_EQ(ACTOR_UPDATE_DRAW, result, "frame 5: should need DRAW on re-entry");
    ASSERT_EQ(ACTOR_ENTERING, actor.state, "frame 5: state should be ENTERING");
    
    printf("      ");
    PASS();
}

void test_actor_hidden_outside_viewport(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("actor starts outside viewport -> NONE");
    
    /* Viewport at 200, actor at 100 - actor is to the left */
    retro_viewport_init(&vp, 200, 0, 320, 200);
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    result = retro_actor_update_visibility(&actor, &vp);
    
    ASSERT_EQ(ACTOR_UPDATE_NONE, result, "should need NONE");
    ASSERT_EQ(ACTOR_HIDDEN, actor.state, "state should be HIDDEN");
    
    PASS();
}

/*============================================================================
 * CAMERA SCROLL DETECTION TESTS (retro_actor_update_visibility_ex)
 * 
 * These tests verify that the _ex variant correctly detects when an actor's
 * VRAM address changes due to camera scrolling, even when the actor itself
 * hasn't moved in world coordinates.
 *============================================================================*/

void test_actor_ex_camera_scroll_triggers_move(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("actor_ex: camera scroll changes VRAM -> MOVE");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    /* Frame 1: Actor enters viewport, gets drawn at VRAM addr 1000 */
    actor.vram_addr[0] = 1000;
    result = retro_actor_update_visibility_ex(&actor, &vp, 1000);
    ASSERT_EQ(ACTOR_UPDATE_DRAW, result, "frame 1: should need DRAW");
    retro_actor_commit_ex(&actor, &vp);  /* Save viewport position for scroll detection */
    
    /* Frame 2: Camera scrolls (viewport x changes), actor's screen position changes
     * Actor didn't move in world coords, but viewport moved so MOVE needed */
    retro_viewport_set_position(&vp, 4, 0);  /* Camera scrolled 4 pixels right */
    result = retro_actor_update_visibility_ex(&actor, &vp, 1004);
    ASSERT_EQ(ACTOR_UPDATE_MOVE, result, "frame 2: should need MOVE due to camera scroll");
    
    PASS();
}

void test_actor_ex_no_change_returns_none(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("actor_ex: no camera scroll, no actor move -> NONE");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    /* Frame 1: Actor enters viewport */
    actor.vram_addr[0] = 1000;
    result = retro_actor_update_visibility_ex(&actor, &vp, 1000);
    retro_actor_commit(&actor);
    
    /* Frame 2: Nothing changes */
    result = retro_actor_update_visibility_ex(&actor, &vp, 1000);
    ASSERT_EQ(ACTOR_UPDATE_NONE, result, "should need NONE when nothing changed");
    
    PASS();
}

void test_actor_ex_actor_move_still_detected(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("actor_ex: actor world move -> MOVE");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    
    /* Frame 1: Actor enters viewport */
    actor.vram_addr[0] = 1000;
    result = retro_actor_update_visibility_ex(&actor, &vp, 1000);
    retro_actor_commit(&actor);
    
    /* Frame 2: Actor moves in world coordinates */
    retro_actor_set_position(&actor, 108, 100);  /* Moved 8 pixels right */
    result = retro_actor_update_visibility_ex(&actor, &vp, 1002);  /* New VRAM addr */
    ASSERT_EQ(ACTOR_UPDATE_MOVE, result, "should need MOVE when actor moved");
    
    PASS();
}

void test_actor_ex_camera_scroll_away_triggers_restore(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("actor_ex: camera scrolls actor off-screen -> RESTORE");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 50, 100, 16, 16, 0);
    
    /* Frame 1: Actor visible */
    actor.vram_addr[0] = 500;
    result = retro_actor_update_visibility_ex(&actor, &vp, 500);
    retro_actor_commit(&actor);
    
    /* Frame 2: Camera scrolls right, actor now off-screen left */
    retro_viewport_set_position(&vp, 100, 0);  /* Actor at 50 is now screen_x = -50 */
    result = retro_actor_update_visibility_ex(&actor, &vp, 0);  /* Off-screen, VRAM irrelevant */
    ASSERT_EQ(ACTOR_UPDATE_RESTORE, result, "should need RESTORE when scrolled off-screen");
    
    PASS();
}

void test_actor_ex_camera_scroll_back_triggers_draw(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("actor_ex: camera scrolls actor back on-screen -> DRAW");
    
    printf("\n");
    
    /* Setup: actor visible at first */
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 50, 100, 16, 16, 0);
    
    /* Frame 1: Actor visible */
    actor.vram_addr[0] = 500;
    result = retro_actor_update_visibility_ex(&actor, &vp, 500);
    printf("      Frame 1: Actor at (%d,%d), VP at (%d,%d) -> %s\n",
           actor.world_x, actor.world_y, vp.x, vp.y,
           retro_actor_update_name(result));
    retro_actor_commit(&actor);
    
    /* Frame 2: Camera scrolls right, actor exits */
    retro_viewport_set_position(&vp, 100, 0);
    result = retro_actor_update_visibility_ex(&actor, &vp, 0);
    printf("      Frame 2: VP at (%d,%d) -> %s\n", vp.x, vp.y,
           retro_actor_update_name(result));
    ASSERT_EQ(ACTOR_UPDATE_RESTORE, result, "frame 2: should need RESTORE");
    retro_actor_commit(&actor);
    
    /* Frame 3: Camera scrolls back left, actor re-enters */
    retro_viewport_set_position(&vp, 0, 0);
    printf("      Frame 3: VP at (%d,%d), was_visible=%d\n", 
           vp.x, vp.y, actor.was_visible);
    result = retro_actor_update_visibility_ex(&actor, &vp, 500);
    printf("      -> %s\n", retro_actor_update_name(result));
    ASSERT_EQ(ACTOR_UPDATE_DRAW, result, "frame 3: should need DRAW on re-entry");
    
    printf("      ");
    PASS();
}

/*============================================================================
 * DETAILED CAMERA SCROLL SCENARIO TESTS
 * 
 * These tests exactly replicate what happens in test_tilemap.c demo:
 * - Actor at fixed world position (160, 100)
 * - Camera starts at (0, 0)
 * - Camera scrolls right until actor exits left
 * - Camera scrolls back left until actor re-enters
 *============================================================================*/

void test_demo_scenario_scroll_right_exit_left(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    int frame;
    
    TEST("DEMO: scroll right, actor exits left, scroll back");
    printf("\n");
    
    /* Setup exactly like the demo:
     * - Actor at world (160, 100) with 16x16 size
     * - Viewport 320x200
     * - Camera starts at (0, 0)
     */
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 160, 100, 16, 16, 0);
    
    /* Simulated VRAM addresses - not important for visibility logic, 
     * just need to be consistent */
    uint16_t vram_addr = 1000;
    
    /* Frame 1: Initial - actor should be visible (screen_x = 160) */
    printf("      Frame 1: VP(0,0), Actor world(160,100), screen_x=160\n");
    result = retro_actor_update_visibility_ex(&actor, &vp, vram_addr);
    printf("      -> %s (state=%s, was_visible=%d)\n",
           retro_actor_update_name(result),
           retro_actor_state_name(actor.state),
           actor.was_visible);
    ASSERT_EQ(ACTOR_UPDATE_DRAW, result, "frame 1: should DRAW");
    actor.vram_addr[0] = vram_addr;
    retro_actor_commit(&actor);
    printf("      After commit: was_visible=%d\n", actor.was_visible);
    ASSERT_EQ(1, actor.was_visible, "after frame 1 commit: was_visible should be 1");
    
    /* Frames 2-45: Scroll right 4px/frame until actor exits
     * Actor exits when screen_x + 16 <= 0
     * screen_x = 160 - scroll_x
     * Exit when: 160 - scroll_x + 16 <= 0 -> scroll_x >= 176
     */
    printf("      Scrolling right...\n");
    for (frame = 2; frame <= 50; frame++) {
        int scroll_x = (frame - 1) * 4;  /* 4, 8, 12, ... */
        int screen_x = 160 - scroll_x;
        
        retro_viewport_set_position(&vp, scroll_x, 0);
        vram_addr = 1000 + (scroll_x % 100);  /* Simulate changing VRAM */
        
        result = retro_actor_update_visibility_ex(&actor, &vp, vram_addr);
        
        /* Actor should exit around frame 45 (scroll_x = 176) */
        if (screen_x + 16 <= 0) {
            /* Off-screen */
            if (actor.was_visible) {
                printf("      Frame %d: VP(%d,0), screen_x=%d -> %s (EXITING)\n",
                       frame, scroll_x, screen_x, retro_actor_update_name(result));
                ASSERT_EQ(ACTOR_UPDATE_RESTORE, result, "should RESTORE when exiting");
            }
        } else {
            /* Still on-screen */
            if (result == ACTOR_UPDATE_MOVE) {
                actor.vram_addr[0] = vram_addr;
            }
        }
        
        retro_actor_commit(&actor);
        
        /* Stop once we've confirmed exit */
        if (!actor.was_visible && screen_x + 16 <= 0) {
            printf("      Frame %d: Actor fully exited at scroll_x=%d\n", frame, scroll_x);
            break;
        }
    }
    
    ASSERT_EQ(0, actor.was_visible, "actor should be off-screen now");
    printf("      Actor state after exit: was_visible=%d, state=%s\n",
           actor.was_visible, retro_actor_state_name(actor.state));
    
    /* Now scroll back left - actor should re-enter */
    printf("      Scrolling back left...\n");
    int current_scroll = vp.x;
    for (frame = 1; frame <= 50; frame++) {
        int scroll_x = current_scroll - (frame * 4);
        if (scroll_x < 0) scroll_x = 0;
        
        int screen_x = 160 - scroll_x;
        
        retro_viewport_set_position(&vp, scroll_x, 0);
        vram_addr = 1000 + (scroll_x % 100);
        
        result = retro_actor_update_visibility_ex(&actor, &vp, vram_addr);
        
        /* Actor should re-enter when screen_x > -16 */
        if (screen_x > -16 && !actor.was_visible) {
            printf("      Frame %d: VP(%d,0), screen_x=%d -> %s (RE-ENTERING)\n",
                   frame, scroll_x, screen_x, retro_actor_update_name(result));
            ASSERT_EQ(ACTOR_UPDATE_DRAW, result, "should DRAW when re-entering");
            actor.vram_addr[0] = vram_addr;
            retro_actor_commit(&actor);
            break;
        }
        
        retro_actor_commit(&actor);
    }
    
    ASSERT_EQ(1, actor.was_visible, "actor should be visible again after scrolling back");
    
    printf("      ");
    PASS();
}

void test_simple_scroll_right_then_back(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t result;
    
    TEST("SIMPLE: visible -> scroll right -> exit -> scroll back -> visible");
    printf("\n");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 160, 100, 16, 16, 0);
    
    /* Step 1: Actor enters viewport */
    printf("      Step 1: Actor visible at VP(0,0)\n");
    result = retro_actor_update_visibility_ex(&actor, &vp, 1000);
    printf("      -> %s, state=%s, was_visible=%d\n",
           retro_actor_update_name(result),
           retro_actor_state_name(actor.state),
           actor.was_visible);
    ASSERT_EQ(ACTOR_UPDATE_DRAW, result, "step 1: DRAW");
    actor.vram_addr[0] = 1000;
    retro_actor_commit(&actor);
    printf("      After commit: was_visible=%d\n\n", actor.was_visible);
    
    /* Step 2: Scroll to middle - actor still visible but VRAM changes */
    printf("      Step 2: Scroll to VP(100,0) - actor still visible\n");
    retro_viewport_set_position(&vp, 100, 0);
    result = retro_actor_update_visibility_ex(&actor, &vp, 1100);
    printf("      -> %s, state=%s, was_visible=%d\n",
           retro_actor_update_name(result),
           retro_actor_state_name(actor.state),
           actor.was_visible);
    ASSERT_EQ(ACTOR_UPDATE_MOVE, result, "step 2: MOVE (VRAM changed)");
    actor.vram_addr[0] = 1100;
    retro_actor_commit(&actor);
    printf("      After commit: was_visible=%d\n\n", actor.was_visible);
    
    /* Step 3: Scroll far right - actor exits */
    printf("      Step 3: Scroll to VP(200,0) - actor exits (screen_x = -40)\n");
    retro_viewport_set_position(&vp, 200, 0);
    result = retro_actor_update_visibility_ex(&actor, &vp, 0);
    printf("      -> %s, state=%s, was_visible=%d\n",
           retro_actor_update_name(result),
           retro_actor_state_name(actor.state),
           actor.was_visible);
    ASSERT_EQ(ACTOR_UPDATE_RESTORE, result, "step 3: RESTORE");
    retro_actor_commit(&actor);
    printf("      After commit: was_visible=%d\n\n", actor.was_visible);
    ASSERT_EQ(0, actor.was_visible, "step 3: was_visible should be 0");
    
    /* Step 4: Stay off-screen */
    printf("      Step 4: Stay at VP(200,0) - actor still off-screen\n");
    result = retro_actor_update_visibility_ex(&actor, &vp, 0);
    printf("      -> %s, state=%s, was_visible=%d\n",
           retro_actor_update_name(result),
           retro_actor_state_name(actor.state),
           actor.was_visible);
    ASSERT_EQ(ACTOR_UPDATE_NONE, result, "step 4: NONE");
    retro_actor_commit(&actor);
    printf("      After commit: was_visible=%d\n\n", actor.was_visible);
    
    /* Step 5: Scroll back - actor re-enters */
    printf("      Step 5: Scroll back to VP(0,0) - actor should re-enter\n");
    printf("      Before: state=%s, was_visible=%d\n",
           retro_actor_state_name(actor.state), actor.was_visible);
    retro_viewport_set_position(&vp, 0, 0);
    result = retro_actor_update_visibility_ex(&actor, &vp, 1000);
    printf("      -> %s, state=%s, was_visible=%d\n",
           retro_actor_update_name(result),
           retro_actor_state_name(actor.state),
           actor.was_visible);
    ASSERT_EQ(ACTOR_UPDATE_DRAW, result, "step 5: DRAW on re-entry");
    actor.vram_addr[0] = 1000;
    retro_actor_commit(&actor);
    printf("      After commit: was_visible=%d\n", actor.was_visible);
    ASSERT_EQ(1, actor.was_visible, "step 5: was_visible should be 1");
    
    printf("      ");
    PASS();
}

/*
 * Test that simulates exactly what the demo's rendering logic does:
 * - Check was_visible + update_action for RESTORE
 * - Check update_action for DRAW/MOVE
 */
void test_demo_rendering_logic(void)
{
    retro_actor_t actor;
    retro_viewport_t vp;
    retro_actor_update_t update_action;
    int should_restore, should_draw;
    
    TEST("DEMO RENDERING: exact rendering decision logic");
    printf("\n");
    
    retro_viewport_init(&vp, 0, 0, 320, 200);
    retro_actor_init(&actor, 160, 100, 16, 16, 0);
    
    /* Step 1: Initial draw */
    printf("      Step 1: Initial\n");
    update_action = retro_actor_update_visibility_ex(&actor, &vp, 1000);
    should_restore = (actor.was_visible && 
                     (update_action == ACTOR_UPDATE_MOVE || update_action == ACTOR_UPDATE_RESTORE));
    should_draw = (update_action == ACTOR_UPDATE_DRAW || update_action == ACTOR_UPDATE_MOVE);
    printf("      update=%s, was_visible=%d -> restore=%d, draw=%d\n",
           retro_actor_update_name(update_action), actor.was_visible,
           should_restore, should_draw);
    ASSERT_EQ(0, should_restore, "step 1: should NOT restore");
    ASSERT_EQ(1, should_draw, "step 1: should draw");
    actor.vram_addr[0] = 1000;
    retro_actor_commit(&actor);
    
    /* Step 2: Camera scroll (actor still visible) */
    printf("      Step 2: Camera scroll (visible)\n");
    retro_viewport_set_position(&vp, 50, 0);
    update_action = retro_actor_update_visibility_ex(&actor, &vp, 1050);
    should_restore = (actor.was_visible && 
                     (update_action == ACTOR_UPDATE_MOVE || update_action == ACTOR_UPDATE_RESTORE));
    should_draw = (update_action == ACTOR_UPDATE_DRAW || update_action == ACTOR_UPDATE_MOVE);
    printf("      update=%s, was_visible=%d -> restore=%d, draw=%d\n",
           retro_actor_update_name(update_action), actor.was_visible,
           should_restore, should_draw);
    ASSERT_EQ(1, should_restore, "step 2: should restore");
    ASSERT_EQ(1, should_draw, "step 2: should draw");
    actor.vram_addr[0] = 1050;
    retro_actor_commit(&actor);
    
    /* Step 3: Actor exits */
    printf("      Step 3: Actor exits\n");
    retro_viewport_set_position(&vp, 200, 0);
    update_action = retro_actor_update_visibility_ex(&actor, &vp, 0);
    should_restore = (actor.was_visible && 
                     (update_action == ACTOR_UPDATE_MOVE || update_action == ACTOR_UPDATE_RESTORE));
    should_draw = (update_action == ACTOR_UPDATE_DRAW || update_action == ACTOR_UPDATE_MOVE);
    printf("      update=%s, was_visible=%d -> restore=%d, draw=%d\n",
           retro_actor_update_name(update_action), actor.was_visible,
           should_restore, should_draw);
    ASSERT_EQ(1, should_restore, "step 3: should restore (cleanup)");
    ASSERT_EQ(0, should_draw, "step 3: should NOT draw");
    retro_actor_commit(&actor);
    
    /* Step 4: Actor stays off-screen */
    printf("      Step 4: Stays off-screen\n");
    update_action = retro_actor_update_visibility_ex(&actor, &vp, 0);
    should_restore = (actor.was_visible && 
                     (update_action == ACTOR_UPDATE_MOVE || update_action == ACTOR_UPDATE_RESTORE));
    should_draw = (update_action == ACTOR_UPDATE_DRAW || update_action == ACTOR_UPDATE_MOVE);
    printf("      update=%s, was_visible=%d -> restore=%d, draw=%d\n",
           retro_actor_update_name(update_action), actor.was_visible,
           should_restore, should_draw);
    ASSERT_EQ(0, should_restore, "step 4: should NOT restore");
    ASSERT_EQ(0, should_draw, "step 4: should NOT draw");
    retro_actor_commit(&actor);
    
    /* Step 5: Actor re-enters */
    printf("      Step 5: Actor re-enters\n");
    retro_viewport_set_position(&vp, 0, 0);
    update_action = retro_actor_update_visibility_ex(&actor, &vp, 1000);
    should_restore = (actor.was_visible && 
                     (update_action == ACTOR_UPDATE_MOVE || update_action == ACTOR_UPDATE_RESTORE));
    should_draw = (update_action == ACTOR_UPDATE_DRAW || update_action == ACTOR_UPDATE_MOVE);
    printf("      update=%s, was_visible=%d -> restore=%d, draw=%d\n",
           retro_actor_update_name(update_action), actor.was_visible,
           should_restore, should_draw);
    ASSERT_EQ(0, should_restore, "step 5: should NOT restore (wasn't visible)");
    ASSERT_EQ(1, should_draw, "step 5: should draw (re-entering)");
    actor.vram_addr[0] = 1000;
    retro_actor_commit(&actor);
    
    printf("      ");
    PASS();
}

/*============================================================================
 * MOVEMENT DIRECTION TESTS
 *============================================================================*/

void test_move_dir_x_left(void)
{
    retro_actor_t actor;
    
    TEST("move_dir_x returns -1 when moved left");
    
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    retro_actor_commit(&actor);  /* Set prev position */
    
    actor.world_x = 95;  /* Moved left */
    
    ASSERT_EQ(-1, retro_actor_get_move_dir_x(&actor), "should be -1 (left)");
    
    PASS();
}

void test_move_dir_x_right(void)
{
    retro_actor_t actor;
    
    TEST("move_dir_x returns +1 when moved right");
    
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    retro_actor_commit(&actor);
    
    actor.world_x = 105;  /* Moved right */
    
    ASSERT_EQ(1, retro_actor_get_move_dir_x(&actor), "should be +1 (right)");
    
    PASS();
}

void test_move_dir_x_none(void)
{
    retro_actor_t actor;
    
    TEST("move_dir_x returns 0 when no horizontal movement");
    
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    retro_actor_commit(&actor);
    
    actor.world_y = 105;  /* Moved vertically only */
    
    ASSERT_EQ(0, retro_actor_get_move_dir_x(&actor), "should be 0 (no h-movement)");
    
    PASS();
}

void test_move_dir_y_up(void)
{
    retro_actor_t actor;
    
    TEST("move_dir_y returns -1 when moved up");
    
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    retro_actor_commit(&actor);
    
    actor.world_y = 95;  /* Moved up */
    
    ASSERT_EQ(-1, retro_actor_get_move_dir_y(&actor), "should be -1 (up)");
    
    PASS();
}

void test_move_dir_y_down(void)
{
    retro_actor_t actor;
    
    TEST("move_dir_y returns +1 when moved down");
    
    retro_actor_init(&actor, 100, 100, 16, 16, 0);
    retro_actor_commit(&actor);
    
    actor.world_y = 105;  /* Moved down */
    
    ASSERT_EQ(1, retro_actor_get_move_dir_y(&actor), "should be +1 (down)");
    
    PASS();
}

void test_move_clamped_clamps_left(void)
{
    retro_actor_t actor;
    
    TEST("move_clamped clamps at left boundary");
    
    /* Start AT the boundary - cannot move left at all */
    retro_actor_init(&actor, 0, 100, 16, 16, 0);
    retro_actor_commit(&actor);
    
    retro_actor_move_clamped(&actor, -10, 0, 0, 0, 320, 200);
    
    ASSERT_EQ(0, actor.world_x, "should stay at 0");
    ASSERT_EQ(0, retro_actor_get_move_dir_x(&actor), "dir should be 0 (blocked at boundary)");
    
    PASS();
}

void test_move_clamped_clamps_right(void)
{
    retro_actor_t actor;
    
    TEST("move_clamped clamps at right boundary");
    
    retro_actor_init(&actor, 300, 100, 16, 16, 0);
    retro_actor_commit(&actor);
    
    retro_actor_move_clamped(&actor, 20, 0, 0, 0, 320, 200);  /* max_x=320, sprite width=16 */
    
    ASSERT_EQ(304, actor.world_x, "should be clamped to 320-16=304");
    
    PASS();
}

void test_move_clamped_reports_actual_movement(void)
{
    retro_actor_t actor;
    
    TEST("move_clamped: dir reflects actual movement after clamp");
    
    /* Start at left edge */
    retro_actor_init(&actor, 0, 100, 16, 16, 0);
    retro_actor_commit(&actor);
    
    /* Try to move left - should be blocked */
    retro_actor_move_clamped(&actor, -5, 0, 0, 0, 320, 200);
    ASSERT_EQ(0, actor.world_x, "should stay at 0");
    ASSERT_EQ(0, retro_actor_get_move_dir_x(&actor), "dir should be 0 (blocked)");
    
    /* Now move right - should work */
    retro_actor_commit(&actor);
    retro_actor_move_clamped(&actor, 5, 0, 0, 0, 320, 200);
    ASSERT_EQ(5, actor.world_x, "should move to 5");
    ASSERT_EQ(1, retro_actor_get_move_dir_x(&actor), "dir should be +1 (moved right)");
    
    PASS();
}

void test_move_clamped_partial_movement(void)
{
    retro_actor_t actor;
    
    TEST("move_clamped: partial movement near boundary");
    
    /* Start 3 pixels from right edge */
    retro_actor_init(&actor, 301, 100, 16, 16, 0);  /* max would be 304 */
    retro_actor_commit(&actor);
    
    /* Try to move 10 right - should only move 3 */
    retro_actor_move_clamped(&actor, 10, 0, 0, 0, 320, 200);
    ASSERT_EQ(304, actor.world_x, "should be clamped to 304");
    ASSERT_EQ(1, retro_actor_get_move_dir_x(&actor), "dir should be +1 (did move some)");
    
    PASS();
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    printf("\n=== Actor Visibility Unit Tests ===\n\n");
    
    printf("Viewport tests:\n");
    test_viewport_init();
    test_viewport_intersects_fully_inside();
    test_viewport_intersects_partial_left();
    test_viewport_intersects_completely_left();
    test_viewport_intersects_completely_right();
    test_viewport_intersects_touching_right_edge();
    test_viewport_intersects_one_pixel_in();
    
    printf("\nActor visibility tests:\n");
    test_actor_starts_hidden();
    test_actor_enters_viewport();
    test_actor_after_commit_becomes_visible();
    test_actor_visible_no_move();
    test_actor_visible_moved();
    test_actor_exits_viewport();
    test_actor_after_exit_becomes_hidden();
    test_actor_hidden_outside_viewport();
    
    printf("\nCamera scroll detection tests (retro_actor_update_visibility_ex):\n");
    test_actor_ex_camera_scroll_triggers_move();
    test_actor_ex_no_change_returns_none();
    test_actor_ex_actor_move_still_detected();
    test_actor_ex_camera_scroll_away_triggers_restore();
    test_actor_ex_camera_scroll_back_triggers_draw();
    
    printf("\nDetailed demo scenario tests:\n");
    test_simple_scroll_right_then_back();
    test_demo_rendering_logic();
    test_demo_scenario_scroll_right_exit_left();
    
    printf("\nBug reproduction test:\n");
    test_actor_reentry_after_scroll_away_and_back();
    
    printf("\nMovement direction tests:\n");
    test_move_dir_x_left();
    test_move_dir_x_right();
    test_move_dir_x_none();
    test_move_dir_y_up();
    test_move_dir_y_down();
    test_move_clamped_clamps_left();
    test_move_clamped_clamps_right();
    test_move_clamped_reports_actual_movement();
    test_move_clamped_partial_movement();
    
    printf("\n=== Results: %d/%d tests passed ===\n\n", tests_passed, tests_run);
    
    return (tests_passed == tests_run) ? 0 : 1;
}
