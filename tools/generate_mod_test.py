#!/usr/bin/env python3
"""Generate a tiny deterministic ProTracker MOD for player validation."""

from __future__ import annotations

import math
import sys
from pathlib import Path

HEADER_SIZE = 1084
CHANNELS = 4
ROWS = 64
SAMPLE_LENGTH = 1024


def put_text(buffer: bytearray, offset: int, length: int, text: str) -> None:
    encoded = text.encode("ascii")[:length]
    buffer[offset : offset + len(encoded)] = encoded


def put_be16(buffer: bytearray, offset: int, value: int) -> None:
    buffer[offset] = (value >> 8) & 0xFF
    buffer[offset + 1] = value & 0xFF


def put_note(
    pattern: bytearray,
    row: int,
    channel: int,
    instrument: int,
    period: int,
    effect: int = 0,
    parameter: int = 0,
) -> None:
    offset = (row * CHANNELS + channel) * 4
    pattern[offset] = (instrument & 0xF0) | ((period >> 8) & 0x0F)
    pattern[offset + 1] = period & 0xFF
    pattern[offset + 2] = ((instrument & 0x0F) << 4) | (effect & 0x0F)
    pattern[offset + 3] = parameter & 0xFF


def generate() -> bytes:
    header = bytearray(HEADER_SIZE)
    pattern = bytearray(ROWS * CHANNELS * 4)

    put_text(header, 0, 20, "RETRO MOD VALIDATOR")

    instrument = 20
    put_text(header, instrument, 22, "KNOWN SINE WAVE")
    put_be16(header, instrument + 22, SAMPLE_LENGTH // 2)
    header[instrument + 24] = 0
    header[instrument + 25] = 48
    put_be16(header, instrument + 26, 0)
    put_be16(header, instrument + 28, SAMPLE_LENGTH // 2)

    header[950] = 1
    header[951] = 0
    header[952] = 0
    header[1080:1084] = b"M.K."

    chords = (
        (0, (428, 339, 285, 214)),
        (8, (381, 320, 254, 190)),
        (16, (339, 285, 226, 170)),
        (24, (320, 254, 214, 160)),
        (32, (285, 226, 190, 143)),
        (40, (320, 254, 214, 160)),
        (48, (339, 285, 226, 170)),
        (56, (381, 320, 254, 190)),
    )
    for row, periods in chords:
        for channel, period in enumerate(periods):
            put_note(pattern, row, channel, 1, period)

    # Shared continuous-effect loop coverage after the opening chord.
    put_note(pattern, 1, 0, 0, 0, 0x01, 0x04)  # Portamento up
    put_note(pattern, 1, 1, 0, 0, 0x02, 0x04)  # Portamento down
    put_note(pattern, 1, 2, 0, 0, 0x04, 0x34)  # Vibrato
    put_note(pattern, 1, 3, 0, 0, 0x0A, 0x03)  # Volume slide down
    put_note(pattern, 2, 0, 0, 381, 0x03, 0x04)  # Tone portamento
    put_note(pattern, 2, 1, 0, 0, 0x07, 0x34)  # Tremolo
    put_note(pattern, 2, 2, 0, 0, 0x0E, 0x93)  # Retrigger every 3 ticks
    put_note(pattern, 2, 3, 0, 0, 0x0A, 0x30)  # Volume slide up

    sample = bytearray(
        int(round(math.sin(2.0 * math.pi * index / 64.0) * 100.0)) & 0xFF
        for index in range(SAMPLE_LENGTH)
    )

    return bytes(header + pattern + sample)


def main() -> int:
    if len(sys.argv) != 2:
        print(f"Usage: {Path(sys.argv[0]).name} OUTPUT.MOD", file=sys.stderr)
        return 2

    output = Path(sys.argv[1])
    output.parent.mkdir(parents=True, exist_ok=True)
    payload = generate()
    output.write_bytes(payload)
    print(f"Generated {output} ({len(payload)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
