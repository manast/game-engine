# Adlib Tracker II Player System

## Overview

The A2M player provides FM synthesis music playback through OPL2/OPL3 hardware (Yamaha YM3812/YMF262). It loads and plays `.A2M` files created with [Adlib Tracker II](https://adlibtracker.net/).

This is a **clean-room implementation** — not derived from AT2's GPL source code.

### Architecture

```
┌─────────────────────────────────────────────────────────┐
│  Game Code                                               │
│    retro_a2m_init() → load() → play() → stop()          │
├─────────────────────────────────────────────────────────┤
│  A2M Player Engine (a2m_player.c)                        │
│    Timer ISR → tick → play_line / update_effects          │
│    Instrument loading, effect processing, macros          │
├─────────────────────────────────────────────────────────┤
│  A2M File Loader (a2m_loader.c)                          │
│    Header validation, CRC-32, LZH decompression           │
├─────────────────────────────────────────────────────────┤
│  OPL Hardware Driver (opl.c)                             │
│    Register I/O, write caching, detection, timing          │
├─────────────────────────────────────────────────────────┤
│  OPL2/OPL3 Chip (YM3812/YMF262)                         │
│    Port 0x388-0x38B, 9/18 FM channels                     │
└─────────────────────────────────────────────────────────┘
```

### Coexistence with MOD Player

The A2M player and MOD player use completely independent hardware:

| Feature | A2M Player | MOD Player |
|---------|-----------|------------|
| Hardware | OPL2/OPL3 (port 0x388) | Sound Blaster (DMA) |
| Synthesis | FM (real-time, hardware) | PCM (software mixing) |
| Timer | PIT channel 0 (IRQ 0) | SB timer (IRQ 5/7) |
| Use Case | Background music | Sound effects |

Both can run simultaneously — OPL3 for music, Sound Blaster for PCM sound effects.

The interrupt paths remain independent: A2M installs PIT INT 08h, while MOD
installs the vector for the configured Sound Blaster IRQ. They do not chain to
each other. Do not run A2M and RAD together because both own PIT INT 08h.

## Quick Start

```c
#include <stdio.h>
#include <retro/a2m_player.h>
#include <retro/keyboard.h>

int main(void)
{
    int err;
    int result;
    int a2m_initialized;
    int song_loaded;
    int playback_started;
    int keyboard_initialized;

    result = 1;
    a2m_initialized = 0;
    song_loaded = 0;
    playback_started = 0;
    keyboard_initialized = 0;

    err = retro_a2m_init(0x388);
    if (err != A2M_OK) {
        printf("No OPL chip found!\n");
        goto cleanup;
    }
    a2m_initialized = 1;

    printf("OPL%d detected\n", retro_a2m_get_opl_type());

    err = retro_a2m_load("MUSIC.A2M");
    if (err != A2M_OK) {
        printf("Failed to load: error %d\n", err);
        goto cleanup;
    }
    song_loaded = 1;

    printf("Song: %s by %s\n",
           retro_a2m_get_song_name(),
           retro_a2m_get_composer());

    err = retro_a2m_play();
    if (err != A2M_OK) {
        printf("Failed to play: error %d\n", err);
        goto cleanup;
    }
    playback_started = 1;

    retro_keyboard_init();
    keyboard_initialized = 1;

    /* Game loop - playback is interrupt-driven */
    for (;;) {
        retro_keyboard_update();
        if (retro_key_down(KEY_ESC)) {
            break;
        }
        /* ... game logic ... */
    }
    result = 0;

cleanup:
    if (keyboard_initialized) {
        retro_keyboard_shutdown();
    }
    if (playback_started) {
        retro_a2m_stop();
    }
    if (song_loaded) {
        retro_a2m_unload();
    }
    if (a2m_initialized) {
        retro_a2m_shutdown();
    }
    return result;
}
```

## API Reference

### Initialization

| Function | Description |
|----------|-------------|
| `retro_a2m_init(port)` | Initialize OPL hardware (0x388 or 0 for auto) |
| `retro_a2m_shutdown()` | Stop, unload, silence OPL, restore timer |

### File Loading

| Function | Description |
|----------|-------------|
| `retro_a2m_load(filename)` | Load A2M file from disk |
| `retro_a2m_load_mem(data, size)` | Load from memory buffer |
| `retro_a2m_unload()` | Free song data |

### Playback Control

| Function | Description |
|----------|-------------|
| `retro_a2m_play()` | Start playback (installs timer ISR) |
| `retro_a2m_stop()` | Stop playback (restores timer) |
| `retro_a2m_set_paused(p)` | Pause (1) or resume (0) |
| `retro_a2m_set_looping(l)` | Enable (1) or disable (0) looping |

### Position & Status

| Function | Returns |
|----------|---------|
| `retro_a2m_get_position()` | Current order position (0-127) |
| `retro_a2m_get_row()` | Current row in pattern |
| `retro_a2m_get_pattern()` | Current pattern number |
| `retro_a2m_get_speed()` | Ticks per row |
| `retro_a2m_get_tempo()` | Timer rate |
| `retro_a2m_is_playing()` | 1 if playing |
| `retro_a2m_is_loaded()` | 1 if song loaded |
| `retro_a2m_get_song_name()` | Song name string |
| `retro_a2m_get_composer()` | Composer string |

### Volume

| Function | Description |
|----------|-------------|
| `retro_a2m_set_volume(v)` | Set global volume (0-63) |
| `retro_a2m_get_volume()` | Get global volume |

### Advanced

| Function | Description |
|----------|-------------|
| `retro_a2m_tick()` | Internal/advanced tick entry used by the timer ISR |
| `retro_a2m_get_state()` | Access player state struct |
| `retro_a2m_get_opl()` | Access OPL driver for direct writes |

## Error Codes

| Code | Constant | Meaning |
|------|----------|---------|
| 0 | `A2M_OK` | Success |
| 1 | `A2M_ERR_NO_OPL` | No OPL chip detected |
| 2 | `A2M_ERR_FILE_NOT_FOUND` | File not found |
| 3 | `A2M_ERR_BAD_FORMAT` | Invalid A2M file |
| 4 | `A2M_ERR_BAD_VERSION` | Unsupported version (need v12-14) |
| 5 | `A2M_ERR_BAD_CRC` | CRC-32 validation failed |
| 6 | `A2M_ERR_DECOMPRESS` | LZH decompression failed |
| 7 | `A2M_ERR_NO_MEMORY` | malloc failed |

## Supported Effects

### Standard Effects

| Effect | Name | Description |
|--------|------|-------------|
| 00 | Arpeggio | Cycle through 3 notes per row |
| 01 | Freq Slide Up | Slide frequency up each tick |
| 02 | Freq Slide Down | Slide frequency down each tick |
| 03 | Tone Portamento | Slide to target note |
| 04 | Vibrato | Frequency oscillation |
| 05 | Porta + Vol Slide | Tone portamento + volume slide |
| 06 | Vibrato + Vol Slide | Vibrato + volume slide |
| 07 | Tremolo | Volume oscillation |
| 08 | Set Panning | L/C/R panning (OPL3 only) |
| 09 | Set Speed | Ticks per row |
| 0A | Volume Slide | Slide volume up/down |
| 0B | Position Jump | Jump to order position |
| 0C | Set Volume | Set channel volume (0-63) |
| 0D | Pattern Break | Jump to row in next pattern |
| 0F | Set Tempo | Change timer rate |
| 10 | Global Volume | Set global volume (0-63) |
| 11 | Global Vol Slide | Slide global volume |
| 12 | Fine Slide Up | Single-tick frequency up |
| 13 | Fine Slide Down | Single-tick frequency down |
| 14 | Set Carrier Vol | Set carrier output level |
| 15 | Set Modulator Vol | Set modulator output level |
| 16 | Set Waveform | Set mod/car waveform select |
| 17 | Retrig Note | Retrigger at interval |
| 18 | Tremor | On/off volume cycling |
| 1F | Force Volume | Set volume (ignores locks) |

### Extended Effects (Exy)

| x | Name | Description |
|---|------|-------------|
| 2-5 | ADSR Modulator | Set Attack/Decay/Sustain/Release |
| 6-9 | ADSR Carrier | Set Attack/Decay/Sustain/Release |
| A | Set Feedback | Change FM feedback level |
| B | Set Panning | Alternative panning control |
| C | Pattern Loop | Set loop point / loop count |
| D | Pattern Delay | Delay pattern by y rows |

### Extended2 Effects (19xy)

| x | Name | Description |
|---|------|-------------|
| 3 | Note Cut | Cut note at tick y |
| 4 | Note Delay | Trigger note at tick y |
| 5 | Fine Vol Up | Extra-fine volume slide up |
| 6 | Fine Vol Down | Extra-fine volume slide down |

## A2M File Format

### Supported Versions

Currently supports **A2M v12-14** (LZH compression), which is the format produced by modern Adlib Tracker II.

### File Structure

```
Offset  Size    Description
─────────────────────────────────
0x00    10      Magic: "_A2module_"
0x0A    4       CRC-32 of all compressed blocks
0x0E    1       Format version (12-14)
0x0F    1       Number of patterns
0x10    4       Compressed size of song data (b0len)
0x14    64      Compressed sizes of pattern blocks (b1len[0..15])
0x54    var     Compressed song data
...     var     Compressed pattern blocks (8 patterns each)
```

### Compression

- **LZH** (Lempel-Ziv-Huffman) with adaptive Huffman coding
- Dictionary: 8KB (normal) or 16KB (ultra mode)
- First byte of each compressed block: ultra flag
- Bytes 1-4: uncompressed size (little-endian)
- Remaining bytes: Huffman-coded bitstream

## Files

| File | Description | Lines |
|------|-------------|-------|
| `engine/include/retro/a2m_player.h` | Public API header | ~240 |
| `engine/include/retro/a2m_types.h` | Data type definitions | ~490 |
| `engine/include/retro/opl.h` | OPL driver API | ~225 |
| `engine/include/retro/lzh.h` | LZH decompressor API | ~42 |
| `engine/src/audio/a2m_player.c` | Player engine | ~1470 |
| `engine/src/audio/a2m_loader.c` | File loader + CRC | ~360 |
| `engine/src/audio/opl.c` | OPL hardware driver | ~345 |
| `engine/src/audio/lzh.c` | LZH decompressor | ~575 |

## Timer-Driven Playback

The current public lifecycle supports interrupt-driven playback only.
`retro_a2m_play()` marks the song active and installs the PIT handler;
`retro_a2m_stop()` removes that handler and clears the active state. Calling
`retro_a2m_tick()` after `stop()` therefore does not advance the song, and
calling it while playback is active would advance in addition to the ISR.
Do not use `retro_a2m_tick()` from a game loop until a dedicated polling-mode
start API exists.

## Future Enhancements

- **A2M v1-11 support**: SIXPACK, LZW, LZSS, APACK decompressors
- **OPL3 18-channel mode**: Full 18-channel playback
- **4-operator instruments**: 4-op channels for richer timbres
- **Percussion mode**: OPL rhythm mode (bass drum, snare, etc.)
- **FM/Arp/Vib macro tables**: Full macro table support from songdata
- **Pattern visualization**: Debug output of current pattern data
