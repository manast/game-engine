#!/usr/bin/env python3
"""Test aPLib decompressor variants against FM63B_RV.A2M block 0."""
import struct

data = open('build/bin/ASSETS/FM63B_RV.A2M', 'rb').read()
print(f'File size: {len(data)} bytes')

# Parse header
ident = data[0:10]
crc32_val = struct.unpack('<I', data[10:14])[0]
ffver = data[14]
patts = data[15]
b0len = struct.unpack('<I', data[16:20])[0]
b1len = [struct.unpack('<I', data[20+i*4:24+i*4])[0] for i in range(16)]

print(f'Ident: {ident}')
print(f'CRC32: 0x{crc32_val:08X}')
print(f'FFVer: {ffver}')
print(f'Patts: {patts} (= {patts+1} patterns)')
print(f'B0Len: {b0len}')
print(f'B1Len: {[l for l in b1len if l > 0]}')
print(f'Sum: 84 + {b0len} + {sum(b1len)} = {84 + b0len + sum(b1len)}')

b0_start = 84
b0_data = data[b0_start:b0_start+b0len]

print(f'\nBlock 0 first 32 bytes:')
for i in range(0, 32, 16):
    hex_str = ' '.join(f'{b:02x}' for b in b0_data[i:i+16])
    print(f'  {i:4d}: {hex_str}')

# Check potential size prefix
unc_le32 = struct.unpack('<I', b0_data[0:4])[0]
unc_le16 = struct.unpack('<H', b0_data[0:2])[0]
print(f'\nFirst LE32 of b0: {unc_le32} (0x{unc_le32:08X})')
print(f'First LE16 of b0: {unc_le16} (0x{unc_le16:04X})')


def apack_depack(src, max_out=65536, trace_from=-1):
    """Reference aPLib decompressor - MSB-first."""
    pos = 0
    out = bytearray()
    tag = 0
    bits_left = 0
    R0 = -1
    LWM = 0

    def getbit():
        nonlocal tag, bits_left, pos
        if bits_left == 0:
            if pos >= len(src):
                raise Exception(f"EOF reading tag at src_pos={pos}")
            tag = src[pos]
            pos += 1
            bits_left = 8
        bit = (tag >> 7) & 1
        tag = (tag << 1) & 0xFF
        bits_left -= 1
        return bit

    def getbyte():
        nonlocal pos
        if pos >= len(src):
            raise Exception(f"EOF reading byte at src_pos={pos}")
        b = src[pos]
        pos += 1
        return b

    def getgamma2():
        result = 1
        while True:
            result = (result << 1) | getbit()
            if not getbit():
                break
        return result

    # First byte is always a literal
    out.append(getbyte())

    done = False
    iterations = 0
    while not done and iterations < 500000:
        iterations += 1
        if len(out) >= max_out:
            break

        tr = (trace_from >= 0) and (len(out) >= trace_from)

        if getbit():
            if getbit():
                if getbit():
                    # 111: single byte match
                    offs = 0
                    for _ in range(4):
                        offs = (offs << 1) | getbit()
                    if tr:
                        print(f"  @{len(out)} 111: offs={offs}")
                    if offs != 0:
                        if len(out) < offs:
                            print(f"  FAIL: 111 offs={offs} > outlen={len(out)}")
                            return out, "111_underflow"
                        out.append(out[-offs])
                    else:
                        out.append(0x00)
                    LWM = 0
                else:
                    # 110: short match
                    b = getbyte()
                    if b == 0:
                        if tr:
                            print(f"  @{len(out)} 110: END MARKER")
                        done = True
                        break
                    length = 2 + (b & 1)
                    offs = b >> 1
                    if tr:
                        print(f"  @{len(out)} 110: byte=0x{b:02x} offs={offs} len={length}")
                    if len(out) < offs or offs == 0:
                        print(f"  FAIL: 110 offs={offs} outlen={len(out)}")
                        return out, "110_underflow"
                    R0 = offs
                    for _ in range(length):
                        out.append(out[-offs])
                    LWM = 1
            else:
                # 10: normal match
                offs = getgamma2()
                if tr:
                    print(f"  @{len(out)} 10: gamma2={offs} LWM={LWM} R0={R0}")

                if (LWM == 0) and (offs == 2):
                    offs = R0
                    length = getgamma2()
                    if tr:
                        print(f"    repeat: offs={offs} len={length}")
                else:
                    if LWM == 0:
                        offs -= 3
                    else:
                        offs -= 2
                    offs = (offs << 8) | getbyte()
                    length = getgamma2()

                    if offs >= 32000:
                        length += 1
                    if offs >= 1280:
                        length += 1
                    if offs < 128:
                        length += 2

                    R0 = offs
                    if tr:
                        print(f"    new: offs={offs} len={length}")

                if offs < 0 or (offs > 0 and len(out) < offs) or offs == 0:
                    print(f"  FAIL: 10 offs={offs} outlen={len(out)}")
                    return out, "10_underflow"

                for _ in range(length):
                    out.append(out[-offs])
                LWM = 1
        else:
            b = getbyte()
            if tr:
                c = chr(b) if 32 <= b < 127 else '.'
                print(f"  @{len(out)} literal: 0x{b:02x} '{c}'")
            out.append(b)
            LWM = 0

    return out, "ok" if done else "max_iter"


# Test 1: Standard decompression from start
print("\n=== Test 1: Standard aPLib on block 0 (trace from byte 80) ===")
result, reason = apack_depack(b0_data, 65536, trace_from=80)
print(f"Result: {len(result)} bytes, reason={reason}")
if len(result) > 0:
    printable = ''.join(chr(b) if 32 <= b < 127 else '.' for b in result[:120])
    print(f"Text: {printable}")

# Test 2: Skip first 4 bytes (potential size prefix)
print("\n=== Test 2: Skip 4 bytes of block 0 ===")
result2, reason2 = apack_depack(b0_data[4:], 65536, trace_from=80)
print(f"Result: {len(result2)} bytes, reason={reason2}")
if len(result2) > 0:
    printable = ''.join(chr(b) if 32 <= b < 127 else '.' for b in result2[:120])
    print(f"Text: {printable}")

# Test 3: Skip first 2 bytes
print("\n=== Test 3: Skip 2 bytes of block 0 ===")
result3, reason3 = apack_depack(b0_data[2:], 65536, trace_from=80)
print(f"Result: {len(result3)} bytes, reason={reason3}")
if len(result3) > 0:
    printable = ''.join(chr(b) if 32 <= b < 127 else '.' for b in result3[:120])
    print(f"Text: {printable}")

# Test 4: Try with LZSS/SIXPACK decompression instead of aPLib
# Maybe APACK in AT2 context is not aPLib at all?
# Check if there's a simpler LZ scheme
print("\n=== Test 4: Simple LZ test - check raw pattern ===")
# Look for repeated patterns in the compressed data to identify format
print("First 64 bytes of compressed data:")
for i in range(0, 64, 16):
    hex_str = ' '.join(f'{b:02x}' for b in b0_data[i:i+16])
    ascii_str = ''.join(chr(b) if 32 <= b < 127 else '.' for b in b0_data[i:i+16])
    print(f'  {i:4d}: {hex_str}  {ascii_str}')

# Test 5: Check if it's LZSS with different parameters
# AT2 v1-4 used no compression, v5-8 used LZSS, v9-11 uses "APACK"
# Maybe APACK is SIXPACK or another algorithm?
# Try running the reference aPLib Python library
print("\n=== Test 5: Try pip install aplib ===")
try:
    import aplib
    result5 = aplib.decompress(bytes(b0_data))
    print(f"aplib library: {len(result5)} bytes decompressed!")
    printable = ''.join(chr(b) if 32 <= b < 127 else '.' for b in result5.do[:120])
    print(f"Text: {printable}")
except ImportError:
    print("aplib not installed, trying reverend...")
    try:
        import subprocess
        subprocess.run(['pip3', 'install', 'aplib'], capture_output=True, timeout=30)
        import aplib
        result5 = aplib.decompress(bytes(b0_data))
        print(f"aplib library: {len(result5)} bytes decompressed!")
    except Exception as e:
        print(f"Could not install/use aplib: {e}")
