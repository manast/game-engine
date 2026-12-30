# Skipstone

A side-scrolling shooter for a 386DX-33 and up with VGA, at one frame per
retrace. This is a test scene: the look, four weapons and two bosses, without
sound, lives or levels.

- Build: `./build.sh skip`, then run `build/bin/skip.exe`.
- Arrows steer, Ctrl fires, Space changes the weapon, Esc quits. Without input
  the game plays by itself.
- `SKIP /T` times 2400 frames and writes `SKIP.LOG`.
- Artwork: `python3 games/skipstone/art/make_art.py games/skipstone`
