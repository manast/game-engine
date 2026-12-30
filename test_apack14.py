#!/usr/bin/env python3
"""Reverse-engineer the songdata layout from decompressed B0."""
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
print(f'B0 decoded: {len(r0)} bytes')

# Known structure:
# offset 0: songname[43]
# offset 43: composer[43]
# offset 86: instr_names[255][43] (confirmed by text)
names_end = 86 + 255 * 43  # = 11051
print(f'\ninstr_names end: {names_end}')

# After instr_names: instr_data[255] - each is a2m_instrument_t = 14 bytes
instr_data_end = names_end + 255 * 14  # = 14621
print(f'instr_data end: {instr_data_end}')

# After instr_data: instr_macros[255] - each is 6 bytes
instr_macros_end = instr_data_end + 255 * 6  # = 16151
print(f'instr_macros end: {instr_macros_end} (start of macro tables)')

# Show first few bytes of macro table area
print(f'\nAt offset {instr_macros_end} (macro table start):')
for i in range(instr_macros_end, min(instr_macros_end+64, len(r0)), 16):
    h=' '.join(f'{b:02x}' for b in r0[i:i+16])
    print(f'  {i}: {h}')

# Find the LAST non-zero byte  
last_nz = 0
for i in range(len(r0)-1, -1, -1):
    if r0[i] != 0:
        last_nz = i
        break
print(f'\nLast non-zero byte at offset {last_nz} (0x{last_nz:x})')
print(f'  Trailing zeros: {len(r0) - last_nz - 1}')

# Show data around last non-zero byte
ctx_start = max(0, last_nz - 30)
ctx_end = min(len(r0), last_nz + 10)
print(f'\nContext around last non-zero byte:')
for i in range(ctx_start, ctx_end, 16):
    h=' '.join(f'{b:02x}' for b in r0[i:i+16])
    a=''.join(chr(b) if 32<=b<127 else '.' for b in r0[i:i+16])
    print(f'  {i}: {h}  {a}')

# Search for pattern_order: a sequence of bytes in range 0-7, then tempo/speed
# patts = 8 according to header, so valid order values are 0-7
# Search for: 128 bytes where all are <=7, followed by reasonable tempo/speed
print(f'\n=== Searching for pattern_order (128 bytes with values 0-7) ===')
for off in range(16151, len(r0) - 140):
    chunk = r0[off:off+128]
    if all(b <= 7 for b in chunk):
        # Check if at least some non-zero (not all empty)
        nz_count = sum(1 for b in chunk if b > 0)
        if nz_count >= 3:  # at least 3 non-zero entries
            tempo = r0[off+128]
            speed = r0[off+129]
            if 20 <= tempo <= 255 and 1 <= speed <= 15:
                print(f'  MATCH at offset {off} (0x{off:x}):')
                print(f'    PO: {list(chunk[:20])}...')
                print(f'    nonzero entries: {nz_count}')
                print(f'    tempo={tempo} speed={speed}')
                cf = r0[off+130] if off+130 < len(r0) else 0
                pl = struct.unpack('<H', bytes(r0[off+131:off+133]))[0] if off+133 <= len(r0) else 0
                nt = r0[off+133] if off+133 < len(r0) else 0
                print(f'    common_flag=0x{cf:02x} patt_len={pl} nm_tracks={nt}')

# Also try: maybe pattern_order allows values up to 127 (or 255?)
# And maybe some entries are 0x80 (end marker)
print(f'\n=== Relaxed search: 128 bytes monotonic or sequential ===')
# The file has 8 patterns. Typical order could be 0,1,2,...7,0,0,0...
# or with pattern unused markers (0x80)
for off in range(16151, len(r0) - 140):
    chunk = r0[off:off+128]
    # Check: starts with 0,1,2,3,4,5,6,7 or similar sequential
    if chunk[0] == 0 and chunk[1] == 1 and chunk[2] == 2:
        tempo = r0[off+128]
        speed = r0[off+129]
        if 20 <= tempo <= 255 and 1 <= speed <= 31:
            print(f'  Sequential PO at offset {off}: {list(chunk[:20])}')
            print(f'    tempo={tempo} speed={speed}')

# Try checking what the AT2 songdata size should be
# Reference: AT2 songdata for version 11
# The AT2 tSONGDATA record includes fm/arp/vib macro tables
# tFM_PARAMETER_TABLE:
#   arpeggio_table: byte
#   vibrato_table: byte  
#   fm_data: tADTRACK2_INS (= fm_data(11)+panning(1)+fine_tune(1)+perc_voice(1)=14)
#   actually more fields...

# Let me try to determine the size of one macro table
# Total from macro tables start to end: 1137182 - 16151 = 1121031
remaining_after_macros = len(r0) - 16151
print(f'\nBytes remaining after instr_macros: {remaining_after_macros}')
print(f'If 3 tables of 255 entries: {remaining_after_macros / 3 / 255:.2f} bytes per entry')
print(f'If 3 tables of 256 entries: {remaining_after_macros / 3 / 256:.2f} bytes per entry')

# Subtract pattern_order(128) + flags(~29) + pattern_names(128*43=5504) + lock_flags(20)
# Let's try: total = macro_tables + pattern_order(128) + flags(30) + pattern_names(5504)  
adjusted = remaining_after_macros - 128 - 30 - 5504
print(f'\nAdjusted (after removing PO+flags+pattern_names): {adjusted}')
print(f'  / 3 / 255 = {adjusted / 3 / 255:.2f} bytes per entry')

adjusted2 = remaining_after_macros - 128 - 30
print(f'Adjusted (after removing PO+flags only): {adjusted2}')
print(f'  / 3 / 255 = {adjusted2 / 3 / 255:.2f} bytes per entry')

# Maybe pattern_names are not included in v11?
# Try without pattern_names
adjusted3 = remaining_after_macros - 128 - 30 - 20  # PO + basic flags + lock_flags
print(f'Adjusted (PO+flags+lock_flags): {adjusted3}')
print(f'  / 3 / 255 = {adjusted3 / 3 / 255:.2f} bytes per entry')
