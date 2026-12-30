#!/usr/bin/env python3
"""Find full B0 termination and pattern_order location."""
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
    br = BR(src); out = bytearray(); R0 = -1; LWM = 0
    out.append(br.getbyte())
    for _ in range(100000000):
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
                        o -= 3
                        o = (o << 8) | br.getbyte()
                        l = br.getgamma2()
                        if o >= 32000: l += 1
                        if o >= 1280: l += 1
                        if o < 128: l += 2
                        R0 = o
                    if o <= 0 or len(out) < o: return out, br.pos, f"10_fail_{o}"
                    for _ in range(l): out.append(out[-o])
            else:
                out.append(br.getbyte()); LWM = 0
        except EOFError:
            return out, br.pos, "eof"
    return out, br.pos, "max_iter"

# Full decompression - might take a while
print("Decompressing B0 fully (up to 5MB)...")
r0, sp0, reason0 = apack_at2(b0_data, 5000000)
print(f"B0: {len(r0)} bytes, src={sp0}/{len(b0_data)}, reason={reason0}")

if reason0 in ("end_marker", "eof"):
    print(f"\nB0 actual uncompressed size: {len(r0)}")
    
    # Search for pattern_order near the end
    print("\nSearching for pattern_order + flags...")
    for off in range(max(0, len(r0) - 300), max(0, len(r0) - 200)):
        if off + 157 > len(r0): continue
        t = r0[off + 128]; s = r0[off + 129]
        pl = struct.unpack('<H', bytes(r0[off+131:off+133]))[0]
        nt = r0[off + 133]
        if 30 <= t <= 200 and 1 <= s <= 15 and pl in [32, 64, 128, 256] and 6 <= nt <= 20:
            po = list(r0[off:off+128])
            first_zero = next((i for i, b in enumerate(po) if b == 0 and all(r0[off+j]==0 for j in range(i, min(i+5, 128)))), 128)
            ms = struct.unpack('<H', bytes(r0[off+134:off+136]))[0]
            print(f"  Found at offset {off}:")
            print(f"    PO: {po[:min(first_zero+2, 30)]}")
            print(f"    Tempo={t} Speed={s} PattLen={pl} Tracks={nt} MacroSpd={ms}")
            f4op = r0[off+136]
            lf = list(r0[off+137:off+157])
            print(f"    Flag4op=0x{f4op:02x} Locks={lf}")
            # Macro region
            macro_region = off - 16151
            per_table = macro_region // 3
            per_entry = per_table // 255
            print(f"    Macro tables: {macro_region} bytes = 3 * {per_table} ({per_entry}/entry)")
            print(f"    End of struct: {off + 157}")
            break
