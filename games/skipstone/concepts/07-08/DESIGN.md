# The chase and the way home

Two proposed crossings for Skipstone. The pictures are native 320×200 VGA
concepts. The encounters, rewards and timings are playtest targets.

## 7 · Breakwater Express

![A red mammoth locomotive races under the aurora](express.png)

**Beat the train to the bridge.** A whistle cuts through the aurora. The
engine's headlamp opens into an eye. The snowplough splits into tusks.

**The Salt Line · 0–70 s.** Overtake three armoured cars. A red coupling
hangs below each one, just high enough to bank a shot underneath. Give
the first one a clear approach, then send two snow buntings across the
next firing line. On the last car, the undercarriage gun drops a skimmer
as the upper shutter opens. A straight shot at the shutter can still take
out the car. Let the third signal lamp go dark and the coupling disappears.

**Midboss · The Coupler.** Two linked snowploughs alternate low skimmers and
high harpoons. One chain goes slack before each shot. The other car opens
its boiler for direct hits. At half health the ploughs trade roles. The
last hit uncouples the rear cars. They disappear under the ice.

**The Broken Viaduct · 70–136 s.** The line gives out. A nearer rail races
by under the ship while lights on the distant trestle go out a span at a
time. Semaphore drones use a pair of amber lamps to show which lanes will
fire. Clear the flock to chase the drone, or save your height for a clean
pass between the two shots. A whistle clears the screen.

**Boss · No. 7.** An iron mammoth on driving wheels. Its trunk fires a
pair of harpoons. Two clicks of the piston rod mark the rhythm. Climb
or dive, then shoot the glowing firebox eye at (229,114) as the engine
vents. At half health a raised or lowered signal arm takes the second
shot. A red signal floats at the height you occupied when the whistle
blew. It fires last, closing the obvious place to hide. Every shot has a
visible cue players can read with the sound off.

**One more credit.** Bank all three couplings before their lamps expire
to derail the rear plough early. Three brass badges on the boiler count
the hits. Pay 1,500 points and let the boiler open on the first beat of
the midboss. Missing one still gives the full crossing and reward gem.

## 8 · The Last Light

![An eclipsed sun above an inverted city and a brass lighthouse warden](warden.png)

**Make the last shot of the game the first light of dawn.** The home
harbour hangs upside down over the water. Its beacon is dark. One
surviving light answers every move you make.

**The False Harbour · 0–70 s.** A tender records the ship's height. A
bright ring at its prow marks that row before the shot. Its twin marks
the opposite height. Climb high to separate the marks and dive through
the middle. If the rings overlap, the second tender holds its shot.
A lone buoy introduces a cyan skimmer and the splash where it turns.

**Midboss · The Other Pilot.** A dark ship banks in the opposite direction
using the same nine silhouettes. Its wake hardens into a line of pink
rounds where you were. Lure a volley high and cross into its path to fire.
At half health a wing lamp marks a second pass mirrored across row 91.
The whole range of the ship reflects exactly, from 28 to 154. Break the
mirror and the water shows the first streak of dawn.

**Black Noon · 70–136 s.** The inverted harbour fades to silhouettes around
an eclipse. Alternate the returning skimmer with pairs of tenders. Move
the skimmer ahead of the pair on the next pass. Let their lines cross in
front of the player so the order of the cues matters. The last buoy goes
dark, leaving only the lens of the lighthouse warden.

**Boss · The Warden.** The lens marks your height and fires. The first
banked hit on the open prism at (237,115) deals 18 bonus damage and
lights the lens cyan. On the next cycle the prism throws that echo back
as one bouncing skimmer. At half health an inverted ring from the duel
adds a delayed shot on the opposite row. Bait the first ring high, duck
under, then climb past the bounce. The last hit breaks the eclipse. The
keeper's light warms to gold. Cut to the existing harbour flyover and its
upright, lit lighthouse.

**One more credit.** The starting gun can earn a quicker clear. A bank is
optional and the Warden always accepts direct damage. Charge only once per
opening, with a bit set by an actual surface bounce. An upward Fan pellet
straight from the muzzle cannot claim a bank. A rapid volley never creates
a wall of echoes.

Give rising shots a clear entry under the Warden's near arm. With ship
centre (70,106), a Skip leaves (90,110), turns at (168,149) and crosses
the prism at (234,116) and (240,113) on ticks 24 and 25. Check both
collision parities. The usual boss rectangle would absorb it early, so
let a banked shot reach the open prism before testing the torso.

## First playable targets

| Crossing | 16 s | 42 s | 61 s | Midboss | 104 s | Midboss / boss HP | Packed target |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 7 | Skip | Lance | Shield | Fan | Skip | 790 / 1,090 | 165,000 B |
| 8 | Homing | Skip | Shield | Pod | Skip | 810 / 1,120 | 180,000 B |

Keep the existing rank loss, full-slot fallback and single-hit 12-second
shield. Give an ordinary car with a live gun two enemy slots. Never exceed
four active ordinary foes, six hostile rounds or seven player shots in boss
fights. Limit the final volleys to three enemy shots. Fit the steam whistle
and the Warden's answering chime into rests in the nine-voice AdLib score.

### Can a stock ship dodge and shoot back?

Give the player 42 frames of visible warning. Use the existing 160-frame
boss cycle with the vulnerable opening on frames 84–146. For the late
phase of each boss, launch at these offsets from the first lamp.

| Fight | 42 | 54–56 | 70 |
| --- | --- | --- | --- |
| No. 7 | Trunk harpoon | High or low arm at 54 | Initial height |
| Warden | Initial height | Charged skimmer at 56 | Opposite height, if separated by 16 px |

Run `python3 games/skipstone/concepts/07-08/routes.py`. The timing model
holds X at 36, 84 or 128, starts at every whole ship height and waits 14
frames before trying up, down and neutral. Across all four volley variants
every one of 1,524 starts had a route through the shots and back to a
firing lane on frame 120. Standing completely still lost in every case.
Aim the ship at row 110 or 111 respectively. The muzzle sits four pixels
lower. The test allows four pixels of aim error and checks that a ready
bolt can arrive before the opening shuts on either collision parity.
These are one-cycle geometry checks. They exclude pods, invulnerability,
boss contact and human reaction variance. Verify the whole fight with one
rank of Skip within 65 seconds and test survival with human pilots.

### What gets drawn

Run `tools/venv/bin/python games/skipstone/concepts/07-08/paint.py` from
the repository root to regenerate both frames. The renderer reads the
game’s sprite sheets, reflection rows and ripple texture. The body of
No. 7 including smoke covers 6,927 pixels. The Warden and its foam cover
6,875. For scale, the live fox draws 7,012 opaque pixels across its parts.
These counts give a first size check. Measure compiled code, clipping and
frame time again once the moving parts exist.

- Use two ordinary horizontal panoramas in each stage. The first fades at
  the midboss break. The second takes its place in the same row bank and
  VGA cache. Bake the aurora, trestle, eclipse and upside-down buildings
  into the skyline. Stream one 4×18 strip per frame. The 52-row water
  reflection remains in RAM. The nearer track uses the existing floor rows.
- Preserve the 84,920-byte strip ceiling per location. A 1,024×124 second
  panorama needs at most 73,728 VGA bytes and 53,248 bytes of reflection
  rows before deduplication. Reuse the mounting points on the locomotive
  for animated rods and the trunk. Animate just the shutters and prism in
  the Warden. Keep each sheet at or below 20,600 bytes.
- Keep the 46 KiB conventional memory margin from the duplicate-stage
  probe. Test with both pods, Lance, music and both phase changes. Require
  zero missed combat retraces at 70 Hz on target hardware and compare with
  4,000- and 26,000-cycle DOSBox runs. Report disk changes separately.
  If a fight runs over, bake the steam into the body or simplify the
  lantern surround before removing a warning. Keep all disk I/O between
  fights.
