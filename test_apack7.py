#!/usr/bin/env python3
"""Search decompressed songdata for pattern_order/tempo/speed fields."""
import struct

data = open('build/bin/ASSETS/FM63B_RV.A2M', 'rb').read()
b0_data = data[84:84+661]

class BR:
    def __init__(self, src):
        self.src = src; self.pos = 0; self.tag = 0; self.bl = 0
    def getbit(self):
        if self.bl == 0:
            self.tag = self.src[self.pos]; self.pos += 1; self.bl = 8
        bit = (self.tag >> 7) & 1
        self.tag = (self.tag << 1) & 0xFF; self.bl -= 1
        return bit
    def getbyte(self):
        b = self.src[self.pos]; self.pos += 1; return b
    def getgamma2(self):
        r = 1
        while True:
            r = (r << 1) | self.getbit()
            if not self.getbit(): break
        return r

def apack(src, max_out):
    br = BR(src); out = bytearray(); R0 = -1; LWM = 0
    out.append(br.getbyte())
    for _ in range(50000000):
        if len(out) >= max_out: return out
        if br.pos >= len(src) and br.bl == 0: return out
        try:
            if br.getbit():
                if br.getbit():
                    if br.getbit():
                        o = 0
                        for _ in range(4): o = (o << 1) | br.getbit()
                        if o:
                            if len(out) < o: return out
                            out.append(out[-o])
                        else: out.append(0)
                        LWM = 0
                    else:
                        b = br.getbyte()
                        if b == 0: return out
                        l = 2 + (b & 1); o = b >> 1
                        if len(out) < o or o == 0: return out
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
                    if o <= 0 or len(out) < o: return out
                    for _ in range(l): out.append(out[-o])
                    LWM = 1
            else:
                out.append(br.getbyte()); LWM = 0
        except:
            return out
    return out

# Decompress all we can
result = apack(b0_data, 300000)
print(f"Decompressed: {len(result)} bytes from {len(b0_data)} compressed")

# Search for pattern order: a sequence where first few bytes are small pattern indices
# (0-15) followed by zeros or 0xFF. The song has 8 patterns (indices 0-7).
print(f"\n--- Searching for pattern_order table ---")
for off in range(0, len(result) - 128):
    po = result[off:off+128]
    # Look for: starts with small values (0-15), has at least 3 non-zero entries,
    # remaining entries are 0 or 0xFF
    nonzero = sum(1 for b in po if b != 0)
    if nonzero < 3 or nonzero > 64:
        continue
    # Check if all values are valid pattern indices (0-15 for this song)
    max_val = max(po)
    if max_val > 15:  # only 8 patterns exist
        continue
    # Check if remaining entries are 0
    first_zero = next((i for i, b in enumerate(po) if b == 0), 128)
    if first_zero < 3:
        continue
    trailing_ok = all(b == 0 for b in po[first_zero:])
    if trailing_ok:
        seq = list(po[:first_zero])
        # After pattern_order: check tempo/speed/etc.
        tail_off = off + 128
        if tail_off + 10 <= len(result):
            tempo = result[tail_off]
            speed = result[tail_off + 1]
            common = result[tail_off + 2]
            patt_len = struct.unpack('<H', bytes(result[tail_off+3:tail_off+5]))[0]
            nm_tracks = result[tail_off + 5]
            
            if 1 <= tempo <= 255 and 1 <= speed <= 31 and 1 <= nm_tracks <= 20:
                print(f"  MATCH at offset {off}:")
                print(f"    Pattern order: {seq}")
                print(f"    Tempo={tempo} Speed={speed} CommonFlag=0x{common:02x}")
                print(f"    PattLen={patt_len} NumTracks={nm_tracks}")
                
                # Try to determine what's before this offset
                macro_region = off - (43+43+10965+3570+1530)  # = off - 16108
                print(f"    Bytes before: {off}")
                print(f"    Expected after basic fields (16108): remaining = {off - 16108}")
                if off - 16108 > 0:
                    macro_bytes = off - 16108
                    per_table = macro_bytes // 3
                    per_entry = per_table // 255
                    print(f"    If 3 macro tables: {per_table} bytes each, {per_entry} bytes per entry")

print(f"\n--- Also check: does the aPLib stream have a natural end? ---")
print(f"Source bytes consumed: stream pos can't be tracked, but we got {len(result)} output bytes")
print(f"If source is fully consumed at {len(result)} bytes, that's the actual block 0 size")
