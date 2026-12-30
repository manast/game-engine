# Mode X Scrolling: Legacy Filename

This filename is retained for old links. Its former contents described the
abandoned stride-160 horizontal and stride-96 vertical designs, including
configuration types that are not part of the current public API.

Use the current [Mode X Scrolling](MODE_X_SCROLLING.md) guide instead. The
production layouts are:

- stride 168 with an 84-byte primary row and 84-byte mirror for horizontal
  games;
- stride 256 with a 256-row circular buffer and interleaved side cache for
  vertical games.

The live API is `retro/modex_tilemap.h`, with complete examples in
`test_tilemap.c` (`archive/legacy-demos` branch) and
`shmup_demo2.c` (`archive/legacy-demos` branch).
