# Asset packs

A pack holds compressed assets in one block, at the end of the program file or in
a file of its own. `engine/include/retro/pack.h` is the loader,
`engine/asm/file/unpack.asm` the 386 unpacker, and `tools/pack_assets.py` writes
packs.

## Use

```sh
python3 tools/pack_assets.py GAME.PAK sky.bin:128 sprites.bin sound.pcm:1
cat GAME.PAK >> GAME.EXE
```

```c
static retro_pack_entry_t __far entries[3];
retro_pack_t pack;

retro_pack_open(&pack, argv[0], entries, 3);
retro_pack_begin(&pack, work, RETRO_PACK_GOOD_WORK);
retro_pack_load(&pack, 0, sky);         /* entry number, destination */
retro_pack_close(&pack);
```

- An entry unpacks into one segment, up to 65520 bytes. The output is the window of
  the unpacker, so the only other memory is the work buffer. Lend it memory that is
  free while loading. It needs 5.7 KB, and 23.6 KB for the best speed.
- `retro_pack_load()` returns 0 when the disk cannot be read. DOS prints nothing.
- Interrupts stay on, so music plays on. Call `retro_pcm_silence()` first when the
  program uses `pcm_stream`, because the card repeats its buffer.

## Format

| Part | Contents |
|------|----------|
| Directory | Per entry: offset (4 bytes), packed size, size, pitch (2 bytes each) |
| Entries | Raw deflate streams (RFC 1951), each at an even offset |
| Tail | Number of entries (2), 0 (2), bytes of the whole pack (4), `RPCK` |

With a pitch other than 0, an entry holds the difference between each byte and the
one that far back. That makes dithered skies and sounds smaller. The packer
tries it and keeps the smaller result.

Store pictures with neighboring pixels next to each other, and call
`retro_planar_rows()` after loading. Mode X order packs about a quarter larger.

## Why deflate

A diskette delivers 30 to 45 KB per second at best. Reading a byte takes far longer
than unpacking several, so a better ratio also loads faster, up to a point. Measured
on Skipstone's sky (158 KB):

| Method | Bytes |
|--------|-------|
| deflate by zlib, Mode X order | 67,202 |
| deflate by zlib, rows of pixels | 55,280 |
| the same as differences to the row above | 50,727 |
| the same packed by zopfli | 45,712 |
| LZMA instead, for comparison | 44,580 |

LZMA would save only 2% more here, and its bit by bit arithmetic is much more work
for a 386. On a 386DX-33, unpacking, putting pixels into Mode X order and compiling
the sprites of stage 1 take about 1 second of its 3.6, by the timing model.

## Diskettes

`tools/make_floppy.py` makes a diskette image with each file in one piece. When the
program is the first file and the work buffer has `RETRO_PACK_GOOD_WORK` bytes, every
read ends where a cylinder ends. The heads then step and the disk turns while
the data is unpacked, so no turn is lost. In a model of the drive that brought
Skipstone's first load from 7.9 to 6.4 seconds. No real drive has been timed yet. Keep the entries in the order in
which they are loaded.

## Test

`python3 tests/make_packtest.py DIR` writes test data. Run `PACKTEST.EXE`
(`./build.sh bench`) in that directory: it unpacks entries that use every kind of
block and code length, with small and large buffers, and shows the speed.
