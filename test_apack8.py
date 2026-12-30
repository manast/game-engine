#!/usr/bin/env python3
"""Broader search for AT2 songdata fields in decompressed block 0."""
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
        if len(out) >= max_out: return out, br.pos
        if br.pos >= len(src) and br.bl == 0: return out, br.pos
        try:
            if br.getbit():
                if br.getbit():
                    if br.getbit():
                        o = 0
                        for _ in range(4): o = (o << 1) | br.getbit()
                        if o:
                            if len(out) < o: return out, br.pos
                            out.append(out[-o])
                        else: out.append(0)
                        LWM = 0
                    else:
                        b = br.getbyte()
                        if b == 0: return out, br.pos
                        l = 2 + (b & 1); o = b >> 1
                        if len(out) < o or o == 0: return out, br.pos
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
                    if o <= 0 or len(out) < o: return out, br.pos
                    for _ in range(l): out.append(out[-o])
                    LWM = 1
            else:
                out.append(br.getbyte()); LWM = 0
        except:
            return out, br.pos
    return out, br.pos

result, src_consumed = apack(b0_data, 300000)
print(f"Decompressed: {len(result)} bytes, source consumed: {src_consumed}/{len(b0_data)}")

# Calculate offsets for various macro data sizes
HEADER = 43 + 43  # songname + composer = 86
INSTR_NAMES = 255 * 43  # = 10965
INSTR_DATA = 255 * 14   # = 3570
INSTR_MACROS = 255 * 6  # = 1530
BEFORE_MACROS = HEADER + INSTR_NAMES + INSTR_DATA + INSTR_MACROS  # = 16151

print(f"\nFields before macro tables: {BEFORE_MACROS} bytes")
print(f"Remaining data: {len(result) - BEFORE_MACROS} bytes")
remaining = len(result) - BEFORE_MACROS
print(f"If 3 macro tables of equal size: {remaining // 3} bytes each")
per_entry = (remaining // 3) // 255
print(f"  Per entry: {per_entry} bytes (data={per_entry-4})")

# Try exact AT2 macro sizes
# Possibility 1: macro_data[255] → each entry = 4 + 255 = 259
# Possibility 2: macro_data[128] → each entry = 4 + 128 = 132  
# Possibility 3: macro_data[64]  → each entry = 4 + 64 = 68
# Possibility 4: macro_data[36]  → each entry = 4 + 36 = 40

for macro_data_size in [255, 128, 64, 36, 80, 100, 160, 200, 192]:
    entry_size = 4 + macro_data_size
    three_tables = 3 * 255 * entry_size
    pattern_order_off = BEFORE_MACROS + three_tables
    total = pattern_order_off + 128 + 29
    
    if pattern_order_off + 128 + 10 <= len(result):
        po = result[pattern_order_off:pattern_order_off+128]
        tail_off = pattern_order_off + 128
        tempo = result[tail_off]
        speed = result[tail_off + 1]
        common = result[tail_off + 2]
        patt_len = struct.unpack('<H', bytes(result[tail_off+3:tail_off+5]))[0]
        nm_tracks = result[tail_off + 5]
        
        tempo_ok = 1 <= tempo <= 255
        speed_ok = 1 <= speed <= 31
        tracks_ok = 1 <= nm_tracks <= 20
        patt_ok = patt_len in [16, 32, 64, 128, 256]
        
        nonzero_po = sum(1 for b in po if b != 0)
        max_po = max(po) if nonzero_po > 0 else 0
        
        status = ""
        if tempo_ok and speed_ok and tracks_ok and patt_ok:
            status = " *** MATCH ***"
        
        print(f"\n  macro_data[{macro_data_size}]: entry={entry_size}, 3 tables={three_tables}, po_off={pattern_order_off}, total={total}{status}")
        print(f"    PO: {nonzero_po} nonzero, max={max_po}")
        print(f"    Tempo={tempo} Speed={speed} PattLen={patt_len} Tracks={nm_tracks}")
        if status:
            # Show pattern order
            first_zero = next((i for i, b in enumerate(po) if b == 0), 128)
            print(f"    Pattern order: {list(po[:min(first_zero+5, 30)])}")
    else:
        print(f"\n  macro_data[{macro_data_size}]: offset {pattern_order_off} > decompressed size {len(result)} (need {total})")

# Also try: maybe the "remaining" macro data is NOT 3 equal tables
# Maybe there are only fm_macros and arp_macros (2 tables), or different sizes per table
print("\n--- Trying 2 macro tables ---")
for macro_data_size in [255, 128, 64, 36]:
    entry_size = 4 + macro_data_size
    two_tables = 2 * 255 * entry_size
    pattern_order_off = BEFORE_MACROS + two_tables
    if pattern_order_off + 138 <= len(result):
        tail_off = pattern_order_off + 128
        tempo = result[tail_off]
        speed = result[tail_off + 1]
        patt_len = struct.unpack('<H', bytes(result[tail_off+3:tail_off+5]))[0]
        nm_tracks = result[tail_off + 5]
        if 1 <= tempo <= 255 and 1 <= speed <= 31 and 1 <= nm_tracks <= 20:
            print(f"  2 tables, data[{macro_data_size}]: po_off={pattern_order_off}")
            print(f"    Tempo={tempo} Speed={speed} PattLen={patt_len} Tracks={nm_tracks}")

# Brute force: search every offset for tempo/speed/tracks pattern
print("\n--- Brute force search for valid flagblock (tempo+speed+tracks) ---")
matches = []
for off in range(128, len(result) - 10):
    tempo = result[off]
    speed = result[off + 1]
    common = result[off + 2]
    patt_len = struct.unpack('<H', bytes(result[off+3:off+5]))[0]
    nm_tracks = result[off + 5]
    macro_sp = struct.unpack('<H', bytes(result[off+6:off+8]))[0]
    flag_4op = result[off + 8]
    
    if (30 <= tempo <= 200 and 
        1 <= speed <= 15 and 
        patt_len in [16, 32, 64, 128, 256] and
        6 <= nm_tracks <= 20 and
        macro_sp <= 20):
        # Check pattern order before this offset
        po_start = off - 128
        if po_start >= 0:
            po = result[po_start:off]
            nonzero_po = sum(1 for b in po if 0 < b < 128)
            zero_po = sum(1 for b in po if b == 0)
            if nonzero_po >= 2 and zero_po >= 50:
                matches.append((off, tempo, speed, patt_len, nm_tracks, macro_sp, flag_4op, po_start))

print(f"Found {len(matches)} candidates")
for off, tempo, speed, patt_len, nm_tracks, macro_sp, flag_4op, po_start in matches[:10]:
    po = list(result[po_start:off])
    first_zero = next((i for i, b in enumerate(po) if b == 0), 128)
    print(f"  offset={off} (po_off={po_start}): T={tempo} S={speed} PL={patt_len} Tr={nm_tracks} MS={macro_sp} 4op=0x{flag_4op:02x}")
    print(f"    PO[0:{first_zero}] = {po[:min(first_zero+2, 20)]}")
