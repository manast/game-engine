"""Packs files for the loader in engine/include/retro/pack.h.

    python3 tools/pack_assets.py OUT.PAK FILE[:PITCH] ...

or, from another script, write_pack(path, [(data, pitch), ...]).

A pack is the directory, the entries as raw deflate streams at even places, and
a tail. It can stand at the end of any other file, such as the program. With a
pitch, an entry is also tried as differences between each byte and the one that
far back, and the smaller result is kept: use the row length for pictures and 1
for sound. Entries that do not depend on each other are packed at the same time.

With the zopfli module (pip install zopfli) packs are about 8% smaller. Without
it, zlib is used. The unpacker does not care.
"""
import multiprocessing, struct, sys, zlib

try:
    import zopfli.zlib as zopfli
except ImportError:
    zopfli = None

MAGIC = b'RPCK'
ENTRY = '<IHHH'         # retro_pack_entry_t
TAIL = '<HHI4s'
MOST = 65520            # an entry unpacks into one segment


def delta(data, pitch):
    return data[:pitch] + bytes((a - b) & 255 for a, b in zip(data[pitch:], data))


def undo_delta(data, pitch):
    out = bytearray(data)
    for i in range(pitch, len(out)):
        out[i] = (out[i] + out[i - pitch]) & 255
    return bytes(out)


def deflate(data):
    """The smallest raw deflate stream we can make."""
    c = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    best = c.compress(data) + c.flush()
    if zopfli:
        better = zopfli.compress(data, numiterations=30)[2:-4]
        best = min(best, better, key=len)
    return best


def pack_entry(entry):
    data, pitch = entry
    if not 0 < len(data) <= MOST:
        raise ValueError('an entry has %d bytes, but 1 to %d fit' % (len(data), MOST))
    tries = [(deflate(data), 0)]
    if pitch:
        tries.append((deflate(delta(data, pitch)), pitch))
    packed, pitch = min(tries, key=lambda t: len(t[0]))
    back = zlib.decompress(packed, -15)
    assert (undo_delta(back, pitch) if pitch else back) == data
    assert len(packed) < 65536
    return packed, pitch


def make_pack(entries):
    """Returns the pack and the packed size of each entry."""
    with multiprocessing.Pool() as pool:
        done = pool.map(pack_entry, entries, 1)
    at = struct.calcsize(ENTRY) * len(entries)
    directory = body = b''
    for (data, _), (packed, pitch) in zip(entries, done):
        directory += struct.pack(ENTRY, at + len(body), len(packed), len(data), pitch)
        body += packed + b'\0' * (len(packed) & 1)
    size = at + len(body) + struct.calcsize(TAIL)
    tail = struct.pack(TAIL, len(entries), 0, size, MAGIC)
    return directory + body + tail, [len(p) for p, _ in done]


def read_pack(data):
    """The unpacked entries of a pack at the end of `data`."""
    count, _, size, magic = struct.unpack(TAIL, data[-struct.calcsize(TAIL):])
    assert magic == MAGIC
    data = data[len(data) - size:]
    out = []
    for i in range(count):
        at, packed, size, pitch = struct.unpack_from(ENTRY, data, i * struct.calcsize(ENTRY))
        entry = zlib.decompress(data[at:at + packed], -15)
        assert len(entry) == size
        out.append(undo_delta(entry, pitch) if pitch else entry)
    return out


def write_pack(path, entries):
    pack, sizes = make_pack(entries)
    with open(path, 'wb') as f:
        f.write(pack)
    return sizes


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    names = [a.rsplit(':', 1) if a.rsplit(':', 1)[-1].isdigit() else [a, 0] for a in sys.argv[2:]]
    files = [(open(n, 'rb').read(), int(p)) for n, p in names]
    sizes = write_pack(sys.argv[1], files)
    for (n, _), (d, _), s in zip(names, files, sizes):
        print('%7d -> %6d  %s' % (len(d), s, n))
    print('%7d -> %6d' % (sum(len(d) for d, _ in files), sum(sizes)))
