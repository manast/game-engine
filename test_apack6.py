#!/usr/bin/env python3
"""Verify AT2 songdata layout and uncompressed size."""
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
    for _ in range(10000000):
        if len(out) >= max_out: return out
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

# Known field sizes
SONGNAME = 43
COMPOSER = 43
INSTR_NAMES = 255 * 43  # = 10965
INSTR_DATA_SIZE = 14  # a2m_instrument_t
INSTR_DATA = 255 * INSTR_DATA_SIZE  # = 3570
INSTR_MACROS = 255 * 6  # = 1530
FM_MACRO = 4 + 255  # = 259
FM_MACROS = 255 * FM_MACRO  # = 66045
ARP_MACROS = 255 * FM_MACRO
VIB_MACROS = 255 * FM_MACRO
PATTERN_ORDER = 128
FLAGS = 1+1+1+2+1+2+1+20  # = 29

# Two possible layouts:
# Layout A: Without macro tables (v1-8 style?)
size_no_macros = SONGNAME + COMPOSER + INSTR_NAMES + INSTR_DATA + INSTR_MACROS + PATTERN_ORDER + FLAGS
# Layout B: With macro tables (full AT2)
size_with_macros = size_no_macros + FM_MACROS + ARP_MACROS + VIB_MACROS

print(f"Layout A (no macro tables): {size_no_macros} bytes")
print(f"Layout B (with macro tables): {size_with_macros} bytes")
print(f"  FM_MACROS: {FM_MACROS}")
print(f"  ARP_MACROS: {ARP_MACROS}")
print(f"  VIB_MACROS: {VIB_MACROS}")

# Decompress with layout B size
print(f"\n--- Decompressing {size_with_macros} bytes (layout B) ---")
result = apack(b0_data, size_with_macros)
print(f"Got: {len(result)} bytes")

if len(result) >= size_with_macros:
    # Check tail fields at layout B offsets
    off = SONGNAME + COMPOSER + INSTR_NAMES + INSTR_DATA + INSTR_MACROS + FM_MACROS + ARP_MACROS + VIB_MACROS
    print(f"\nPattern order at offset {off}:")
    po = result[off:off+PATTERN_ORDER]
    nonzero = [i for i, v in enumerate(po) if v != 0]
    print(f"  Non-zero entries: {[(i, po[i]) for i in nonzero[:20]]}")
    
    off += PATTERN_ORDER
    tempo = result[off]
    speed = result[off+1]
    common_flag = result[off+2]
    patt_len = struct.unpack('<H', bytes(result[off+3:off+5]))[0]
    nm_tracks = result[off+5]
    macro_speedup = struct.unpack('<H', bytes(result[off+6:off+8]))[0]
    flag_4op = result[off+8]
    lock_flags = list(result[off+9:off+9+20])
    
    print(f"  Tempo: {tempo}")
    print(f"  Speed: {speed}")
    print(f"  Common flag: 0x{common_flag:02x}")
    print(f"  Pattern length: {patt_len}")
    print(f"  Num tracks: {nm_tracks}")
    print(f"  Macro speedup: {macro_speedup}")
    print(f"  Flag 4-op: 0x{flag_4op:02x}")
    print(f"  Lock flags: {lock_flags}")
    
    # Sanity check: tempo should be 1-255, speed 1-31, nm_tracks 1-20
    tempo_ok = 1 <= tempo <= 255
    speed_ok = 1 <= speed <= 31
    tracks_ok = 1 <= nm_tracks <= 20
    patt_ok = patt_len in [16, 32, 64, 128, 256]
    print(f"\n  Tempo OK: {tempo_ok}")
    print(f"  Speed OK: {speed_ok}")
    print(f"  Tracks OK: {tracks_ok}")
    print(f"  Patt len OK: {patt_ok}")

# Also check layout A
print(f"\n--- Check layout A offsets ---")
if len(result) >= size_no_macros:
    off = SONGNAME + COMPOSER + INSTR_NAMES + INSTR_DATA + INSTR_MACROS
    po = result[off:off+PATTERN_ORDER]
    nonzero = [i for i, v in enumerate(po) if v != 0]
    print(f"Pattern order at offset {off}: non-zero = {[(i, po[i]) for i in nonzero[:20]]}")
    
    off += PATTERN_ORDER
    tempo = result[off]
    speed = result[off+1]
    patt_len = struct.unpack('<H', bytes(result[off+3:off+5]))[0]
    nm_tracks = result[off+5]
    print(f"  Tempo={tempo} Speed={speed} PattLen={patt_len} Tracks={nm_tracks}")
    print(f"  Plausible: tempo={1<=tempo<=255} speed={1<=speed<=31} tracks={1<=nm_tracks<=20}")
