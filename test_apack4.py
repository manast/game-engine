#!/usr/bin/env python3
"""Full trace of ALL aPLib commands to find alignment issue."""
import struct

data = open('build/bin/ASSETS/FM63B_RV.A2M', 'rb').read()
b0_data = data[84:84+661]

class BitReader:
    def __init__(self, src):
        self.src = src
        self.pos = 0
        self.tag = 0
        self.bits_left = 0
        self.total_bits = 0

    def getbit(self):
        if self.bits_left == 0:
            self.tag = self.src[self.pos]
            self.pos += 1
            self.bits_left = 8
        bit = (self.tag >> 7) & 1
        self.tag = (self.tag << 1) & 0xFF
        self.bits_left -= 1
        self.total_bits += 1
        return bit

    def getbyte(self):
        b = self.src[self.pos]
        self.pos += 1
        return b

    def getgamma2(self):
        result = 1
        bits = []
        while True:
            d = self.getbit()
            result = (result << 1) | d
            bits.append(f'd{d}')
            c = self.getbit()
            bits.append(f'c{c}')
            if not c:
                break
        return result, ''.join(bits)


def trace_all(src, max_out=100):
    br = BitReader(src)
    out = bytearray()
    R0 = -1
    LWM = 0

    first = br.getbyte()
    out.append(first)
    print(f"[0] literal: 0x{first:02x}")

    cmd_num = 0
    for _ in range(500000):
        if len(out) >= max_out:
            print(f"Reached max_out={max_out}")
            break

        out_pos = len(out)
        src_before = br.pos
        bits_before = br.total_bits

        b1 = br.getbit()
        if b1:
            b2 = br.getbit()
            if b2:
                b3 = br.getbit()
                if b3:
                    # 111
                    offs = 0
                    for _ in range(4):
                        offs = (offs << 1) | br.getbit()
                    #
                    if offs != 0:
                        if len(out) < offs:
                            print(f"[{out_pos}] 111: offs={offs} FAIL (outlen={len(out)})")
                            return out
                        out.append(out[-offs])
                        c = chr(out[-1]) if 32<=out[-1]<127 else '.'
                        print(f"[{out_pos}] 111: offs={offs} → 0x{out[-1]:02x}'{c}'  src={src_before} LWM={LWM}")
                    else:
                        out.append(0x00)
                        print(f"[{out_pos}] 111: offs=0 → 0x00  src={src_before} LWM={LWM}")
                    LWM = 0
                else:
                    # 110
                    b = br.getbyte()
                    if b == 0:
                        print(f"[{out_pos}] 110: END  src={src_before}")
                        return out
                    length = 2 + (b & 1)
                    offs = b >> 1
                    if len(out) < offs or offs == 0:
                        print(f"[{out_pos}] 110: byte=0x{b:02x} offs={offs} FAIL  src={src_before}")
                        return out
                    content = bytes(out[-offs:]) if offs <= 16 else b'...'
                    R0 = offs
                    for _ in range(length):
                        out.append(out[-offs])
                    added = out[out_pos:out_pos+length]
                    ascii_added = ''.join(chr(x) if 32<=x<127 else '.' for x in added)
                    print(f"[{out_pos}] 110: byte=0x{b:02x} offs={offs} len={length} → '{ascii_added}'  src={src_before}")
                    LWM = 1
            else:
                # 10
                offs, gamma_bits = br.getgamma2()
                if (LWM == 0) and (offs == 2):
                    old_offs = R0
                    length, len_bits = br.getgamma2()
                    if old_offs <= 0 or (old_offs > 0 and len(out) < old_offs):
                        print(f"[{out_pos}] 10: REPEAT offs={old_offs} FAIL  src={src_before}")
                        return out
                    for _ in range(length):
                        out.append(out[-old_offs])
                    added = out[out_pos:out_pos+length]
                    ascii_added = ''.join(chr(x) if 32<=x<127 else '.' for x in added[:20])
                    print(f"[{out_pos}] 10: REPEAT gamma={offs}({gamma_bits}) offs={old_offs} len={length}({len_bits}) → '{ascii_added}'  src={src_before} LWM={LWM}")
                    LWM = 1
                else:
                    if LWM == 0:
                        hi = offs - 3
                    else:
                        hi = offs - 2
                    lo = br.getbyte()
                    final_offs = (hi << 8) | lo
                    length, len_bits = br.getgamma2()

                    if final_offs >= 32000: length += 1
                    if final_offs >= 1280: length += 1
                    if final_offs < 128: length += 2

                    R0 = final_offs

                    if final_offs <= 0 or (final_offs > 0 and len(out) < final_offs):
                        print(f"[{out_pos}] 10: gamma={offs}({gamma_bits}) LWM={LWM} hi={hi} lo=0x{lo:02x} offs={final_offs} len={length} FAIL (outlen={len(out)})  src={src_before}")
                        return out

                    for _ in range(length):
                        out.append(out[-final_offs])
                    added = out[out_pos:out_pos+min(length, 20)]
                    ascii_added = ''.join(chr(x) if 32<=x<127 else '.' for x in added)
                    print(f"[{out_pos}] 10: gamma={offs}({gamma_bits}) LWM={LWM} hi={hi} lo=0x{lo:02x} offs={final_offs} len={length}({len_bits}) → '{ascii_added}'  src={src_before} LWM_was={LWM}")
                    LWM = 1
        else:
            b = br.getbyte()
            c = chr(b) if 32<=b<127 else '.'
            out.append(b)
            print(f"[{out_pos}] literal: 0x{b:02x} '{c}'  src={src_before}")
            LWM = 0

    return out


print("=== Full command trace ===")
result = trace_all(b0_data, max_out=120)
print(f"\nTotal output: {len(result)} bytes")
print(f"Hex: {result.hex()}")
