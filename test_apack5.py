#!/usr/bin/env python3
"""Test hypothesis: AT2 APACK always subtracts 3 from gamma2 (ignores LWM)."""
import struct

data = open('build/bin/ASSETS/FM63B_RV.A2M', 'rb').read()
b0_data = data[84:84+661]
b1_data = data[84+661:]

class BitReader:
    def __init__(self, src):
        self.src = src
        self.pos = 0
        self.tag = 0
        self.bits_left = 0

    def getbit(self):
        if self.bits_left == 0:
            if self.pos >= len(self.src):
                raise Exception("EOF")
            self.tag = self.src[self.pos]
            self.pos += 1
            self.bits_left = 8
        bit = (self.tag >> 7) & 1
        self.tag = (self.tag << 1) & 0xFF
        self.bits_left -= 1
        return bit

    def getbyte(self):
        if self.pos >= len(self.src):
            raise Exception("EOF")
        b = self.src[self.pos]
        self.pos += 1
        return b

    def getgamma2(self):
        result = 1
        while True:
            result = (result << 1) | self.getbit()
            if not self.getbit():
                break
        return result


def apack_always3(src, max_out=65536):
    """aPLib variant: always subtract 3 from gamma2 offset (ignore LWM)."""
    br = BitReader(src)
    out = bytearray()
    R0 = -1
    LWM = 0

    out.append(br.getbyte())

    for _ in range(1000000):
        if len(out) >= max_out:
            return out, "max_out"

        if br.getbit():
            if br.getbit():
                if br.getbit():
                    # 111
                    offs = 0
                    for _ in range(4):
                        offs = (offs << 1) | br.getbit()
                    if offs != 0:
                        if len(out) < offs:
                            return out, f"111_fail_offs={offs}"
                        out.append(out[-offs])
                    else:
                        out.append(0x00)
                    LWM = 0
                else:
                    # 110
                    b = br.getbyte()
                    if b == 0:
                        return out, "done"
                    length = 2 + (b & 1)
                    offs = b >> 1
                    if len(out) < offs or offs == 0:
                        return out, f"110_fail_offs={offs}"
                    R0 = offs
                    for _ in range(length):
                        out.append(out[-offs])
                    LWM = 1
            else:
                # 10
                offs = br.getgamma2()

                if (LWM == 0) and (offs == 2):
                    offs = R0
                    length = br.getgamma2()
                else:
                    # ALWAYS subtract 3, regardless of LWM
                    offs -= 3
                    offs = (offs << 8) | br.getbyte()
                    length = br.getgamma2()

                    if offs >= 32000: length += 1
                    if offs >= 1280: length += 1
                    if offs < 128: length += 2

                    R0 = offs

                if offs < 0 or (offs > 0 and len(out) < offs) or offs == 0:
                    return out, f"10_fail_offs={offs}_outlen={len(out)}"

                for _ in range(length):
                    out.append(out[-offs])
                LWM = 1
        else:
            out.append(br.getbyte())
            LWM = 0

    return out, "max_iter"


# Test block 0 (songdata)
print("=== Block 0 (songdata) - always subtract 3 ===")
result, reason = apack_always3(b0_data, 65536)
print(f"Decompressed: {len(result)} bytes, reason={reason}")

if len(result) >= 86:
    # Show first few fields
    printable = ''.join(chr(b) if 32 <= b < 127 else '.' for b in result[:200])
    print(f"First 200 chars: {printable}")
    
    # Parse as AT2 songdata (Pascal string[42] fields)
    def read_pascal_str(data, pos, max_len=42):
        length = data[pos]
        if length > max_len:
            length = max_len
        s = ''.join(chr(b) if 32 <= b < 127 else '.' for b in data[pos+1:pos+1+length])
        return s, pos + max_len + 1
    
    if len(result) > 86:
        song_name, pos = read_pascal_str(result, 0)
        print(f"Song name: '{song_name}'")
        composer, pos = read_pascal_str(result, 43)
        print(f"Composer: '{composer}'")
        
        # Try reading instrument names (starting at position 86)
        if len(result) > 200:
            for i in range(5):
                offset = 86 + i * 43
                if offset + 43 <= len(result):
                    name, _ = read_pascal_str(result, offset)
                    if name.strip('.') or True:
                        print(f"Instr name[{i+1}]: '{name}'")

print(f"\nHex of first 128 bytes:")
for i in range(0, min(128, len(result)), 16):
    hex_str = ' '.join(f'{b:02x}' for b in result[i:i+16])
    ascii_str = ''.join(chr(b) if 32 <= b < 127 else '.' for b in result[i:i+16])
    print(f"  {i:4d}: {hex_str}  {ascii_str}")

# Test block 1 (patterns)
print(f"\n=== Block 1 (patterns) - always subtract 3 ===")
result1, reason1 = apack_always3(b1_data, 65536)
print(f"Decompressed: {len(result1)} bytes, reason={reason1}")
if len(result1) > 0:
    print(f"Hex of first 64 bytes:")
    for i in range(0, min(64, len(result1)), 16):
        hex_str = ' '.join(f'{b:02x}' for b in result1[i:i+16])
        print(f"  {i:4d}: {hex_str}")

# Also try standard aPLib for block 1
def apack_standard(src, max_out=65536):
    """Standard aPLib."""
    br = BitReader(src)
    out = bytearray()
    R0 = -1
    LWM = 0
    out.append(br.getbyte())
    for _ in range(1000000):
        if len(out) >= max_out: return out, "max_out"
        if br.getbit():
            if br.getbit():
                if br.getbit():
                    offs = 0
                    for _ in range(4):
                        offs = (offs << 1) | br.getbit()
                    if offs != 0:
                        if len(out) < offs: return out, f"111_fail"
                        out.append(out[-offs])
                    else: out.append(0x00)
                    LWM = 0
                else:
                    b = br.getbyte()
                    if b == 0: return out, "done"
                    length = 2 + (b & 1); offs = b >> 1
                    if len(out) < offs or offs == 0: return out, f"110_fail"
                    R0 = offs
                    for _ in range(length): out.append(out[-offs])
                    LWM = 1
            else:
                offs = br.getgamma2()
                if (LWM == 0) and (offs == 2):
                    offs = R0; length = br.getgamma2()
                else:
                    if LWM == 0: offs -= 3
                    else: offs -= 2
                    offs = (offs << 8) | br.getbyte()
                    length = br.getgamma2()
                    if offs >= 32000: length += 1
                    if offs >= 1280: length += 1
                    if offs < 128: length += 2
                    R0 = offs
                if offs < 0 or (offs > 0 and len(out) < offs) or offs == 0:
                    return out, f"10_fail_offs={offs}"
                for _ in range(length): out.append(out[-offs])
                LWM = 1
        else:
            out.append(br.getbyte())
            LWM = 0
    return out, "max_iter"

print(f"\n=== Block 1 with standard aPLib ===")
result1s, reason1s = apack_standard(b1_data, 65536)
print(f"Standard: {len(result1s)} bytes, reason={reason1s}")

# Now test with higher limits to find natural termination
print(f"\n=== Natural termination sizes ===")
r0big, s0big = apack_always3(b0_data, 200000)
print(f"Block 0: {len(r0big)} bytes, status={s0big}")
r1big, s1big = apack_always3(b1_data, 200000)
print(f"Block 1: {len(r1big)} bytes, status={s1big}")
