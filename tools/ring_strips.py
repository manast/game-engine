"""Pack chunky 8-bit backgrounds for the Mode X ring_strips.inc macro."""

from typing import NamedTuple
import struct


class RingStrips(NamedTuple):
    height: int
    ram_rows: tuple
    ram: bytes          # unique chunky rows, convert to planar on load
    row_ids: bytes      # little-endian word per RAM row per chunk
    offsets: bytes      # four little-endian VGA offsets per four-pixel column
    blocks: list        # four consecutive planes per block

    @property
    def step(self):
        return (self.height - len(self.ram_rows)) // 4

    def assembly(self, prefix):
        """One macro invocation. NASM computes the VGA row groups at build time."""
        if not prefix.isascii() or not prefix.isidentifier():
            raise ValueError('Expected a C identifier for the strip source')
        args = ', '.join(map(str, (prefix, self.height, *self.ram_rows)))
        return '%include "ring_strips.inc"\n' + f'RETRO_RING_STRIPS {args}\n'


def pack_strips(rows, height, ram_rows, cache_base, block_bytes, page_rows=200):
    """Rows are consecutive, equal-width chunks, each 'height' rows tall.

    ram_rows selects the subset a game needs to retain in RAM, in pointer
    table order. An empty subset gives a fully VGA-backed source. The two
    pages, master and spare strip must all fit in the 64 KiB aperture.
    """
    ram_rows = tuple(ram_rows)
    if not 0 < height <= page_rows <= 252 or height % 4 or page_rows % 4:
        raise ValueError('Ring heights must be multiples of four through 252')
    if not rows or len(rows) % height:
        raise ValueError('Expected whole chunks')
    width = len(rows[0])
    if not width or width % 4 or any(len(row) != width for row in rows):
        raise ValueError('Expected equal row widths divisible by four')
    chunks = len(rows) // height
    if 2 * width * chunks > 65536 or 4 * len(ram_rows) * chunks > 65536:
        raise ValueError('Offset or row pointer table exceeds one segment')
    if len(set(ram_rows)) != len(ram_rows) or any(y < 0 or y >= height for y in ram_rows):
        raise ValueError('Expected distinct RAM rows inside the master')
    cached = [y for y in range(height) if y not in ram_rows]
    if not cached or len(cached) % 4:
        raise ValueError('Need four equal nonempty VGA phases')
    step = len(cached) // 4
    if cache_base < (2 * (page_rows + 1) + height) * 84 + 1 + step:
        raise ValueError('Cache overlaps the pages or the master')
    if not 4 * step <= block_bytes < 65536:
        raise ValueError('A block must fit a strip and stay within one segment')
    block_bytes -= block_bytes % (4 * step)

    ram, strips = {}, {}
    row_ids, offsets = [], []
    for i in range(0, len(rows), height):
        for y in ram_rows:
            row_ids.append(ram.setdefault(rows[i + y], len(ram)))
        for x in range(0, width, 4):
            for phase in range(4):
                group = cached[phase * step:(phase + 1) * step]
                strip = b''.join(rows[i + y][x:x + 4] for y in group)
                offsets.append(strips.setdefault(strip, len(strips) * step))

    if cache_base + (len(strips) + 1) * step > 65536:
        raise ValueError('Strips exceed the rolling VGA cache')
    tiles = b''.join(strips)
    blocks = []
    for i in range(0, len(tiles), block_bytes):
        block = tiles[i:i + block_bytes]
        blocks.append(b''.join(block[p::4] for p in range(4)))
    return RingStrips(height, ram_rows, b''.join(ram),
                      struct.pack(f'<{len(row_ids)}H', *row_ids),
                      struct.pack(f'<{len(offsets)}H', *offsets), blocks)
