#!/usr/bin/env python3
"""Find B0 natural termination with '10 no LWM + always -3'."""
import struct

data = open('build/bin/ASSETS/FM63B_RV.A2M', 'rb').read()
b0_data = data[84:84+661]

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

def apack_at2(src, max_out):
    """AT2 APACK: MSB-first, always -3, 10 doesn't set LWM."""
    br = BR(src); out = bytearray(); R0 = -1; LWM = 0
    out.append(br.getbyte())
    for _ in range(50000000):
        if len(out) >= max_out: return out, br.pos, "max_out"
        try:
            if br.getbit():
                if br.getbit():
                    if br.getbit():
                        o = 0
                        for _ in range(4): o = (o << 1) | br.getbit()
                        if o:
                            if len(out) < o: return out, br.pos, f"111_fail_{o}"
                            out.append(out[-o])
                        else: out.append(0)
                        LWM = 0
                    else:
                        b = br.getbyte()
                        if b == 0: return out, br.pos, "end_marker"
                        l = 2 + (b & 1); o = b >> 1
                        if len(out) < o or o == 0: return out, br.pos, f"110_fail_{o}"
                        R0 = o
                        for _ in range(l): out.append(out[-o])
                        LWM = 1
                else:
                    o = br.getgamma2()
                    if (LWM == 0) and (o == 2):
                        o = R0; l = br.getgamma2()
                    else:
                        o -= 3  # ALWAYS -3
                        o = (o << 8) | br.getbyte()
                        l = br.getgamma2()
                        if o >= 32000: l += 1
                        if o >= 1280: l += 1
                        if o < 128: l += 2
                        R0 = o
                    if o <= 0 or len(out) < o: return out, br.pos, f"10_fail_{o}"
                    for _ in range(l): out.append(out[-o])
                    # LWM NOT set to 1 after "10" command
            else:
                out.append(br.getbyte()); LWM = 0
        except EOFError:
            return out, br.pos, "eof"
    return out, br.pos, "max_iter"

# Try with large max_out
r0, sp0, reason0 = apack_at2(b0_data, 500000)
print(f"B0: {len(r0)} bytes, src={sp0}/{len(b0_data)}, reason={reason0}")

if reason0 == "end_marker":
    print("Block 0 has natural end!")
    
    # Check expected songdata size
    expected_sizes = {
        "no_macros": 43 + 43 + 255*43 + 255*14 + 255*6 + 128 + 29,
        "with_macros_255": 43 + 43 + 255*43 + 255*14 + 255*6 + 3*255*259 + 128 + 29,
        "with_macros_128": 43 + 43 + 255*43 + 255*14 + 255*6 + 3*255*132 + 128 + 29,
    }
    for name, size in expected_sizes.items():
        match = "MATCH" if size == len(r0) else ""
        diff = len(r0) - size
        print(f"  {name}: {size} (diff={diff}) {match}")

    # Find pattern_order by brute force
    for off in range(len(r0) - 158, max(0, len(r0) - 300), -1):
        t = r0[off + 128]
        s = r0[off + 129]
        pl = struct.unpack('<H', bytes(r0[off+131:off+133]))[0]
        nt = r0[off + 133]
        ms = struct.unpack('<H', bytes(r0[off+134:off+136]))[0]
        if (30 <= t <= 200 and 1 <= s <= 15 and 
            pl in [32, 64, 128, 256] and 6 <= nt <= 20 and ms <= 20):
            po = list(r0[off:off+128])
            nz = sum(1 for b in po if 0 < b < 128)
            if nz >= 2:
                first_zero = next((i for i, b in enumerate(po) if b == 0), 128)
                print(f"\n  Pattern order at offset {off}:")
                print(f"    Order: {po[:min(first_zero+2, 30)]}")
                print(f"    Tempo={t} Speed={s} PattLen={pl} Tracks={nt} MacroSpeedup={ms}")
                f4op = r0[off+136]
                lf = list(r0[off+137:off+157])
                print(f"    Flag4op=0x{f4op:02x} LockFlags={lf}")
                print(f"    Bytes after fields: off+157={off+157}, total={len(r0)}")
                
                # Calculate macro table sizes
                # Before pattern_order: instr_macros end at 16151
                macro_region = off - 16151
                if macro_region > 0:
                    per_table = macro_region // 3
                    per_entry = per_table // 255
                    print(f"    Macro region: {macro_region} bytes = 3 tables of {per_table} = 255 entries of {per_entry}")
                break

elif reason0 == "max_out":
    print("Still didn't terminate! Trying larger...")
    r0, sp0, reason0 = apack_at2(b0_data, 1000000)
    print(f"B0: {len(r0)} bytes, src={sp0}/{len(b0_data)}, reason={reason0}")

# Also decompress B1 for verification
b1_data = data[84+661:]
r1, sp1, reason1 = apack_at2(b1_data, 300000)
print(f"\nB1: {len(r1)} bytes, src={sp1}/{len(b1_data)}, reason={reason1}")
if len(r1) == 245760:
    print("  = 8 * 256 * 20 * 6 (8 patterns, 256 rows, 20 tracks, 6 bytes/cell)")
