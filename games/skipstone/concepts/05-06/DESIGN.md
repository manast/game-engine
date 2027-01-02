# Crossings five and six

These are proposed encounters. The two 320×200 frames use the real ship, HUD and ammunition from the shared sprite sheets. The scenery and bosses are new indexed drawings. Run `tools/venv/bin/python games/skipstone/concepts/05-06/paint.py` from the repository root to reproduce them.

## 5 · The Drowned Bell

![A bronze bell swings above the underground river](bell.png)

**Ring the bell from underneath to silence its next attack.** The attract reel should show one bolt skipping off the river, the clapper kicking back, then the whole cathedral lighting up on a single AdLib strike.

**The Intake · 0–68 seconds.** Follow the Moon Gate's last lantern into a flooded organ gallery. Little shellfish hang from chains. Straight fire chips their armour. A ricochet knocks them off in one hit. Start with one over still water, then fly a pair of bats across the easy firing line. The final gallery alternates low shells with high bats. A pilot who learns the bank shot can clear both lanes without changing height.

**Midboss · The Cantor.** Three organ pipes lift out of a nautilus shell. Two froth for 48 frames, then fire horizontal pairs through their own lanes. Slip into the quiet lane and shoot the opening there. Below half health the shell turns one notch after each volley. Its chipped brass lip identifies the next opening. Four hostile rounds at most. When the shell splits, the organ falls silent and the floor drops away.

**The Sunken Nave · 68–112 seconds.** Dive through a 252-row cavern and climb back out. The camera travels 52 pixels vertically while fire still travels right. Give each bend a visible trail of bubbles at least 96 pixels ahead. Keep the rocks decorative until collision has been proved through the full pan.

| Distance | Staging | Threat |
| --- | --- | --- |
| First 1,024 px | Descend from row 0 to 52 as the arches turn cobalt | Teach the dive alone. Then hang a chain across the high route. |
| Next 1,024 px | Skim the floor as the crystals light up | Send two lantern fish up through the low route. Repeat in reverse order. |
| Final 1,024 px | Climb to row 26 into a shaft of daylight | Combine one chain with two fish. Clear the last stretch for the bell. |

**Boss · The Tollkeeper.** Hold the camera at row 26. The turquoise diamond is a reliable direct target. Each swing exposes the orange clapper for 64 frames, long enough for a rank-one Skip volley every 52 frames. Five pink beads fall in an arc. Fire below the rim to cancel the following mortar and earn 500 points on each of the first three successful swings. At half health the clapper swings to the far lip on alternate beats. Keep the diamond vulnerable and the clapper reward optional for every loadout.

The drawing gives us a test shot. From ship centre (62,110) the muzzle is (82,114). The existing Skip travels six pixels right and three down per tick, crossing the surface at (154,150). It reaches (220,117) and (226,114) on ticks 23 and 24. Both collision parities hit a clapper of radius 10 at (222,114). Use the actual returning shot direction for the reward. A straight hit still deals damage.

## 6 · The Honey War

![A crowned wasp above a drowned field of giant sunflowers](harvest.png)

**Make the queen break her own hive.** The camera climbs out of blue darkness into a sunset between towering sunflower heads. The player gets a breather before the first stinger. A boiling amber flood pours out of the comb at the end and cools to a white crust on the way to Breakwater Express.

**The Long Afternoon · 0–72 seconds.** The first courier carries a sealed hexagon across an isolated hornet's firing lane. The hornet's needle hits it and cracks it open for the player. Repeat with the seal one lane above the pilot. The next hornet follows the ship's height, folds its wings to lock aim for 42 frames, then fires straight. Line it up with the seal and leave the lane. Unbroken seals drift away harmlessly. Fast pilots can instead shoot the hornet before it locks.

**Midboss · The Harvester.** A walking pollen press grips two stalks. Its raised foot shakes out three arcing seeds. The opposite knee exposes a bright piston until the foot lands. Dodge under the high seeds and fire into the knee. At half health a second stomp comes from the other side after a 48-frame wind-up. The first piston remains exposed until that second stomp. The broken press pulls down the hive wall.

**The Royal Cells · 72–136 seconds.** Fly into vaulted wax chambers above black nectar. Two porters carry a seal while a hornet prepares its shot. Later a low skimmer closes the obvious escape beneath it. Never pair that skimmer with a second shooter. Three perfect seal breaks pay 250, 500 and 1,000 points. Each seal scores once. A miss resets the chain. Reach the broken outer wall as the queen steps into the sunset.

**Boss · The Amber Queen.** Keep one seal between the queen and the pilot. Her folded wings lock a horizontal needle. Bait her onto the seal, then climb clear. A broken seal knocks the crown askew and opens the ruby thorax for an extra 70 frames. A missed needle leads to four drifting pink shots and a shorter free opening. At half health she changes height between volleys and adds one low skimmer. The wing lock always tells the truth. Players with Homing or Lance can take the ordinary openings. A scoring run needs three precise baits.

## First playable targets

| Crossing | 16 s | 42 s | 61 s | Midboss | 104 s | Midboss / boss HP | Packed target |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 5 | Skip | Fan | Shield | Pod | Lance | 740 / 1,020 | 166,000 B |
| 6 | Lance | Homing | Shield | Skip | Fan | 760 / 1,060 | 156,000 B |

Keep the existing ranks, one-hit 12-second shield, drop windows and automatic fallback for full slots. Increase the decisions per volley before tuning health upward. A 48-pixel lane change takes 26 frames at the current speed of 30 sixteenths per frame. Leave at least 42 frames of visible warning before committing to a dangerous lane. Telegraph with motion as well as sound. Keep the current nine OPL2 voices, trading an accompaniment voice for a struck bell or a wing trill during a rest.

- **Cave memory.** Exchange the normal scenery at the midboss break. The 252-row study needs a 129,024-byte planar source plus row pointers and has only 7,452 VGA bytes left. Free the old sky, water and ground first. Keep the HUD screen-relative and collision in world coordinates. Set the underground water to world row 174, yielding screen row 148 in the final arena. Lock the camera before the bell fight. If full combat misses retraces, keep the pan for an unarmed dive and use the normal 200-row layout for the fight.
- **Moving artwork.** Both ordinary sections use the existing 4×18 strip path, with at most 84,920 VGA bytes per section. Keep the cables in the background. Split the bell rim, yoke and clapper into reusable pieces. Give the queen a banked whole-body pose with a separate wing pair and jaw. Limit each sprite sheet to 20,600 bytes. Use a short glint sprite for the clapper reflection. Keep the extra scenery on disk until the break.
- **Acceptance.** Test each fight with level-one Skip, no pods or shield, within 65 seconds. Verify survival with a human pilot as well as the invulnerable demo. Cap at four ordinary enemies, six hostile rounds and seven player shots in boss fights. Stress the pan and each half-health change with both pods, Lance and music. Require zero missed combat retraces at 70 Hz on the target machine. Compare with the 4,000-cycle and 26,000-cycle DOSBox runs and report load time separately. Keep the eight-stage memory probe's 46 KiB margin. The packed sizes and HP above are design targets, pending a playable build.
