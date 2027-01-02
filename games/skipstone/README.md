# Skipstone

A side-scrolling shooter for DOS and VGA. Skip shots across the water to
break armour, cross eight stages and bring the light back to the harbour.
The target is a 386DX-33 or better at 70 frames per second.

- Build with `bash build.sh skip`, then run `build/bin/skip.exe` under DOS.
  Allow 630 KiB of free conventional memory. The web player's DOSBox starts
  with 632 KiB free. The tightest stage leaves 6 KiB.
- Arrows steer, Z or Ctrl fires, X or Space changes weapons and **C**
  throws a bomb. The web player also has touch controls. Esc returns
  from play or a demo to the title. Press Esc at the title to quit.
- Fire to start a new game. The top scores take three initials and live in
  `SKIP.HI` in the working directory. Keys **2–8** at the title start a
  practice run with all four guns at rank one, outside the high score table.
  Press **V** at the title to practice the cathedral lift under the same rules.
- Press **D** at the title for the next pair of boss fights. Each runs for
  seven seconds with a hint. Fire during a demo starts a normal run.
  Leave the title idle for the flight lesson, demos and scores. The four
  boss reels alternate with the four older flight demos in groups of four.
- Music needs an AdLib or Sound Blaster. Effects need a Sound Blaster with
  `BLASTER` set. `SKIP /N` is silent.
- `SKIP /T [first [n]]` times `n` frames from a scene and writes `SKIP.LOG`.
  Scene 60000 is the title, 60001–60004 are the boss reels and 60005 is
  the ending. `/P` ticks the music from the main loop for profiling.

## Ships, bombs and continues

- Start with three ships. Earn a **1UP** at 2,500 points and every 5,000
  points after that. Clearing a stage carries your spares forward.
- **C** throws a spinning bomb. You are safe from launch until the last
  fireballs fade. A blue-white shockwave spreads out from the detonation.
  One pulse clears enemy bullets and destroys ordinary enemies on screen.
  Guarded enemies keep their protection. A vulnerable boss loses up to
  one tenth of its full health. You get two bombs to start and one more
  per new stage, up to three. The gold shells above the gun show your stock.
- **Speed** starts at one. Fly through the double chevron to gain a level.
  The number underneath shows the speed on offer. Each pickup adds 25–35%
  more travel. Level five covers the full horizontal range in 55 ticks.
  Chevrons appear in the opposite lane at 20 and 104 seconds of stage time
  if the pickup lane is clear.
- A fatal hit sets the engine on fire. The ship slows immediately and
  begins to shake after about a tenth of a second. At 0.6 seconds it
  starts to sink. A wingtip tears off. The nose lifts a fraction as
  the broken wing scrapes the deck, then the fuel catches.
  A spare keeps your speed, remaining bombs and unlocked
  weapons. You lose one pod and one rank of the equipped gun, down to rank I.
- You have **three continues** for the run. After the last ship crashes,
  release fire and press it again or press Enter within ten seconds. X ends
  the run. A continue puts you back at the hit position with your score,
  the current wave and the boss's remaining health intact. You get three
  ships, two bombs, speed one and just the rank I Skip Shot. You lose your
  other weapons, pods and shield.
- **Boss hits** produce a blue ring with a white centre, a glint on the
  last lit health segment and a metallic crack. A hit on the eel's
  armoured body makes a smaller spark and a lighter sound. Aim for its head.
- **Boss continues** give you three chances to rebuild. After 4, 10 and
  16 seconds of active combat, a gem appears ahead of the ship, a little
  toward the centre. Collect all three for Skip II, a pod and Skip III.
  If you miss a gem or lose a ship, the next drop offers the first missing
  upgrade. Once the boss falls, the normal stage rewards resume.

## Eight crossings

![The city, storm fleet, furnace and Moon Gate in play](crossings.png)

Defeat the midboss to open each second location. The route clock pauses
during the fight. Your weapons, score and remaining lives carry over.
The scenery fades into blue mist while the next area loads. The ship,
HUD and new location name stay on screen.
Use the scene numbers with `SKIP /T`. For example, `SKIP /T 104761 5350`
follows the descent, flooded gallery, ascent and first volleys of the Bell.

| Stage | First location | Scene | Second location | Scene |
| ---: | --- | ---: | --- | ---: |
| 1 | The Drowned City | 0 | The Sky Lock | 5500 |
| 2 | The Storm Fleet | 20000 | The Boneyard | 25400 |
| 3 | The Furnace | 40000 | Heart of Iron | 45500 |
| 4 | The Moon Gate | 80000 | Starfall | 85500 |
| 5 | The Drowned Bell | 100000 | The Sunken Nave | 104761 |
| 6 | The Honey War | 120000 | The Royal Cells | 125830 |
| 7 | Breakwater Express | 140000 | The Broken Viaduct | 146440 |
| 8 | The Last Light | 160000 | Black Noon | 166440 |

![The Drowned Bell, Harvester, Express No. 7 and Other Pilot in DOS](last-crossings.png)

[See the first four stages beyond their midbosses](passages.png).

### Building the ship

The Skip Shot starts with a tapered bolt every 16 frames and a ricochet
every fourth volley. Rank two adds a ricochet every other volley. From
rank three, every volley includes at least one ricochet.

Fan uses the same centre bolt and angled shots. At rank I it adds a
diagonal to every volley, alternating down and up. At rank II it fires
both diagonals together. Both weapons can bounce shots off open water.
Use Fan to cover several heights and Skip to aim banks under armour.

| Frames between volleys at 70 Hz | I | II | III | IV | V |
| --- | ---: | ---: | ---: | ---: | ---: |
| Skip Shot | 16 | 13 | 11 | 10 | 9 |
| Fan | 15 | 13 | 12 | 11 | 10 |
| Homing | 19 | 17 | 15 | 13 | 12 |

The Lance fires continuously while you hold the trigger.

Each weapon has **five ranks**. The meter beside its icon shows your current
rank. Catch its gem to equip or upgrade it. You keep all unlocked weapons
between stages. Watch the shots change with each upgrade. The centre
bolt grows from a short dart to a white-hot flare. The ricochets develop
forked tails and gold edges. The Lance starts as a teal beam, then
gains a second strand and finally a plasma coil. Homing missiles leave
smoke, amber sparks, blue diamonds, fire and finally white starbursts.

The first two crossings let you reach rank III. Rank IV opens in the
Furnace and rank V in the Drowned Bell. You still need to catch a gem
to earn each upgrade. Once a shot leaves the ship, switching weapons
has no effect on it.

<details>
<summary>What ranks IV and V do</summary>

![Five ranks of centre bolts, bank shots, Lance and Homing exhaust rendered by the DOS game](weapon-ranks.png)

| Weapon | Rank IV | Rank V |
| --- | --- | --- |
| Skip Shot | Double Skip adds a steeper ricochet every other volley. | Nova Skip sends both banks every volley. The centre bolt can punch through a kill and hit another enemy. |
| Fan | Five Way covers the centre lane and two pairs of angles. | Seven Way adds two steep outside shots for close encounters. |
| Lance | Twin Lance braids two strands through a wider target area. | Plasma widens the beam again and hits harder on every damage tick. |
| Homing | Split Lock turns faster and sends the upper missile after the highest target. | Swarm launches a third missile on alternate volleys. |

The ship can have eleven shots in flight, seven against a boss. The centre
bolt gets first priority, followed by the spread and then pod fire.

</details>

Each crossing has seven gem opportunities plus two speed passes. The first
enemy you destroy in each time window drops a gem. Stage time pauses
during boss fights. If you skip several windows, only the latest reward
is available.

**Pods** circle the ship, intercept enemy fire and shoot when there is
room in the volley. In the Drowned City the first window opens immediately.
Destroy an enemy before 30 seconds to get your first pod. Defeat the Crab
and collect the second as you enter the Sky Lock. Homing missiles become
available there at 90 seconds of stage time, about 17 seconds past the Crab.

Each midboss offers a pod if you have fewer than two. From Stage 2,
the midboss column shows the reward when both pods are intact. In the
Storm Fleet, the 30-second pod also becomes a weapon upgrade if you
already have two.

| Crossing | First drop (11 s unless shown) | 30 s | 45 s | 61 s | Midboss | 90 s | 118 s |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Drowned City | Pod on first kill | Skip Shot | Fan | Shield | Pod | Homing | Resupply |
| Storm Fleet | Lance | Pod | Homing | Shield | Lance | Fan | Resupply |
| Furnace | Homing | Lance | Homing | Shield | Upgrade | Homing | Resupply |
| Moon Gate | Fan | Homing | Skip Shot | Shield | Upgrade | Lance | Resupply |
| Drowned Bell | Skip Shot | Fan | Skip Shot | Shield | Upgrade | Lance | Resupply |
| Honey War | Lance | Homing | Lance | Shield | Skip Shot | Fan | Resupply |
| Breakwater Express | Skip Shot | Lance | Fan | Shield | Fan | Skip Shot | Resupply |
| Last Light | Homing | Skip Shot | Homing | Shield | Upgrade | Skip Shot | Resupply |

**Resupply** offers the first weapon you missed, in the order Fan, Lance,
Homing. Only weapons introduced by the current crossing are eligible.
If you have them all, it replaces a missing pod or upgrades the equipped
weapon.

**Upgrade** and duplicates at the current stage limit go to the first
unlocked weapon below the limit. If all unlocked guns are at the
limit, the duplicate pays 100 points.
Its burst clears enemy shots within 18 pixels of your ship on the pickup
frame and pays another 10 points per shot.

- The shield absorbs one hit. In Drowned City it lasts up to 21 seconds,
  enough to cover the Crab's opening volleys. From Storm Fleet onward it
  lasts up to 12 seconds. Each of the three marks shows a third of the
  time. The bow flickers for the last two seconds.
- From the Storm Fleet on, enemies aim at your position when they fire.
  Change lanes after the shot. Watch for glints on the lava before the
  Founder's hammer falls.
- Every boss changes its attack at half health. Let it finish appearing,
  then line up direct shots while it opens. Homing missiles do less damage
  against boss armour.
- Watch the moving parts. The Founder's raised hammer signals a vent
  strike. The Warden spreads its arms before firing. When the Bell's
  clapper glows and holds still, aim a ricochet at it.

### Reading enemy fire

Pink shots keep their launch angle. The other shapes tell you when to move.

| Crossing | Flight pattern | Boss surprises |
| --- | --- | --- |
| Drowned City | Mint fins weave around their launch line. Cyan skimmers bounce once. | The crab charges sideways. The angler dives and fires from below. |
| Storm Fleet | Electric bolts kick back. Gold harpoons drift for 14 frames before they dash. | The eel discharges from its tail. The galleon fires a rolling broadside. |
| Furnace | Saws accelerate. Pulsing stars can split into shards. | The ladle spills a curtain of fire. Vents erupt in sequence under the Founder's hammer. |
| Moon Gate | Petals fan out and then fly level. Crescents stop steering at close range. | The koi breaches in a fan of shots. The fox traps you between two wisps. |
| Drowned Bell | Paired sound waves alternate between fast and slow. | The Cantor shifts the safe lane. The Bell swings sideways and tolls twice. |
| Honey War | Amber pollen drifts before it falls. | The Harvester takes a running jump. Lure the Queen's sting into wax to cancel her swarm. |
| Breakwater Express | Red rockets pick up speed along their launch line. | The Coupler splits into two cars. Fly through the gap before they rejoin. No. 7 charges with its plough. |
| Last Light | Violet prisms freeze for 20 frames and resume along their original paths. | The Other Pilot switches between mirrored lanes. The Warden suspends a crown of prisms. |

All attacks share six enemy shot slots. Stars only fork with a spare slot
and more than 64 horizontal pixels of clearance. Pods still intercept shots.

## Stage 4 · The Moon Gate

Clear the furnace to reach the lake, or press **4** at the title screen for
practice. Practice starts with all four weapons at rank one and stays out
of the high score table.

![The armored koi and fox spirit in Skipstone](moon-gate.png)

Moths fly in ribbons, lanterns stop to aim, kingfishers dive across your
path and floating lotuses fire upwards. Watch for the carp to open its jaw.
The fox fires from its bells before its third eye sweeps the sky.

For a short run of each boss in DOSBox, try `SKIP /T 84749 650` and
`SKIP /T 89899 1050`. The time stops at 84750 and 89900 during the fights.

## Stages 5–8 · The way home

| Boss demo | What to watch |
| --- | --- |
| `SKIP /T 60001 980` | Slip between the Cantor's volleys. Hit the swinging clapper from below to cancel the next mortar. |
| `SKIP /T 60002 980` | Climb as the Harvester drops. Match the height of the wax seal until the Queen takes aim. Move away and let her sting crack it for a longer attack window. |
| `SKIP /T 60003 980` | Break three couplings for an early opening against the Coupler. Watch the pistons on No. 7 and move across the harpoons as they fire. |
| `SKIP /T 60004 980` | The Other Pilot mirrors your height before committing to a lane. Bank shots into the Warden's prism for extra damage and dodge the returning skimmer on the next cycle. |

[Original VGA studies and design notes](concepts/README.md)

## The Drowned Bell

Defeat the Cantor or press **V** at the title to enter the Sunken Nave.
On the lift, skip shots off the thin blue line between the brass coils.
The gallery and Bell chamber bring back the moving floor and river.

| Scene | Route | What to watch |
| ---: | --- | --- |
| 104761 | Descend 1,280 pixels | Fish rise through the rail between the organ pipes. |
| 106041 | Fly right for 17 seconds | Bank shots under the bats while fish leap across the flooded gallery. |
| 107231 | Climb 1,280 pixels | Look for the winged keys. Fish dive from above. |
| 108511 | Fly right for eight seconds | Clear the last shellfish and the pair of leaping fish. |
| 109070 | Bell warning on the next tick | Bounce a shot into the exposed clapper for extra damage. |

### Standalone camera study

Build this standalone camera study with `bash build.sh cavern`, then run
`build/bin/cavern.exe` in DOS. It uses the same ship and ring scroller as
Skipstone. The pilot follows an underground river down beneath a bronze bell
and climbs past the old aqueduct. Adjust the flight path with the arrows.
Esc exits. This short loop has no combat, collisions or sound.

Generating the scenery needs Python 3, NumPy and Pillow. Set `PYTHON` to
choose an interpreter. The build looks for `tools/venv/bin/python` first,
then `python3`. The [camera measurements](FLOPPY.md#vertical-travel-inside-a-cave)
cover both the cost of the taller playfield and the cost of panning.

## AdLib arrangements

Eight original RAD modules share nine OPL2 voices between melody, answers,
detuned doubles and percussion. Each stage has its own instruments.
Short notes and boss phrases change timbre at the attack. The opening
theme plays under the logo while the first stage loads.

In the cathedral, three bell strokes sound against a four-beat bar.
The Queen turns the sunflowers' flying figure into a march. Train wheels
and a whistle lead into the viaduct. The last stage brings back the first
shore's melody and saves its resolution for the victory flight.

Regenerate the RAD modules with
`python3 games/skipstone/sound/make_music.py games/skipstone`, then rebuild
the pack with `python3 games/skipstone/make_pack.py` and the game with
`bash build.sh skip`.

## Homecoming

Defeating the Warden starts a 14-second flight over the harbour at sunrise.
Press fire again after the first second, or Esc at any time, to go straight
to the score table or initials entry. Preview it with `SKIP /T 60005 980`.
[View the ending screen](homecoming.png).

## Where things are

| Path | What |
|------|------|
| `src/main.c` | Scroll, lake, floor, colors, clock and the main loop |
| `src/sky.asm`, `src/lake.asm` | Stream the sky from VGA and RAM and shade the lake reflection |
| `src/game.c` | Player, weapons, enemies, bosses and the order of the waves |
| `src/signatures.inc` | Boss moves, warnings and the two independent cars of the Coupler |
| `art/arsenal.py` | Five ranks of bolts, ricochets, lance segments and missile exhaust |
| `art/bomb.py`, `art/bomb_fx.py` | Spinning shell, stock icon, electrical discharge and a 32×21 shockwave segment |
| `art/wreck.py`, `art/wreck_fx.py` | Glide physics, seven damaged hull poses, breakaway wingtip, fire, smoke and impact |
| `src/late_waves.inc`, `src/late_actions.inc` | Waves, cues, attacks and rewards for stages 5–8 |
| `src/dive.inc`, `src/dive_load.inc` | Vertical lift, ricochet height and memory layout in the nave |
| `src/front.c` | Title, how to play, high scores, and the order of these screens |
| `src/label.c` | The opening screen, "1.44 Entertainment" |
| `src/stage.c` | Loads the shared data and the stages from the pack, see below |
| `src/sound.c` | Music and effects |
| `make_pack.py` | Builds `data/skip.pak`, `src/packed.h` and `src/sky.asm`. Run after the sound scripts. `make_art.py` runs it automatically. |
| `art/make_art.py` | Computes all pictures. Needs Python 3 with NumPy and Pillow: `python3 games/skipstone/art/make_art.py games/skipstone` |
| `art/ship.py`, `art/foes.py`, `art/ground.py`, `art/storm.py`, `art/furnace.py`, `art/bosses.py`, `art/sparks.py`, `art/letters.py` | The sprites, drawn at their final size with the tools in `art/pixels.py` |
| `art/reaches.py` | The second locations for stages 1–4 |
| `art/passages.py`, `art/dive.py`, `art/express.py` | Scenery, inks and the Bell chamber for stages 5–8 |
| `art/shaft.py`, `art/gallery.py`, `art/causeway.py` | Cathedral tile banks, flooded gallery and perspective floors |
| `art/newart.py`, `art/attract.py` | Late enemies, boss poses, hit masks and paired demo arenas |
| `art/rounds.py`, `art/ending.py` | Enemy ammunition, the harbour panorama and the final flyover sprites |
| `art/ramps.py`, `art/skylines.py` | Shared VGA inks and the sky details for stages 1–3 |
| `art/scenery4.py`, `art/shrine.py` | Moon Gate backgrounds, palettes, enemies and guardian poses |
| `sound/make_music.py`, `sound/instruments.py`, `sound/make_effects.py` | Compute the tunes and the effects |

Everything in `data/`, and `art.h`, `newart.h`, `packed.h`, `sky.asm`, `tune.h` and `effects.h`, is
generated by those scripts. No artwork or sound comes from elsewhere.

To rebuild the art and music from the repository root, install NumPy and
Pillow.

```sh
python3 games/skipstone/sound/make_music.py games/skipstone
python3 games/skipstone/sound/make_effects.py games/skipstone
python3 games/skipstone/art/make_art.py games/skipstone
python3 games/skipstone/make_pack.py --check
./build.sh skip
cp build/bin/skip.exe docs/public/play/skip.exe
```

## Checking combat on the host

Run the following from the repository root. The host test checks the weapon
locks, rank-specific shots, firing patterns, supplies, speed, bombs, extra
ships, crashes, continues and special boss targets. It exercises all eight
boss excerpts and plays from the first
crossing through the ending. The starter gun test uses an invulnerable
pilot against all sixteen bosses to measure damage output. A separate test
looks for safe stationary firing positions. Use a normal run to judge
survival difficulty.

```sh
bash test.sh skipstone
```

## How it fits in a frame

- The sky is a ring that the hardware scrolls. The first four stages
  mix three foreground variants per 128-pixel section. The later stages and
  second locations use continuous panoramas. The cathedral lift scrolls vertically
  with the CRTC. Each moving frame streams one new scanline of 8×8 tiles.
  The shaft scrolls behind the HUD. The two shafts share the same 200-row
  crypt artwork at opposite ends of the gallery. Counterweights pass at
  twice the speed of the walls.
- On horizontal runs the VGA latches copy one packed 4×18 strip per frame.
  The 52 rows the lake samples come from RAM one plane at a time. Four
  frames complete a four-pixel column ahead of the view.
  The [engine strip macros](../../tools/README.md#ring_stripspy) generate
  the uploader from the sky height and the rows the lake samples.
- In stages 5–8, limestone, honeycomb, railway tracks and an obsidian star
  chart use the same scanline scroller as the earlier stages. The near
  rows move faster than the horizon. Every row completes one texture repeat
  per 128 pixels of camera travel, including fractional steps in the demos.
- The ship rolls around its horizontal nose-to-tail axis through nine poses.
  The cannon and exhaust stay level. The reflection follows the roll.
- The art generator simulates the damaged ship at four steps per tick.
  Drag slows the ship during the engine fire. The DOS game scales the
  baked descent to the remaining height, last velocity and room on the
  right. The wing drops as the ship rolls, taking the canopy and the
  broken spar with it. The nose drops to 18 degrees, then rises by one
  pixel to 15 degrees below level for the six ticks of ground contact.
- The lake mirrors the sky. One column per frame is computed ahead of the view.
- In a crowded scene the waves on the lake slow down and changes of light wait. If that is
  not enough, the ship's mirror goes away for a moment.
- Sprites are compiled when they are loaded, and their pixels are not kept.
- A multipart boss marks the cells touched by its full silhouette once.
  Each layer uses `retro_ring_add_part` to skip the rectangle walk. Only
  cells hidden in every pose can skip background restoration.
- Seven bosses in stages 5–8 combine three attack poses with six motion
  frames. The generator checks all 18 combinations for overlapping
  pixels before it separates the stationary body and the two moving
  layers. The Other Pilot banks as a complete ship.

## How it fits on a diskette

One `SKIP.EXE` contains the game, shared art, eight stages, four demo reels
and the harbour ending. After building, run
`python3 games/skipstone/make_pack.py --budget build/bin/skip.exe` to verify
the embedded pack and reserve a cluster for scores.

- Each `demo.bin` supplies two views, each with a 384×104 sky and a 448×52
  reflection. The packer adds palettes, a shared floor, boss poses, shots,
  masks and music. The camera and perspective floor both move at one eighth
  of their campaign speeds during these fights.
  The two fights share one load. Esc or fire releases the borrowed stage
  memory and restores the city.
- `stage_load(n)` puts a stage in the place of the one before it: sky, ground,
  colors, lake tables, tune, and the enemies and bosses that it lists.
  `stage_enter()` then draws the new scenery. Reading from the disk never happens
  while something moves.
- `python3 tools/make_floppy.py build/skipstone.img build/bin/skip.exe` makes the image
  of the diskette and tells how much room is left. See [disk capacity, boot and loading music](FLOPPY.md).
- The largest stage uses 75,168 bytes of the 84,920-byte VGA strip budget.
  See the [strip timings and memory measurements](FLOPPY.md#why-the-sky-uses-418-strips).
