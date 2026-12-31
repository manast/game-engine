"""Makes the image of a 1.44 MB diskette with some files:

    python3 tools/make_floppy.py OUT.IMG FILE ...

Each file is in one piece, in the order given. Put the program first: packs
(engine/include/retro/pack.h) are read fastest there. It is a data disk, so
start the computer from another one. Write it to a real diskette with, for
example, `dd if=OUT.IMG of=/dev/fd0`, or use it in DOSBox:

    imgmount a OUT.IMG -t floppy
"""
import os, struct, sys, time

SECTORS, FAT, ROOT = 2880, 9, 224       # sectors, per FAT, directory entries
FREE = (SECTORS - 33) * 512
MESSAGE = b'This diskette does not start DOS. Insert another one and press a key.\r\n\0'


def boot_sector():
    code = bytes.fromhex('31c08ed88ed0bc007cbe'
                         '5a7c'                      # mov si, message
                         'fcac84c07409b40ebb0700cd10ebf2'
                         '30e4cd16cd19')             # wait for a key, start again
    s = b'\xeb\x3c\x90' + b'MSDOS5.0' + struct.pack(
        '<HBHBHHBHHHII', 512, 1, 1, 2, ROOT, SECTORS, 0xF0, FAT, 18, 2, 0, 0)
    s += struct.pack('<BBBI', 0, 0, 0x29, 0x14400144) + b'NO NAME    ' + b'FAT12   '
    s += code
    assert len(s) <= 0x5A + 64
    at = 0x3E + len(code)
    s = s.replace(b'\xbe\x5a\x7c', b'\xbe' + struct.pack('<H', 0x7C00 + at)) + MESSAGE
    return s.ljust(510, b'\0') + b'\x55\xaa'


def make_image(files):
    """files: (name, bytes) pairs."""
    fat = [0xFF0, 0xFFF]
    root = data = b''
    now = time.localtime()
    stamp = struct.pack('<HH', now.tm_hour << 11 | now.tm_min << 5,
                        (now.tm_year - 1980) << 9 | now.tm_mon << 5 | now.tm_mday)
    for name, content in files:
        stem, _, ext = name.upper().partition('.')
        if not 0 < len(stem) <= 8 or len(ext) > 3:
            raise SystemExit(f'{name} is not a DOS name')
        n = (len(content) + 511) // 512
        first = len(fat) if n else 0
        fat += [len(fat) + i + 1 for i in range(n - 1)] + [0xFFF] * bool(n)
        root += (stem.ljust(8) + ext.ljust(3)).encode() + b'\x20' + bytes(10) + stamp
        root += struct.pack('<HI', first, len(content))
        data += content.ljust(n * 512, b'\0')
    if len(data) > FREE or len(files) > ROOT:
        raise SystemExit(f'{len(data)} bytes do not fit, a diskette has {FREE}')
    fat += [0] * (len(fat) & 1)
    table = b''.join((a | b << 12).to_bytes(3, 'little') for a, b in zip(fat[::2], fat[1::2]))
    table = table.ljust(FAT * 512, b'\0')
    image = boot_sector() + table * 2 + root.ljust(ROOT * 32, b'\0') + data
    return image.ljust(SECTORS * 512, b'\0')


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    files = []
    for path in sys.argv[2:]:
        with open(path, 'rb') as f:
            files.append((os.path.basename(path), f.read()))
    with open(sys.argv[1], 'wb') as f:
        f.write(make_image(files))
    used = sum((len(c) + 511) // 512 * 512 for _, c in files)
    print(f'{used} of {FREE} bytes used, {FREE - used} left')
