#!/usr/bin/env python3
"""Examine the A2M file header and search for flags in B0."""
import struct

data = open('build/bin/ASSETS/FM63B_RV.A2M', 'rb').read()
print(f'File size: {len(data)} bytes')

# Dump header
print('\n=== Raw header (84 bytes) ===')
for i in range(0, 84, 16):
    h = ' '.join(f'{b:02x}' for b in data[i:min(i+16, 84)])
    a = ''.join(chr(b) if 32<=b<127 else '.' for b in data[i:min(i+16, 84)])
    print(f'  {i:3d}: {h}  {a}')

# Parse header
ident = data[0:10]
crc32 = struct.unpack('<I', data[10:14])[0]
ffver = data[14]
patts = data[15]
b0len = struct.unpack('<I', data[16:20])[0]
print(f'\nident: {ident}')
print(f'crc32: 0x{crc32:08x}')
print(f'ffver: {ffver}')
print(f'patts: {patts}')
print(f'b0len: {b0len}')

# b1len array (16 entries, uint32 each)
print(f'\nb1len entries:')
for i in range(16):
    off = 20 + i * 4
    b1 = struct.unpack('<I', data[off:off+4])[0]
    if b1 > 0:
        print(f'  [{i}] = {b1}')

# Check if there's MORE data after the header beyond b0+b1
b1lens = []
for i in range(16):
    off = 20 + i * 4
    b1 = struct.unpack('<I', data[off:off+4])[0]
    b1lens.append(b1)

total_data = 84 + b0len + sum(b1lens)
print(f'\nHeader: 84')
print(f'B0: {b0len}')
print(f'B1 total: {sum(b1lens)}')
print(f'Computed total: {total_data}')
print(f'Actual file: {len(data)}')
print(f'Remaining: {len(data) - total_data}')

# If there's remaining data after B0+B1, it might contain flags
if len(data) > total_data:
    print(f'\n=== Extra data after B0+B1 ({len(data)-total_data} bytes) ===')
    for i in range(total_data, len(data), 16):
        h = ' '.join(f'{b:02x}' for b in data[i:min(i+16, len(data))])
        a = ''.join(chr(b) if 32<=b<127 else '.' for b in data[i:min(i+16, len(data))])
        print(f'  {i}: {h}  {a}')

# Now decompress B0 and check different layout hypotheses
b0_data = data[84:84+b0len]

class BR:
    def __init__(s, src): s.src=src; s.pos=0; s.tag=0; s.bl=0
    def getbit(s):
        if s.bl==0:
            s.tag=s.src[s.pos]; s.pos+=1; s.bl=8
        b=(s.tag>>7)&1; s.tag=(s.tag<<1)&0xFF; s.bl-=1; return b
    def getbyte(s):
        b=s.src[s.pos]; s.pos+=1; return b
    def getgamma2(s):
        r=1
        while True:
            r=(r<<1)|s.getbit()
            if not s.getbit(): break
        return r

def apack(src, max_out):
    br=BR(src); out=bytearray(); R0=-1; LWM=0
    out.append(br.getbyte())
    for _ in range(100000000):
        if len(out)>=max_out: return out
        try:
            if br.getbit():
                if br.getbit():
                    if br.getbit():
                        o=0
                        for _ in range(4): o=(o<<1)|br.getbit()
                        if o:
                            if len(out)<o: return out
                            out.append(out[-o])
                        else: out.append(0)
                        LWM=0
                    else:
                        b=br.getbyte()
                        if b==0: return out
                        l=2+(b&1); o=b>>1
                        if len(out)<o or o==0: return out
                        R0=o
                        for _ in range(l): out.append(out[-o])
                        LWM=1
                else:
                    o=br.getgamma2()
                    if (LWM==0) and (o==2): o=R0; l=br.getgamma2()
                    else:
                        o-=3; o=(o<<8)|br.getbyte(); l=br.getgamma2()
                        if o>=32000: l+=1
                        if o>=1280: l+=1
                        if o<128: l+=2
                        R0=o
                    if o<=0 or len(out)<o: return out
                    for _ in range(l): out.append(out[-o])
            else: out.append(br.getbyte()); LWM=0
        except: return out
    return out

r0 = apack(b0_data, 2000000)
print(f'\nB0 decompressed: {len(r0)} bytes')

# Search backward from end for FIRST non-zero byte
last_nz = 0
for i in range(len(r0)-1, -1, -1):
    if r0[i] != 0:
        last_nz = i
        break
print(f'Last non-zero byte at offset {last_nz}')
print(f'Trailing zeros: {len(r0) - last_nz - 1}')

# Show area around last non-zero data
print(f'\nData around offset {last_nz}:')
for i in range(max(0, last_nz-64), min(len(r0), last_nz+16), 16):
    h = ' '.join(f'{b:02x}' for b in r0[i:i+16])
    a = ''.join(chr(b) if 32<=b<127 else '.' for b in r0[i:i+16])
    print(f'  {i}: {h}  {a}')

# OK: maybe the songdata layout has pattern_order and flags BEFORE macro tables
# Let's try: songname + composer + instr_names + instr_data + instr_macros 
# + pattern_order + flags + macro_tables

# Alternative layout:
# offset 16151: pattern_order[128] -> 16279
# offset 16279: tempo, speed, common_flag, patt_len, nm_tracks, etc.
alt_po_off = 16151
if alt_po_off + 200 < len(r0):
    print(f'\n=== Alt layout: pattern_order at 16151 (right after instr_macros) ===')
    po = list(r0[alt_po_off:alt_po_off+128])
    print(f'  First 20: {po[:20]}')
    print(f'  Nonzero: {sum(1 for b in po if b > 0)}, Max: {max(po)}')
    t = r0[alt_po_off+128]
    s = r0[alt_po_off+129]
    cf = r0[alt_po_off+130]
    pl = struct.unpack('<H', bytes(r0[alt_po_off+131:alt_po_off+133]))[0]
    nt = r0[alt_po_off+133]
    print(f'  tempo={t} speed={s} cf=0x{cf:02x} patt_len={pl} nm_tracks={nt}')

# Also try: maybe flags come right after instr_macros, then pattern_order
# flags first: tempo(1)+speed(1)+cf(1)+patt_len(2)+nm_tracks(1)+macro_speedup(2)+flag_4op(1)+lock_flags(20) = 29
alt_flags_off = 16151
print(f'\n=== Alt layout B: flags at 16151, then pattern_order ===')
t = r0[alt_flags_off]
s = r0[alt_flags_off+1]
cf = r0[alt_flags_off+2]
pl = struct.unpack('<H', bytes(r0[alt_flags_off+3:alt_flags_off+5]))[0]
nt = r0[alt_flags_off+5]
print(f'  tempo={t} speed={s} cf=0x{cf:02x} patt_len={pl} nm_tracks={nt}')

# Maybe the total B0 is NOT 1,137,182 and there are problems with the decompressor
# Let me check what fraction of B0 is zero
zero_count = sum(1 for b in r0 if b == 0)
print(f'\nTotal zeros in B0: {zero_count} ({100*zero_count/len(r0):.1f}%)')

# First 20KB is the real data. Let me search within first 20KB
print(f'\n=== Brute force in first 20KB: byte value 20 (nm_tracks candidate) ===')
for off in range(16000, min(20000, len(r0))):
    if r0[off] == 20:  # nm_tracks = 20
        # Check 2 bytes before for patt_len
        if off >= 2:
            pl = struct.unpack('<H', bytes(r0[off-2:off]))[0]
            if pl in (64, 128, 256):
                print(f'  off={off}: patt_len={pl} nm_tracks={r0[off]}')
                # Show context
                ctx = ' '.join(f'{b:02x}' for b in r0[max(0,off-10):off+10])
                print(f'    ctx: {ctx}')
