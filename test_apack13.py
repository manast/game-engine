#!/usr/bin/env python3
"""Find pattern_order and flags in B0 decompressed data."""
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
        if len(out)>=max_out: return out, 'max_out'
        try:
            if br.getbit():
                if br.getbit():
                    if br.getbit():
                        o=0
                        for _ in range(4): o=(o<<1)|br.getbit()
                        if o:
                            if len(out)<o: return out, 'short_match_err'
                            out.append(out[-o])
                        else: out.append(0)
                        LWM=0
                    else:
                        b=br.getbyte()
                        if b==0: return out, 'end_marker'
                        l=2+(b&1); o=b>>1
                        if len(out)<o or o==0: return out, 'med_err'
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
                    if o<=0 or len(out)<o: return out, f'long_err_o={o}'
                    for _ in range(l): out.append(out[-o])
            else: out.append(br.getbyte()); LWM=0
        except: return out, 'exception'
    return out, 'loop_end'

r0, reason = apack(b0_data, 2000000)
print(f'Decoded {len(r0)} bytes, reason={reason}')

# Show first 100 bytes (songname, composer, etc.)
print('\nFirst 100 bytes:')
for i in range(0, min(100, len(r0)), 16):
    h=' '.join(f'{b:02x}' for b in r0[i:i+16])
    a=''.join(chr(b) if 32<=b<127 else '.' for b in r0[i:i+16])
    print(f'  {i:7d}: {h}  {a}')

# Show last 300 bytes
print(f'\nLast 300 bytes (from {len(r0)-300}):')
for i in range(max(0,len(r0)-300), len(r0), 16):
    h=' '.join(f'{b:02x}' for b in r0[i:i+16])
    a=''.join(chr(b) if 32<=b<127 else '.' for b in r0[i:i+16])
    print(f'  {i:7d}: {h}  {a}')

# Search ENTIRE data for patt_len=256 (0x00 0x01) followed by nm_tracks=20
# AT2 format: pattern_order[128] then tempo, speed, common_flag, patt_len(u16), nm_tracks(u8, or u16), lock_flags...
# Actually let me search for the byte sequence representing these known values
print('\n=== Searching for patt_len=256 + nm_tracks=20 ===')
target_pl = 256
target_nt = 20

for off in range(len(r0)-10):
    # Try: ...patt_len(u16)...nm_tracks(u8)...
    # patt_len as little-endian u16
    pl = r0[off] | (r0[off+1] << 8)
    if pl == target_pl:
        nt = r0[off+2]
        if nt == target_nt:
            print(f'  Match at off={off} (0x{off:x}): PL=0x{pl:04x} NT={nt}')
            # Show context
            ctx_start = max(0, off-10)
            ctx_end = min(len(r0), off+20)
            h=' '.join(f'{b:02x}' for b in r0[ctx_start:ctx_end])
            print(f'    Context: {h}')

# Also search for nm_tracks=20 alone (it's distinctive)
print('\n=== All occurrences of byte 0x14 (20) in last 1000 bytes ===')
for off in range(max(0,len(r0)-1000), len(r0)):
    if r0[off] == 0x14:
        ctx_start = max(0, off-5)
        ctx_end = min(len(r0), off+5)
        h=' '.join(f'{b:02x}' for b in r0[ctx_start:ctx_end])
        print(f'  off={off}: {h}')

# Show the exact structure around known offset areas
# songname = offset 0, 43 bytes
# composer = offset 43, 43 bytes
print(f'\nSongname: "{r0[0:43].rstrip(b"\\x00").decode("latin1", errors="replace")}"')
print(f'Composer: "{r0[43:86].rstrip(b"\\x00").decode("latin1", errors="replace")}"')

# What format puts instr_names first? offset 86
print(f'\nAt offset 86 (start of instr_names or instr_data):')
for i in range(86, min(86+200, len(r0)), 43):
    s = r0[i:i+43]
    txt = s.rstrip(b'\x00').decode('latin1', errors='replace')
    if txt.strip():
        print(f'  [{(i-86)//43}] off={i}: "{txt}"')
    elif i < 86+43*5:
        h = ' '.join(f'{b:02x}' for b in s[:20])
        print(f'  [{(i-86)//43}] off={i}: {h}')
