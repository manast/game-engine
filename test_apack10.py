#!/usr/bin/env python3
"""Test LWM variants: '10 doesn't set LWM=1' vs 'always -3'."""
import struct

data = open('build/bin/ASSETS/FM63B_RV.A2M', 'rb').read()
b0_data = data[84:84+661]
b1_data = data[84+661:]

class BR:
    def __init__(self, src):
        self.src = src; self.pos = 0; self.tag = 0; self.bl = 0
    def getbit(self):
        if self.bl == 0:
            if self.pos >= len(self.src): raise EOFError()
            self.tag = self.src[self.pos]; self.pos += 1; self.bl = 8
        bit = (self.tag >> 7) & 1
        self.tag = (self.tag << 1) & 0xFF; self.bl -= 1
        return bit
    def getbyte(self):
        if self.pos >= len(self.src): raise EOFError()
        b = self.src[self.pos]; self.pos += 1; return b
    def getgamma2(self):
        r = 1
        while True:
            r = (r << 1) | self.getbit()
            if not self.getbit(): break
        return r

def apack_variant(src, max_out, lwm_after_10=True, always_sub3=False, label=""):
    """Test different aPLib LWM/subtraction variants."""
    br = BR(src); out = bytearray(); R0 = -1; LWM = 0
    out.append(br.getbyte())
    fail_reason = "ok"
    for _ in range(50000000):
        if len(out) >= max_out:
            fail_reason = f"max_out={max_out}"
            break
        try:
            if br.getbit():
                if br.getbit():
                    if br.getbit():
                        o = 0
                        for _ in range(4): o = (o << 1) | br.getbit()
                        if o:
                            if len(out) < o:
                                fail_reason = f"111_underflow_{o}"
                                break
                            out.append(out[-o])
                        else: out.append(0)
                        LWM = 0
                    else:
                        b = br.getbyte()
                        if b == 0:
                            fail_reason = "end_marker"
                            break
                        l = 2 + (b & 1); o = b >> 1
                        if len(out) < o or o == 0:
                            fail_reason = f"110_underflow_{o}"
                            break
                        R0 = o
                        for _ in range(l): out.append(out[-o])
                        LWM = 1  # 110 always sets LWM=1
                else:
                    o = br.getgamma2()
                    if (LWM == 0) and (o == 2):
                        o = R0; l = br.getgamma2()
                    else:
                        if always_sub3:
                            o -= 3
                        else:
                            o -= 3 if LWM == 0 else 2
                        o = (o << 8) | br.getbyte()
                        l = br.getgamma2()
                        if o >= 32000: l += 1
                        if o >= 1280: l += 1
                        if o < 128: l += 2
                        R0 = o
                    if o <= 0 or len(out) < o:
                        fail_reason = f"10_underflow_{o}"
                        break
                    for _ in range(l): out.append(out[-o])
                    if lwm_after_10:
                        LWM = 1
                    # else: LWM unchanged (stays whatever it was)
            else:
                out.append(br.getbyte()); LWM = 0
        except EOFError:
            fail_reason = "eof"
            break
    return out, br.pos, fail_reason

# Test all variants
variants = [
    ("Standard aPLib",           True,  False),
    ("Always -3",                True,  True),
    ("10 no LWM",                False, False),
    ("10 no LWM + always -3",   False, True),
]

for label, lwm10, always3 in variants:
    r0, sp0, reason0 = apack_variant(b0_data, 300000, lwm10, always3)
    r1, sp1, reason1 = apack_variant(b1_data, 300000, lwm10, always3)
    print(f"{label:30s}: B0={len(r0):7d} [{reason0:20s}] src={sp0:3d}/{len(b0_data)}")
    print(f"{'':30s}  B1={len(r1):7d} [{reason1:20s}] src={sp1:3d}/{len(b1_data)}")
    
    # If block 0 is large enough, try to find pattern_order
    if len(r0) > 16000:
        # Check at various offsets for tempo/speed
        found = False
        for test_off in range(16000, min(len(r0)-10, 220000), 1):
            t = r0[test_off]
            s = r0[test_off+1]
            pl = struct.unpack('<H', bytes(r0[test_off+3:test_off+5]))[0]
            nt = r0[test_off+5]
            if 30 <= t <= 200 and 1 <= s <= 15 and pl in [32, 64, 128, 256] and 6 <= nt <= 20:
                # Check pattern order before
                po_off = test_off - 128
                if po_off >= 0:
                    po = r0[po_off:test_off]
                    nz = sum(1 for b in po if 0 < b < 128)
                    if nz >= 2:
                        first_zero = next((i for i, b in enumerate(po) if b == 0), 128)
                        print(f"  FOUND flags at {test_off}: T={t} S={s} PL={pl} NT={nt}")
                        print(f"  PO at {po_off}: {list(po[:min(first_zero+2, 20)])}")
                        found = True
                        break
        if not found:
            print(f"  No tempo/speed found in decompressed data")
    print()
