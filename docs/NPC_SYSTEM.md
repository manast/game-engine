# NPC System

The NPC system is an allocation-free coordinator for RPG behavior and
interaction. It decides what an NPC wants to do, resolves movement through a
game callback, and emits semantic events. It deliberately does not own sprite
rendering, collision data, dialogue text, inventories, prices, quests, damage,
projectiles, or saved-game state.

> **API:** `engine/include/retro/npc.h`
> **Implementation:** `engine/src/entity/npc.c`
> **Reference:** `demos/modex_demo/src/topdown_depth.c`

## Composition Model

An RPG character is assembled from focused systems rather than represented by
one large structure:

| Concern | Owner |
|---------|-------|
| Position intent, disposition, services, behavior | `retro_npc_t` |
| Sprite, animation, visibility, page state | `retro_actor_t` or the owning renderer |
| Health, damage, death, invincibility | `retro_entity_t` |
| AABB, tile blocking, movement response | `retro_collision_box_t` and `retro_collision_t` |
| Fixed timed route | `retro_path_t` attached to the NPC |
| Ranged attack instances | `retro_projectile_pool_t` |
| Room and quest persistence | `retro_world_t` flags or game save data |
| Dialogue, items, money, shops, quest scripts | Game-owned tables and event handlers |

This boundary lets a villager use only NPC and rendering state, while a guard
can add an entity, collision box, and projectile ownership without increasing
the cost of every peaceful character.

## Fixed-Memory Model

`retro_npc_manager_t` contains `RETRO_NPC_MAX` runtime slots, currently 16.
Definitions and path keyframes are immutable caller-owned arrays that must
remain valid while their NPCs are active. No NPC operation allocates memory.

A definition provides defaults shared by every spawned instance:

- Type ID and `user_data` payload.
- Initial behavior and disposition.
- Movement speed and wander radius.
- Offered services and primary interaction.
- Interaction, awareness, melee, and ranged distances.
- Combat action cooldown.

Runtime state holds the current position, home position, behavior override,
disposition override, enabled services, facing, timers, deterministic wander
state, and an optional `retro_path_t`.

Room-based games normally reset the manager when unloading a room, then spawn
that room's active NPCs. Persistent facts such as whether a merchant was
robbed, an errand was completed, or a guard was defeated belong in world flags
or save data and are consulted while respawning the room.

## Behaviors

| Behavior | Result |
|----------|--------|
| `RETRO_NPC_BEHAVIOR_IDLE` | Stays in place but can interact or attack in range |
| `RETRO_NPC_BEHAVIOR_PATH` | Advances an attached timed keyframe path |
| `RETRO_NPC_BEHAVIOR_WANDER` | Chooses deterministic cardinal movement and returns toward its home radius |
| `RETRO_NPC_BEHAVIOR_FOLLOW` | Approaches the active target, stopping at interaction range |
| `RETRO_NPC_BEHAVIOR_FLEE` | Moves away while the target is inside awareness range |
| `RETRO_NPC_BEHAVIOR_GUARD` | Chases inside awareness range and otherwise returns home |
| `RETRO_NPC_BEHAVIOR_CUSTOM` | Delegates intent generation to the game's think callback |

Built-in movement uses inexpensive Chebyshev distance and integer axis steps.
The manager passes every requested delta through the movement callback. The
callback receives direct-movement results as defaults and may replace them
with collision-resolved coordinates. Facing and `RETRO_NPC_STATE_MOVING` are
derived from the actual returned position, not the original intent.

```c
static void move_npc(retro_npc_t *npc,
                     int16_t dx, int16_t dy,
                     int16_t *result_x, int16_t *result_y,
                     void *user_data)
{
    game_room_t *room = (game_room_t *)user_data;

    (void)dx;
    (void)dy;
    *result_x = clamp_x(*result_x, room);
    *result_y = clamp_y(*result_y, room);
    resolve_npc_tiles(npc, result_x, result_y, room);
}
```

The callback is the integration point for `retro_collision_move()`, room
footprints, doors, dynamic blockers, or game-specific steering. If movement is
blocked, return the NPC's current coordinate on that axis.

### Paths and Errands

Attach two through 16 absolute world-space keyframes to a path NPC:

```c
static const retro_path_keyframe_t delivery_route[] = {
    { 64, 96, 0 },
    { 160, 96, 60 },
    { 192, 144, 100 }
};

retro_npc_set_path(courier, delivery_route, 3, RETRO_PATH_ONCE);
```

A one-shot route emits `RETRO_NPC_EVENT_ARRIVED` once. The game can use that
event to advance an errand, transfer an item, set a world flag, switch the NPC
to idle, or attach the next route. Loop and ping-pong modes are suitable for
fixed patrols.

`retro_path_t` is time-based interpolation, not pathfinding. Its clock keeps
advancing even if collision blocks the requested position. Use a custom think
callback for obstacle-aware steering, or add a separate navigation provider
that computes waypoints before attaching a path. Do not present the current
path API as A* navigation.

## Services and Interaction

Service flags describe what game logic may request from an NPC:

| Service | Typical game response |
|---------|-----------------------|
| `RETRO_NPC_SERVICE_TALK` | Open a dialogue node |
| `RETRO_NPC_SERVICE_TRADE` | Open a shop or barter screen |
| `RETRO_NPC_SERVICE_GIVE` | Grant or accept an item |
| `RETRO_NPC_SERVICE_STEAL` | Run a theft attempt and consequences |
| `RETRO_NPC_SERVICE_HINT` | Select context-sensitive hint text |
| `RETRO_NPC_SERVICE_QUEST` | Offer, update, or complete a quest |
| `RETRO_NPC_SERVICE_MELEE` | Apply a close attack in the event handler |
| `RETRO_NPC_SERVICE_RANGED` | Fire through a projectile or weapon system |

`retro_npc_manager_interact()` finds the nearest active social NPC within that
definition's interaction range. It emits `RETRO_NPC_EVENT_INTERACT` with all
currently enabled services and, when still enabled, the definition's primary
service. Positions are interaction anchors chosen by the game, normally the
characters' feet or centers.

`retro_npc_manager_find_interaction()` performs the same nearest, in-range
selection without emitting an event. Use it for hover state, prompts, or other
per-frame UI. The depth demo uses it to retain a gold question mark above the
exact NPC that Space would select. The marker has independent RAM backgrounds
for both pages, is restored before edge streaming, and disappears during
speech. Querying it never increments interaction counts or starts a service.

For a dialogue menu or command wheel, call `retro_npc_request_service()` after
the player chooses an offered service. It validates that exactly one requested
flag is enabled, then emits `RETRO_NPC_EVENT_SERVICE`. Runtime service changes
support sold-out shops, completed quests, silenced hints, or temporary
hostility without modifying immutable definitions.

The service flags are capabilities, not implementations. The NPC core has no
item database, wallet, dialogue runner, or quest journal, so it cannot create,
duplicate, or lose game-owned objects.

### World-Space Conversations

The top-down depth demo renders short exchanges over the speaking characters,
Monkey Island-style, rather than flattening dialogue into the fixed HUD. The
game event handler owns the text and chooses a palette index for each speaker:
the player uses index 25, while every NPC type has its own color. Social
services first show a player prompt, then activate the queued NPC reply.
Combat, arrival, and custom events may show an NPC line directly.

The demo wraps the complete source string into any number of pages. Each page
contains at most two 20-character lines using the original BIOS 8x8 glyph
shapes. Space advances to the next page, then to a queued speaker, and finally
closes the exchange. `retro_key_pressed(KEY_SPACE)` requires a fresh press, so
the press that opens a conversation cannot also skip its first page.

The lines use an 11-pixel pitch, leaving 3 blank pixels of leading between
glyph cells. A one-line box is 20 pixels tall; a two-line box is 31 pixels tall.
Both retain 12 horizontal and 6 vertical pixels of padding and rounded corners.
The box is centered above its speaker, clamped to the playfield, and moved below
the speaker when there is not enough space above.

Starting, changing, or closing a line increments a speech revision. Gameplay
simulation freezes while a conversation is active: player input, actors, NPC
behavior, camera movement, room transitions, and world updates do not advance.
Only Space-to-advance and page synchronization continue. This gives speech a
small event-driven page-flip lifecycle:

1. Restore the old speech rectangle on the hidden page from that page's
    plane-major RAM background.
2. Save one contiguous aligned rectangle for the new box.
3. Fill the rectangle black with all four VGA planes enabled.
4. Restore selected pixels from the saved background to form page-correct
    rounded corners.
5. Draw the prepared BIOS glyph chunks after the depth-sorted actors, then mark
    that page with the current speech revision.

Each page owns an independent retained background because the two completed
pages may contain different pixels. Once both pages carry the current revision,
the loop only waits for vertical retrace until the player presses Space. It does
not redraw the room or speech every frame, however long the player reads.

Glyph preparation happens once per revision. Pairs of BIOS characters are
packed into 16x8 plane-major RAM chunks with the speaker's full 8-bit palette
index, then the existing opaque assembly batch draws them with four Map Mask
selections total. The text intentionally does not use VGA Write Mode 3:
Set/Reset supplies only four color bits and would lose the per-speaker 8-bit
colors.

This is renderer-owned policy. `retro_npc_t` still stores no text, font,
speaker color, page cursor, queued response, or page background.

### Compact HUD Font

The same demo keeps the fixed HUD deliberately denser than dialogue. Its custom
3x5 uppercase font stores each glyph as 15 bits in a `uint16_t`; lowercase input
folds to uppercase. A character cell is four pixels wide: three visible pixels
plus one spacing pixel, so every row occupies exactly one Mode X byte column.

The renderer groups row addresses by the seven possible nonzero three-bit
patterns. It selects each corresponding VGA plane mask once and writes the
color to every address in that group. This keeps the hand-tuned glyphs crisp at
their native size without scaling a BIOS font or switching planes per pixel.

## Events

The manager invokes one event callback for semantic actions:

| Event | Meaning |
|-------|---------|
| `RETRO_NPC_EVENT_INTERACT` | Player selected the nearest social NPC |
| `RETRO_NPC_EVENT_SERVICE` | Game requested one advertised service |
| `RETRO_NPC_EVENT_ARRIVED` | One-shot path completed |
| `RETRO_NPC_EVENT_MELEE` | Hostile NPC chose a close attack |
| `RETRO_NPC_EVENT_RANGED` | Hostile NPC chose a ranged attack |
| `RETRO_NPC_EVENT_CUSTOM` | Custom think callback requested a game action |

The event contains the NPC pointer, target snapshot, all enabled services, the
selected service, and a 16-bit payload. It is temporary stack data and must not
be retained after the callback. Store an NPC type, slot, or game-owned identity
when a later UI or script needs to refer back to the character.

```c
static void handle_npc_event(const retro_npc_event_t *event,
                             void *user_data)
{
    game_state_t *game = (game_state_t *)user_data;

    switch (event->type) {
    case RETRO_NPC_EVENT_INTERACT:
    case RETRO_NPC_EVENT_SERVICE:
        game_open_npc_service(game, event->npc,
                              event->service, event->services);
        break;
    case RETRO_NPC_EVENT_ARRIVED:
        retro_world_set_flag(&game->world, event->payload, 1);
        retro_npc_set_behavior(event->npc, RETRO_NPC_BEHAVIOR_IDLE);
        break;
    case RETRO_NPC_EVENT_MELEE:
        game_apply_npc_weapon(game, event->npc, event->target.user_data);
        break;
    case RETRO_NPC_EVENT_RANGED:
        game_fire_npc_projectile(game, event->npc, &event->target);
        break;
    default:
        break;
    }
}
```

Callbacks run synchronously during update or interaction. An event handler may
change behavior, disposition, services, or despawn the NPC. Keep callbacks
bounded; defer modal UI loops, disk access, and expensive script work to the
game's outer state machine.

## Combat

An NPC with hostile disposition automatically checks its active target. When
the action timer is zero, melee takes priority inside `melee_range`; otherwise
ranged is selected inside `ranged_range`. An emitted attack reloads the
definition's cooldown. The event handler decides weapon damage, hit geometry,
animation, sound, ammunition, projectile type, factions, and friendly fire.

This makes combat composition explicit:

- Add `retro_entity_t` only when the NPC can take damage or die.
- Add a collision box for body, weapon, or projectile contacts.
- On melee events, perform the desired overlap, arc, or facing test.
- On ranged events, call `retro_projectile_fire_ex()` and encode owner/damage
  in projectile `user_data` or a game-owned side table.
- Change disposition and enabled services when dialogue or theft makes an NPC
  hostile.

## Initialization and Update

Definitions use positional initializers to remain compatible with the DOS
compiler. This example creates a guide and a roaming trader:

```c
static const retro_npc_definition_t npc_definitions[] = {
    { 1, RETRO_NPC_BEHAVIOR_PATH, RETRO_NPC_FRIENDLY, 1,
      RETRO_NPC_SERVICE_TALK | RETRO_NPC_SERVICE_HINT,
      RETRO_NPC_SERVICE_HINT, 40, 0, 0, 0, 0, 0, 10 },
    { 2, RETRO_NPC_BEHAVIOR_WANDER, RETRO_NPC_FRIENDLY, 1,
      RETRO_NPC_SERVICE_TALK | RETRO_NPC_SERVICE_TRADE,
      RETRO_NPC_SERVICE_TALK, 40, 0, 0, 0, 0, 24, 20 }
};

retro_npc_manager_init(&npc_manager, npc_definitions, 2);
retro_npc_manager_set_callbacks(&npc_manager,
                                move_npc, handle_npc_event,
                                custom_npc_think, &game);

guide = retro_npc_spawn(&npc_manager, 1, 104, 112);
retro_npc_set_path(guide, guide_route, 2, RETRO_PATH_PINGPONG);
trader = retro_npc_spawn(&npc_manager, 2, 208, 64);
```

Update brains before camera calculation and rendering, then mirror each
resolved NPC position into the owning actor or depth character:

```c
target.x = player_feet_x;
target.y = player_feet_y;
target.user_data = PLAYER_ID;
target.active = retro_entity_is_alive(&player_entity);

retro_npc_manager_update(&npc_manager, &target);

for (index = 0; index < room_npc_count; index++) {
    retro_actor_set_position(&actors[index],
                             brains[index]->x,
                             brains[index]->y);
}
```

The top-down depth demo follows this order and reuses two rendered character
slots per room as a four-room feature tour:

| Room | NPC features |
|------|--------------|
| Garden | Ping-pong guide with talk/hint services; wandering merchant with talk/trade/give services |
| Stone Hall | Following companion with talk/give/quest services; fleeing pickpocket with talk/steal services |
| Narrow Tower | Guard behavior with melee events; stationary archer with ranged events |
| Long Gallery | One-shot courier errand with an arrival event; custom-logic Oracle with talk/hint and custom events |

Repeated Space interactions cycle through an NPC's enabled social services.
The demo event handler owns the visible consequences: colored world-space
speech, gold spent or stolen, health restored or damaged, one-shot service
disabling, and errand state. The NPC core still owns none of those policies,
and the renderer still owns the three depth-sorted character parts.

## Validation

Run the focused host tests and DOS build from the repository root:

```bash
./test.sh npc
./build.sh engine
./build.sh rpg
```

`rpgdepth.exe -auto` exercises the public interaction and service APIs during
the deterministic four-room route. It requires 14 interactions and 14 service
events, all 11 semantic event categories (`events=07FF`), all seven behavior
modes (`behavior=7F`), melee and ranged attacks, one courier arrival, and custom
logic events. It also requires rendered player and NPC speech frames and a
multi-piece wrapped line. The `speech=player/npc/pieces/continuations` field
reports those counters and proves that at least one source string advanced to a
second page. `marker=frames` proves that the retained interaction marker was
submitted on both page-flipped room orientations without emitting interaction
events.