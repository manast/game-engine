#!/usr/bin/env python3
"""Bit-level trace of aPLib decompression to find alignment issue."""
import struct

data = open('build/bin/ASSETS/FM63B_RV.A2M', 'rb').read()
b0_data = data[84:84+661]

class BitTracer:
    def __init__(self, src):
        self.src = src
        self.pos = 0
        self.tag = 0
        self.bits_left = 0
        self.total_bits_read = 0

    def getbit(self):
        if self.bits_left == 0:
            self.tag = self.src[self.pos]
            self.pos += 1
            self.bits_left = 8
        bit = (self.tag >> 7) & 1
        self.tag = (self.tag << 1) & 0xFF
        self.bits_left -= 1
        self.total_bits_read += 1
        return bit

    def getbyte(self):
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

    def state(self):
        return f"src_pos={self.pos} bits_left={self.bits_left} tag=0x{self.tag:02x} total_bits={self.total_bits_read}"


def depack_traced(src, trace_from=75):
    bt = BitTracer(src)
    out = bytearray()
    R0 = -1
    LWM = 0

    out.append(bt.getbyte())

    for _ in range(500000):
        tr = len(out) >= trace_from
        if tr:
            print(f"\n--- out={len(out)} {bt.state()} LWM={LWM} R0={R0} ---")

        b1 = bt.getbit()
        if tr:
            print(f"  cmd bit1={b1}", end="")

        if b1:
            b2 = bt.getbit()
            if tr:
                print(f" bit2={b2}", end="")
            if b2:
                b3 = bt.getbit()
                if tr:
                    print(f" bit3={b3}")
                if b3:
                    # 111
                    offs = 0
                    bits_str = ""
                    for _ in range(4):
                        b = bt.getbit()
                        offs = (offs << 1) | b
                        bits_str += str(b)
                    if tr:
                        print(f"  111: offset bits={bits_str} offs={offs}")
                    if offs != 0:
                        if len(out) < offs:
                            print(f"  FAIL: 111 offs={offs} > outlen={len(out)}")
                            return out
                        out.append(out[-offs])
                    else:
                        out.append(0x00)
                    LWM = 0
                else:
                    # 110
                    b = bt.getbyte()
                    if tr:
                        print(f"  110: byte=0x{b:02x}", end="")
                    if b == 0:
                        if tr:
                            print(" END")
                        return out
                    length = 2 + (b & 1)
                    offs = b >> 1
                    if tr:
                        print(f" offs={offs} len={length}")
                    if len(out) < offs or offs == 0:
                        print(f"  FAIL: 110 offs={offs} outlen={len(out)}")
                        return out
                    R0 = offs
                    for _ in range(length):
                        out.append(out[-offs])
                    LWM = 1
            else:
                if tr:
                    print()
                # 10
                pre_state = bt.state()
                offs = bt.getgamma2()
                if tr:
                    print(f"  10: gamma2={offs} (from {pre_state})")
                    print(f"  10: now {bt.state()}")

                if (LWM == 0) and (offs == 2):
                    offs = R0
                    length = bt.getgamma2()
                    if tr:
                        print(f"    repeat: offs={offs} len={length}")
                else:
                    if LWM == 0:
                        offs -= 3
                    else:
                        offs -= 2
                    hi = offs
                    lo = bt.getbyte()
                    offs = (hi << 8) | lo
                    if tr:
                        print(f"    hi={hi} lo=0x{lo:02x}={lo} → offs={offs}")

                    pre_len = bt.state()
                    length = bt.getgamma2()
                    if tr:
                        print(f"    len gamma2={length} (from {pre_len})")

                    if offs >= 32000:
                        length += 1
                    if offs >= 1280:
                        length += 1
                    if offs < 128:
                        length += 2

                    R0 = offs
                    if tr:
                        print(f"    final: offs={offs} len={length}")

                if offs < 0 or (offs > 0 and len(out) < offs) or offs == 0:
                    print(f"  FAIL: 10 offs={offs} outlen={len(out)}")
                    # Show what bytes are at the source around this point
                    p = bt.pos
                    print(f"  Source bytes around pos {p}:")
                    start = max(0, p - 8)
                    hex_str = ' '.join(f'{src[i]:02x}' for i in range(start, min(len(src), p + 8)))
                    print(f"    {hex_str}")
                    print(f"    {'   ' * (p - start)}^^")
                    return out

                for _ in range(length):
                    out.append(out[-offs])
                LWM = 1
        else:
            if tr:
                print()
            b = bt.getbyte()
            if tr:
                c = chr(b) if 32 <= b < 127 else '.'
                print(f"  literal: 0x{b:02x} '{c}'")
            out.append(b)
            LWM = 0

    return out


print("=== Bit-level trace ===")
result = depack_traced(b0_data, trace_from=75)
print(f"\nTotal: {len(result)} bytes")

# Show the output bytes near the failure
print(f"\nOutput bytes 75-87:")
for i in range(75, min(len(result), 90)):
    c = chr(result[i]) if 32 <= result[i] < 127 else '.'
    print(f"  [{i}] = 0x{result[i]:02x} '{c}'")

# Now let's try: what if we're off by one bit?
# At the failure point, the gamma2 reads 3 but should be 2
# This means the first data bit was 1 but should be 0
# Let's check: if we skipped one extra bit before the 10 command,
# would the gamma2 become 2?
print("\n\n=== Alternative: What if 111 command also sets LWM=1? ===")

def depack_alt(src, lwm_111=1, trace_from=80):
    bt = BitTracer(src)
    out = bytearray()
    R0 = -1
    LWM = 0

    out.append(bt.getbyte())

    for _ in range(500000):
        tr = len(out) >= trace_from

        b1 = bt.getbit()
        if b1:
            b2 = bt.getbit()
            if b2:
                b3 = bt.getbit()
                if b3:
                    # 111
                    offs = 0
                    for _ in range(4):
                        offs = (offs << 1) | bt.getbit()
                    if offs != 0:
                        if len(out) < offs:
                            if tr: print(f"  @{len(out)} FAIL 111 offs={offs}")
                            return out
                        out.append(out[-offs])
                    else:
                        out.append(0x00)
                    LWM = lwm_111  # KEY DIFFERENCE
                else:
                    # 110
                    b = bt.getbyte()
                    if b == 0:
                        return out
                    length = 2 + (b & 1)
                    offs = b >> 1
                    if len(out) < offs or offs == 0:
                        if tr: print(f"  @{len(out)} FAIL 110 offs={offs}")
                        return out
                    R0 = offs
                    for _ in range(length):
                        out.append(out[-offs])
                    LWM = 1
            else:
                # 10
                offs = bt.getgamma2()
                if tr:
                    print(f"  @{len(out)} 10: gamma2={offs} LWM={LWM} R0={R0}")
                if (LWM == 0) and (offs == 2):
                    offs = R0
                    length = bt.getgamma2()
                else:
                    if LWM == 0:
                        offs -= 3
                    else:
                        offs -= 2
                    offs = (offs << 8) | bt.getbyte()
                    length = bt.getgamma2()
                    if offs >= 32000: length += 1
                    if offs >= 1280: length += 1
                    if offs < 128: length += 2
                    R0 = offs
                    if tr:
                        print(f"    → offs={offs} len={length}")

                if offs < 0 or (offs > 0 and len(out) < offs) or offs == 0:
                    if tr: print(f"  @{len(out)} FAIL 10 offs={offs}")
                    return out

                for _ in range(length):
                    out.append(out[-offs])
                LWM = 1
        else:
            out.append(bt.getbyte())
            LWM = 0

    return out

result_alt = depack_alt(b0_data, lwm_111=1, trace_from=80)
print(f"LWM=1 after 111: {len(result_alt)} bytes")
if len(result_alt) > 87:
    printable = ''.join(chr(b) if 32 <= b < 127 else '.' for b in result_alt[:200])
    print(f"Text: {printable}")


# Also: what if the 111 zero case writes 0 but does NOT set LWM=0?
result_alt2 = depack_alt(b0_data, lwm_111=0, trace_from=80)
print(f"LWM=0 after 111 (standard): {len(result_alt2)} bytes")


# Try: what if 'offs < 128: length += 2' should be 'offs < 256: length += 2'?
# Or no length adjustment at all?
print("\n=== Test: different length adjustments ===")

def depack_noadj(src, trace_from=-1):
    bt = BitTracer(src)
    out = bytearray()
    R0 = -1
    LWM = 0

    out.append(bt.getbyte())

    for _ in range(500000):
        b1 = bt.getbit()
        if b1:
            b2 = bt.getbit()
            if b2:
                b3 = bt.getbit()
                if b3:
                    offs = 0
                    for _ in range(4):
                        offs = (offs << 1) | bt.getbit()
                    if offs != 0:
                        if len(out) < offs: return out
                        out.append(out[-offs])
                    else:
                        out.append(0x00)
                    LWM = 0
                else:
                    b = bt.getbyte()
                    if b == 0: return out
                    length = 2 + (b & 1)
                    offs = b >> 1
                    if len(out) < offs or offs == 0: return out
                    R0 = offs
                    for _ in range(length):
                        out.append(out[-offs])
                    LWM = 1
            else:
                offs = bt.getgamma2()
                if (LWM == 0) and (offs == 2):
                    offs = R0
                    length = bt.getgamma2()
                else:
                    if LWM == 0: offs -= 3
                    else: offs -= 2
                    offs = (offs << 8) | bt.getbyte()
                    length = bt.getgamma2()
                    # NO length adjustments
                    R0 = offs
                if offs < 0 or (offs > 0 and len(out) < offs) or offs == 0: return out
                for _ in range(length):
                    out.append(out[-offs])
                LWM = 1
        else:
            out.append(bt.getbyte())
            LWM = 0
    return out

result_noadj = depack_noadj(b0_data)
print(f"No length adjustment: {len(result_noadj)} bytes")
