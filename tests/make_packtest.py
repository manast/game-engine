"""Writes PACKTEST.PAK and PACKTEST.SUM for demos/benchmark/src/test_pack.c:

    python3 tests/make_packtest.py DIRECTORY

Then run PACKTEST.EXE there. Beside Skipstone's data there are entries that make
the unpacker use all kinds of blocks, codes and distances.
"""
import os, random, struct, sys, zlib
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'tools'))
import pack_assets

rnd = random.Random(1)
noise = lambda n: bytes(rnd.randrange(256) for _ in range(n))
row = noise(300)
sky = b''.join(bytes((60 + y // 8 + (x * 7 + y * 5) % 3 + rnd.randrange(2)) for x in range(128))
               for y in range(500))
block = noise(400)
entries = [
    (sky, 128),
    (b'x', 0), (b'xyz' * 2, 0), (bytes(65520), 0), (b'ab' * 32760, 0), (b'abc' * 9, 1),
    (noise(3001), 0), (noise(65520), 0),                                  # stored blocks
    (block + bytes(32768 - 400) + block + noise(33), 0),                  # the longest distance
    (bytes(min(255, int(rnd.expovariate(.03))) for _ in range(60000)), 0),  # codes of all lengths
    (b''.join(bytes([i]) * (1 << min(i, 13)) for i in range(17)), 0),       # and very long ones
    (b''.join(row[rnd.randrange(200):][:rnd.randrange(3, 100)] for _ in range(1200)), 0),
    (b'The quick brown fox. ' * 5, 0),
]
skew = b''.join(bytes([i]) * n for i, n in enumerate([1, 1, 2, 3, 5, 8, 13, 21, 34, 55, 89, 144, 233, 377,
                610, 987, 1597, 2584, 4181, 6765, 10946]))
entries.append((bytes(rnd.sample(skew, len(skew))), 0))                   # Fibonacci: 15 bits
data = os.path.join(HERE, '..', 'games', 'skipstone', 'data')
for top, _, names in sorted(os.walk(data)):
    for n in sorted(names):
        d = open(os.path.join(top, n), 'rb').read()
        if 5000 < len(d) <= 65520 and len(entries) < 60:
            entries.append((d, 1 if n.endswith('.pcm') else 128))


def total(d):
    n = len(d)
    for b in d:
        n = (n * 33 + b) & 0xFFFFFFFF
    return n


planar = b''.join(sky[y:y + 128][p::4] for y in range(0, len(sky), 128) for p in range(4))
sizes = pack_assets.write_pack(os.path.join(sys.argv[1], 'PACKTEST.PAK'), entries)
with open(os.path.join(sys.argv[1], 'PACKTEST.SUM'), 'wb') as f:
    f.write(struct.pack('<%dI' % (len(entries) + 1), *[total(d) for d, _ in entries], total(planar)))
print(len(entries), 'entries,', sum(len(d) for d, _ in entries), '->', sum(sizes), 'bytes')
