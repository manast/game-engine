# Skipstone on one disk

## The eight-stage disk

`SKIP.EXE` is 1,240,480 bytes, including a 1,090,540-byte asset pack.
A 1,474,560-byte FAT12 image has 1,457,664 bytes of file space. The program
occupies 1,240,576 bytes in 512-byte clusters. Reserving one more cluster
for `SKIP.HI` leaves **216,576 bytes free**. This disk runs under DOS.

From the repository root, build and check the actual executable before
creating the image. Compression choices and linker versions affect the size.

```sh
bash build.sh skip
python3 games/skipstone/make_pack.py --budget build/bin/skip.exe
python3 tools/make_floppy.py build/skipstone.img build/bin/skip.exe
```

All sizes below are bytes except the rightmost column. Packed totals include
directory entries, alignment and the second location. The first tune doubles
as the title tune and is counted in the 53,364 shared bytes. The two locations
take turns using the same VGA space. The memory column shows the largest
free DOS block in the web player's DOSBox with sound on.

| Stage | Total packed | Second location packed | First VGA strips | Second VGA strips | KiB free |
| --- | ---: | ---: | ---: | ---: | ---: |
| Drowned City | 97,234 | 31,144 | 66,096 | 64,800 | 9 |
| Storm Fleet | 112,238 | 29,212 | 74,304 | 61,992 | 29 |
| Furnace | 120,786 | 36,908 | 75,168 | 69,408 | 6 |
| Moon Gate | 84,662 | 30,062 | 56,664 | 66,384 | 42 |
| Drowned Bell | 139,524 | 82,234 | 70,920 | 72,720 | 30 |
| Honey War | 97,516 | 31,278 | 72,216 | 71,640 | 37 |
| Breakwater Express | 92,730 | 36,206 | 71,856 | 72,288 | 50 |
| Last Light | 78,346 | 30,554 | 70,416 | 70,272 | 58 |

The Drowned Bell's second location includes both shafts, the flooded
gallery and the Bell chamber. The chamber has the largest strip bank.
The gallery adds 27,978 bytes on disk and uses 49,536 bytes of VGA strips.

The second panoramas reuse the first reflection bank, the strip map and
the VGA cache. The lake supplies row indices and decompression scratch.
The packer rejects panoramas that exceed these allocations. The harbour
ending takes 22,398 packed bytes and leaves 102 KiB free.

The shared shapes load last in the permanent DOS allocation. At each stage
change the loader resizes that block for the incoming shapes and the
13,312-byte wave table before allocating scenery. For example, the Drowned
Bell needs 4,036 bytes of shapes compared with 3,332 in the Furnace.
The boss reels can put the entire wave table in the idle lake buffer
after the floor data. Both layouts keep the compiled sprite and wave
lookup paths unchanged during play.

Each multipart boss now carries one composite mask. The Furnace used
9,870 bytes of masks when each of the Founder's and Ladle's moving
parts had its own. Sharing the mask saves 6,538 bytes there. Stages
5–8 also share the stationary pixels between animation frames.

### Crossing into the second location

After the midboss, the scenery fades to one-eighth contrast over 48 ticks.
The ship, instruments and location name stay lit. The ring holds the last
complete frame at address zero with the current Pel Pan. If the source
overlaps that slot, one intermediate latch copy and flip keep every write
off the displayed page. The next master and tile bank can now load while
the old image is still on screen. Both destination pages start dirty.
Page B becomes visible before the game reuses page A. The horizontal
floor retains its phase across the change of panorama.

At 26,000 DOSBox cycles, `SKIP /T 5099 1210` had one late frame at the
Sky Lock load (97 ms). At 4,000 cycles, the 1,020-frame test had two
late frames, the longest 543 ms during the load. A 60 fps capture kept
the title on screen throughout the change.

### A pair of fights per load

The four attract reels use **191,730 bytes** including directory and
alignment. Press D at the title to try them. Each reel is a contiguous
group of entries containing two palettes, a common perspective floor, shapes,
sprite sheets and the stage tune. Each arena has a 384×104 sky window
and a 448×52 flat reflection. The water scroller displaces each line
during play. The camera travels at one eighth of its campaign speed.
Each floor row takes the high word of its period times the fractional
camera phase. That gives the same perspective at either speed without
storing a separate accumulator per row.
Keeping copies of the boss artwork and projectiles here saves seeks
into the main stages.
The regular enemies stay on disk. The game runs the same attack and shot
code as the campaign.

| Scene | Opponents | Packed bytes | KiB free |
| --- | --- | ---: | ---: |
| 60001 | Cantor and Bell | 51,954 | 38 |
| 60002 | Harvester and Queen | 53,610 | 33 |
| 60003 | Coupler and Express No. 7 | 44,616 | 48 |
| 60004 | Other Pilot and Warden | 41,550 | 52 |

Both windows fit in the two sky banks. A row table extends their edges to
form the caption bars. The normal hardware ring pans about 61 pixels per
shot. Halfway through, the picture fades in on the second fight without a
disk read. The new ring needs one transition frame to prime its pages.
Returning to scores, the title or a new game reloads the city.

### Vertical travel inside a cave

Press **V** at the title. After the Cantor fight the cathedral lift
descends 1,280 pixels to the flooded gallery. Fly right for 1,190 ticks,
climb a second shaft for 1,280 pixels, then fly right for another 560
ticks before the warning. The two shaft maps share all 200 lines of the
crypt. The walls pass behind the HUD. The rail at row 174 marks the
ricochet height. The counterweights pass twice as fast as the piers.

The vertical ring uses 84 bytes per scanline per plane. Two 200-row pages
with two guard rows each and a 200-row clean master consume 50,736 addresses
per plane. The CRTC start moves by one stride each tick. The renderer
restores the hidden page at its old origin, copies up to two incoming rows
from the clean master with VGA latches, then draws the rail and other
sprites. Only one new master row streams per moving frame. The map uses
28,980 bytes in the idle lake buffer. Its 758 planar 8×8 tiles take 48,512
bytes in the first sky bank. Both shafts fit in memory together.
The gallery loads 50,944 bytes of reflection rows into the same bank.
The ascent reloads the tiles and map. Each change of direction uses
the held frame and blue mist from the midboss crossing.

### Standalone camera study

The earlier `cavern.exe` experiment uses a limited vertical pan within
a horizontal panorama. Its storage and timings follow.

At stride 84, two 252-row pages with one guard row each and a 252-row
master consume 84 × (253 + 253 + 252) + 1 = 63,673 addresses per plane,
including the streaming margin. That leaves **7,452 bytes of VGA storage**
across the four planes. The normal sky cache is too large for this layout.
The game stores 224 rows of 512 pixels in three blocks, reusing the first
sky bank, water tables and part of the RAM lake. The last 16 rows repeat
under the river to complete the 252-row master.

The following measurements cover 1,024 frames per run in DOSBox. The same
252-row-capable engine drew the ship, dust and scenery in all three cases.
The fixed views used row zero. Times are mean microseconds of work before
retrace. All six runs had zero late frames.

| DOSBox cycles | 200 rows, fixed | 252 rows, fixed | 252 rows, moving |
| ---: | ---: | ---: | ---: |
| 26,000 | 329.3 | 346.3 | 346.2 |
| 4,000 | 2,034.5 | 2,144.8 | 2,144.3 |

Panning uses the CRTC start address. The extra rows cost about 5% in this
standalone scene as taller columns stream in. These standalone figures exclude
combat, music and obstacles. Other locations keep their 200-row pages.

### Why the sky uses 4×18 strips

Hardware panning advances by one pixel per frame. The master background needs
a new four-pixel column every four frames. The lake samples 52 of the 124 sky
rows, so those stay in RAM and feed one plane per frame. That leaves 72 rows
for VGA latch copies, or **18 rows per frame**. In Write Mode 1 each read and
write pair copies four pixels across the four planes. One map lookup and 18
pairs supply the cached part of a frame. The packer groups rows by phase and
deduplicates strips. The rows can be nonadjacent in the artwork.

The two pages with gaps and the master occupy 84 × (201 + 201 + 124) = 44,184
bytes per plane. Reserving one more byte for streaming leaves 85,404 bytes
across the four planes. Starting at `0xAD00` and leaving 18 addresses for a
rolling strip gives a budget of 84,920 bytes. The ring advances by one address
every four pixels. Moving the first strip to the end every 72 pixels keeps
the cache clear of the pages.

Each width used the first four stages and the same four-pixel hardware scroll
unit. The web player's DOSBox ran at 26,000 cycles. Each stage ran five batches
of 6,144 phased uploads, for 122,880 calls per width. The time is the median
of the 20 batch means, including loop overhead and cache movement.

| Packed strip | Time per phase | Peak VGA strip bytes | RAM map bytes |
| --- | ---: | ---: | ---: |
| 4×18 | 14.90 µs | 75,168 | 3,072 |
| 8×18 | 15.07 µs | 78,048 | 1,536 |
| 16×18 | 15.06 µs | 82,080 | 768 |

The narrow strip wins by about 1% in this test and leaves the most VGA room
for scenery. Wider strips save some conventional memory on the map and add
work to select the four-pixel slice. Real VGA bus timing remains untested.

### Gameplay and loading

The DOS build ran 675 frames from each of the 16 boss warnings, at two
fixed DOSBox cycle settings. The numbers cover both old and new fights
with music and sound effects enabled. The work time excludes the wait
for retrace. The late count uses observed presentation intervals, skipping
the initial frame of each run.

| DOSBox cycles | Frames | Mean work µs | Longest work µs | Late |
| ---: | ---: | ---: | ---: | ---: |
| 4,000 | 10,800 | 9,302 | 13,374 | 0 |
| 26,000 | 10,800 | 1,468 | 2,850 | 0 |

For example, run `SKIP /T 169519 675` and read `SKIP.LOG`. The start
positions, in stage order, are 5099, 10799, 24899, 30099, 44699, 49799,
84749, 89899, 104759, 109070, 125039, 129519, 144899, 149519, 164899 and
169519. During fades the palette routine scales one source. It reads a
second palette only when interpolating between times of day.

Before the gallery was added, a separate instrumented build started
with two pods and each weapon at rank V in turn. At 4,000 cycles the
675-frame probes at both Stage 5 bosses and scenes 144899, 149519,
169519 and 167349 recorded zero late frames
out of 16,200. The longest work time was 13,314 µs. Rank IV Lance also
passed all six runs (4,050 frames). Five shared sheets include the
projectiles, bomb, damaged hull and impact effects.

A second probe carried three bombs and requested a throw every 104 ticks
with each rank V weapon. It covered the same six scenes plus 1800 in the
city. All 16,912 frames met the deadline at 4,000 cycles, with a peak of
13,596 µs. Under heavy load each missile retains its coloured exhaust and
skips the fading ember. The bomb draws the shockwave with repeated 32×21
segments and uses the existing explosion frames at its leading edges.
The two vertical fireballs drop out during boss fights and under heavy load.

A separate run from the mounted FAT12 image covered the first 120 frames
at 24 starting points across the eight stages, including both shafts,
the gallery, the Bell chamber, the four boss reels and the ending. At 4,000
cycles each 970-frame reel test had one long frame at the change of arena
(frame 489, about 82 ms). The game suspends combat during scenery changes.
These are emulator measurements. Physical VGA timings and the seek and
transfer time of a real drive remain unmeasured.

At 4,000 cycles all four flying sections after the Cantor met their
deadlines in separate tests with the load between sections excluded.

| Scene | Section | Frames | Mean work µs | Longest work µs | Late |
| ---: | --- | ---: | ---: | ---: | ---: |
| 104761 | Descent | 1,279 | 6,103 | 11,424 | 0 |
| 106041 | Flooded gallery | 1,189 | 8,230 | 11,954 | 0 |
| 107231 | Ascent | 1,279 | 5,883 | 9,191 | 0 |
| 108511 | Bell approach | 558 | 8,092 | 11,997 | 0 |

At 26,000 cycles, `SKIP /T 104761 5350` included all three scenery
loads and the first part of the Bell fight. Three frames were late,
one at each load, with a maximum of 108 ms. A separate 1,550-frame
run from 109070 at 4,000 cycles had zero late frames, including the
impact rings, meter glints and PCM strikes. Starting at 169519, another
4,200-frame run crossed the final fight, the harbour, scores and the
return to the title. Three frames were late, the longest 408 ms at a
scene change.

`ringvert` checked both directions, including the 64 KiB wrap, clipped
sprites, restoration, a shorter playfield and holding the last frame during
a change of scenery. Its 1,841 flips and 1,916
page comparisons gave zero pixel mismatches in DOSBox.

The DOS ring tests `ringtest` and `ring124` each ran 9,000 frames with and
without `chunks` and matched the software model. The same 9,000-frame
test passed with `ringtest strips` (all VGA) and `ringtest mixed` (four
nonadjacent RAM rows). `ringpan` and `ringpan chunks` each ran 9,000 frames
with 52 pixels of vertical travel, checking 461 views per run against the
model, with zero wrong pixels. A separate readback check
during development matched all 3,809,280 sky pixels and 319,488 water pixels
against their source, including a cache wrap.

## Booting without DOS

The existing `tools/make_floppy.py` creates a **data disk**. The DOS and web
targets should keep working while a new boot target is developed. A practical
target is a legacy BIOS PC with a 386DX-33 or better, VGA, 640 KiB conventional
memory and a bootable 1.44 MB drive. FM music needs an AdLib-compatible
device. UEFI-only machines lack the legacy boot interface.

1. Keep FAT12 and place the loader and game in contiguous sectors during
   image creation. The boot sector loads a small second stage and preserves
   the BIOS drive number. Removing FAT12 would only recover 16 KiB after
   retaining a boot sector, before accounting for the loader and scores.
2. Replace the DOS C startup with a real-mode entry stub. Set up segments,
   stack, relocations and zeroed storage. Keep the 386 check. Allocate
   paragraphs below the BIOS conventional-memory ceiling, preserving BIOS
   data and interrupt vectors. Replace DOS vector calls and shutdown paths.
3. Read the pack by sector through BIOS INT 13h. Split at track and physical
   64 KiB DMA boundaries, retry errors and report bad media. Replace both
   the pack file operations and the direct INT 21h read in
   `engine/asm/file/unpack.asm` at `read_more`. The current DOS executable
   cannot simply be jumped into from a boot sector.
4. Keep VGA rendering and the keyboard and sound drivers. Maintain the BIOS
   timer cadence for disk timeouts and motor control. Offer explicit Sound
   Blaster settings in place of the DOS environment. Reserve IRQ6 and DMA2
   for the floppy. Allow silent play. Preallocate a score slot, check for
   write protection and allow a game to continue after a failed save.
5. Boot-test from a cold machine, including missing audio hardware, slow
   reads, write-protected media, stage changes and restarts. The experiments
   above used emulation and DOS. The bare-metal target remains unbuilt.

## Music during loading

The first RAD tune sits ahead of the logo in the pack. Once the DOS program
is resident, it starts the FM timer before opening the picture. The tune
stays resident through the first stage load and continues into the title.
The mounted image produced audio before the first lit logo frame. The
`/N` switch disables both music and effects. During stage changes
`sound_quiet()` silences PCM while the old FM track continues until the
new one is ready.

To cover the executable read too, have the second stage load the FM driver,
RAD player and startup tune first. The current player, OPL code and raw tune
total about 19 KB before startup support. Keep the timer and music data in
a region the loader will never overwrite, leave interrupts enabled during
bulk reads and transfer timer ownership once. The disk cannot play music
during firmware startup or before the player itself is in memory.

### References

- [Asset pack layout and disk throughput](../../docs/ASSET_PACKS.md)
- [Carnegie Mellon on real-mode floppy bootstrapping](https://www.cs.cmu.edu/~410-s07/p4/p4-boot.pdf)
- [Intel on the removal of legacy boot support](https://cdrdv2-public.intel.com/630266/630266_WW31_2023.pdf)
