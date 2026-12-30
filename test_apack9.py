#!/usr/bin/env python3
"""Determine AT2 v11 songdata field sizes by examining decompressed data."""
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

result, src_pos = apack(b0_data, 300000)
print(f"Decompressed: {len(result)} bytes, src consumed: {src_pos}/{len(b0_data)}")

# Check instrument names with different string sizes
print("\n=== Instrument name field size detection ===")
for str_size in [43, 33, 34, 35, 42, 40, 32]:
    off = 86  # after songname(43) + composer(43)
    names = []
    valid_count = 0
    for i in range(min(20, (len(result) - off) // str_size)):
        entry_off = off + i * str_size
        strlen = result[entry_off]
        name_bytes = result[entry_off+1:entry_off+1+strlen] if strlen <= str_size-1 else b''
        # Check if it's printable ASCII
        is_printable = all(32 <= b < 127 for b in name_bytes) if name_bytes else True
        if strlen > 0 and is_printable:
            valid_count += 1
            names.append(name_bytes.decode('ascii', errors='replace'))
        elif strlen == 0:
            names.append('')
        else:
            names.append(f'<invalid: len={strlen}>')
    
    # A valid string size should give us readable names for at least a few entries
    nonblank = [n for n in names if n]
    print(f"\n  String[{str_size-1}] ({str_size} bytes per name):")
    print(f"    Valid names (first 15): {names[:15]}")
    print(f"    Non-blank count: {len(nonblank)}/{len(names)}")

# Based on the results above, determine the correct string size
# Then check what comes after instrument names
print("\n=== Checking data after instrument names ===")
# Use String[42] = 43 bytes (most likely based on earlier tests)
str_size = 43
n_instruments = 255
names_end = 86 + n_instruments * str_size
print(f"Instrument names end at offset: {names_end}")

# The next section should be instr_data (FM register data)
# Each a2m_instrument_t = 14 bytes (11 FM + 3 metadata)
# FM data has distinctive patterns: multiplier values, attack/decay, etc.
print(f"\nBytes at offset {names_end} (expected: FM instrument data):")
for i in range(0, min(56, len(result)-names_end), 14):
    fm = result[names_end+i:names_end+i+14]
    if len(fm) < 14: break
    # Check if it looks like FM data (non-zero for used instruments)
    nonzero = sum(1 for b in fm if b != 0)
    hex_str = ' '.join(f'{b:02x}' for b in fm)
    print(f"  Instr {i//14}: {hex_str}  ({nonzero} nonzero)")

# Check with n_instruments = 128
print(f"\n=== Try 128 instruments instead of 255 ===")
for n in [128, 64, 127, 200, 255]:
    names_end = 86 + n * 43
    if names_end + 14 > len(result): continue
    fm = result[names_end:names_end+14]
    nonzero = sum(1 for b in fm if b != 0)
    hex_str = ' '.join(f'{b:02x}' for b in fm)
    # Check next few entries too
    fm2 = result[names_end+14:names_end+28] if names_end+28 <= len(result) else b''
    nz2 = sum(1 for b in fm2 if b != 0) if fm2 else 0
    print(f"  After {n} names (off={names_end}): first 14B = {hex_str} ({nonzero} nz), next 14B ({nz2} nz)")
    
    # If we have instrument data here, calculate where macro assignments would be
    macro_assign_off = names_end + n * 14
    if macro_assign_off + 6 <= len(result):
        ma = result[macro_assign_off:macro_assign_off+6]
        hex_ma = ' '.join(f'{b:02x}' for b in ma)
        print(f"    Macro assign at {macro_assign_off}: {hex_ma}")

# Also try: what if songname and composer are String[32] (33 bytes)?
print("\n=== Alternative: shorter songname/composer ===")
for header_str_size in [33, 43]:
    off = 2 * header_str_size  # after songname + composer
    strlen = result[off]
    name_bytes = result[off+1:off+1+min(strlen, 42)]
    is_good = all(32 <= b < 127 for b in name_bytes)
    hex_preview = ' '.join(f'{b:02x}' for b in result[off:off+16])
    name = name_bytes.decode('ascii', errors='replace') if is_good else '<binary>'
    print(f"  Header str[{header_str_size-1}]: first instr_name at offset {off} = '{name}' ({hex_preview})")
