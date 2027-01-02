# Skipstone · The way home

These are the original stage studies. [Play the finished crossings](../README.md#eight-crossings)
in Skipstone. The campaign uses its own indexed sprite sheets and scenery.
The concept PNGs stay out of the disk image.

| [05 · The Drowned Bell](05-06/DESIGN.md) | [06 · The Honey War](05-06/DESIGN.md) |
| --- | --- |
| ![The clapper above a turquoise grotto](05-06/bell.png) | ![The queen lines up a wax seal in a field of sunflowers](05-06/harvest.png) |
| **Ring the bell from below.** Dive through a flooded cathedral and skip a bolt into the swinging clapper to cancel the next attack. | **Make the queen break her own hive.** Line up the seal, wait for her wings to fold, then slip out of the firing line. |
| [**07 · Breakwater Express**](07-08/DESIGN.md) | [**08 · The Last Light**](07-08/DESIGN.md) |
| ![An iron mammoth charges across a polar sea](07-08/express.png) | ![A brass keeper under the inverted harbour](07-08/warden.png) |
| **Race the signal lamps.** Break three couplings to derail the rear plough early. Read the piston strokes before the engine fires. | **Bring the light home.** Defeat your mirror. Bank a bolt into the prism and dodge its echo. The beacon lights the real harbour at sunrise. |

Press **D** on the title screen to see the finished attract sequence.
Each reel has two seven-second fights with a tactical hint for each boss.
The design notes below record the original plan.

## Prototype order

1. **The Sunken Nave.** Put the ship, a chain and a pair of lantern fish
   into the [cave study](../README.md#the-drowned-bell). The vertical pan
   has the least proven performance margin. Test both pages and collisions
   at the bottom of the dive before drawing the rest of the cave.
2. **The Amber Queen.** Play the seal-breaking attack against the setting
   sun. Check whether a new player sees the needle lock, whether a Lance
   user can finish the fight and whether a practiced player can chain three
   breaks without taking a hit.
3. **The Express and Warden.** Start with the lamp patterns in
   [the volley test](07-08/routes.py). Test the two fights in the game with
   one rank of Skip, then with both pods and the highest Lance rank. Carry
   the final beacon colour into [Homecoming](../homecoming.png).

## What fits

| Stage | Moving boss pixels in this pose | Packed target for both locations |
| --- | ---: | ---: |
| 5 · Tollkeeper | 6,856 | 166,000 B |
| 6 · Amber Queen | 6,877 | 156,000 B |
| 7 · No. 7 | 6,927 | 165,000 B |
| 8 · Warden | 6,875 | 180,000 B |

The painters count nontransparent pixels on each finished boss layer.
The live fox draws 7,012 opaque pixels across its parts. These figures
help compare scale. They cannot predict the cost of clipping, overlaps,
saving backgrounds or restoring them. Measure each animated pose at 70 Hz.
Protect the shot warnings and tighten the moving art before trading away
a frame.

See the [disk and memory measurements](../FLOPPY.md) for the actual
sizes of the finished stages and the four additional demo reels.

## Reproduce the review

Use a Python environment with NumPy and Pillow. From the repository root
run the following commands. The painters read the generated game sheets
and write only the four concept PNGs alongside their sources.

```sh
python3 games/skipstone/concepts/05-06/paint.py
python3 games/skipstone/concepts/07-08/paint.py
python3 games/skipstone/concepts/07-08/routes.py
```
