#!/usr/bin/env python3
"""Verify pattern_order and flags at calculated offsets."""
import struct

data = open('build/bin/ASSETS/FM63B_RV.A2M', 'rb').read()
b0_data = data[84:84+661]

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
total = len(r0)
print(f'B0 decoded: {total} bytes')

# Layout hypothesis:
# offset 0: songname[43]
# offset 43: composer[43]
# offset 86: instr_names[255][43] = 10,965 -> end 11,051
# offset 11051: instr_data[255][14] = 3,570 -> end 14,621
# offset 14621: instr_macros[255][6] = 1,530 -> end 16,151
# offset 16151: fm_macro_table[255][1458] = 371,790 -> end 387,941
# offset 387941: arp_macro_table[255][1458] = 371,790 -> end 759,731
# offset 759731: vib_macro_table[255][1458] = 371,790 -> end 1,131,521
# offset 1131521: pattern_order[128] -> end 1,131,649
# offset 1131649: tempo (1)
# offset 1131650: speed (1)
# offset 1131651: common_flag (1)
# offset 1131652: patt_len (2)
# offset 1131654: nm_tracks (1)
# offset 1131655: macro_speedup (2)
# offset 1131657: flag_4op (1)
# offset 1131658: lock_flags[20] -> end 1,131,678
# offset 1131678: pattern_names[128][43] = 5,504 -> end 1,137,182
# Total: 1,137,182 ✓

po_off = 1131521
tempo_off = po_off + 128
speed_off = tempo_off + 1
cf_off = speed_off + 1
pl_off = cf_off + 1
nt_off = pl_off + 2
ms_off = nt_off + 1
f4op_off = ms_off + 2
lock_off = f4op_off + 1
pn_off = lock_off + 20

print(f'\n=== Hypothesis A: macro_entry_size = 1458 ===')
print(f'pattern_order at offset {po_off}:')
po = list(r0[po_off:po_off+128])
print(f'  First 20: {po[:20]}')
print(f'  Nonzero count: {sum(1 for b in po if b > 0)}')
print(f'  Max value: {max(po)}')
print(f'  All <= 7: {all(b <= 7 for b in po)}')

tempo = r0[tempo_off]
speed = r0[speed_off]
cf = r0[cf_off]
pl = struct.unpack('<H', bytes(r0[pl_off:pl_off+2]))[0]
nt = r0[nt_off]
ms = struct.unpack('<H', bytes(r0[ms_off:ms_off+2]))[0]
f4op = r0[f4op_off]
lock = list(r0[lock_off:lock_off+20])

print(f'  tempo={tempo}  speed={speed}  common_flag=0x{cf:02x}')
print(f'  patt_len={pl}  nm_tracks={nt}  macro_speedup={ms}')
print(f'  flag_4op=0x{f4op:02x}')
print(f'  lock_flags={lock}')

# Pattern names
print(f'\nPattern names:')
for p in range(min(8, 128)):
    name = r0[pn_off + p*43:pn_off + p*43 + 43]
    txt = name.rstrip(b'\x00').decode('latin1', errors='replace')
    if txt.strip():
        print(f'  [{p}] "{txt}"')

expected_total = pn_off + 128 * 43
print(f'\nPredicted total: {expected_total}')
print(f'Actual total: {total}')
print(f'Match: {expected_total == total}')

# Verify: are the results plausible?
if pl == 256 and nt == 20:
    print('\n*** VERIFIED: patt_len=256, nm_tracks=20 match B1 data! ***')
elif pl == 0 and nt == 0:
    print('\n  ...fields are zero, hypothesis may be wrong')
else:
    print(f'\n  Unexpected: patt_len={pl}, nm_tracks={nt}')

# If hypothesis A fails, try a few alternative macro sizes
for entry_size in [1458, 1460, 1462, 1464, 1470, 1480, 1500]:
    macro_area = entry_size * 3 * 255
    po_off_test = 16151 + macro_area
    if po_off_test + 128 + 30 + 5504 > total:
        continue
    t_off = po_off_test + 128
    pl_test = struct.unpack('<H', bytes(r0[t_off+2:t_off+4]))[0] if t_off+4 <= total else 0
    nt_test = r0[t_off+4] if t_off+5 <= total else 0
    if pl_test == 256 and nt_test == 20:
        print(f'\n*** Alt entry_size={entry_size} ALSO matches! po_off={po_off_test}')

# Brute force: search entire data for the specific sequence tempoX speedY 0xZZ 0x00 0x01 0x14
# patt_len=256 = 0x0001 LE -> wrong, 256 = 0x00, 0x01
# Actually 256 in LE = 00 01
print('\n=== Brute force: search for 0x00 0x01 0x14 (patt_len=256, nm_tracks=20) ===')
found = []
for off in range(len(r0)-5):
    if r0[off] == 0x00 and r0[off+1] == 0x01 and r0[off+2] == 0x14:
        # Check preceding bytes: common_flag, speed (1-31), tempo (20-255)
        if off >= 3:
            tempo_c = r0[off-3]
            speed_c = r0[off-2]
            cf_c = r0[off-1]
            if 20 <= tempo_c <= 255 and 1 <= speed_c <= 31:
                found.append((off, tempo_c, speed_c, cf_c))
                if len(found) <= 10:
                    print(f'  off={off}: tempo={tempo_c} speed={speed_c} cf=0x{cf_c:02x}')
                    # Check pattern_order 128+3 bytes before
                    po_start = off - 3 - 128
                    if po_start >= 0:
                        po_check = list(r0[po_start:po_start+20])
                        print(f'    PO candidate: {po_check}')
print(f'Total matches: {len(found)}')
