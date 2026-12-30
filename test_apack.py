#!/usr/bin/env python3
"""Test aPLib decompressor against the FM63B_RV.A2M blocks.
Try both LSB-first and MSB-first bit reading."""
import struct

data = open('build/bin/ASSETS/FM63B_RV.A2M', 'rb').read()

b0len = struct.unpack_from('<I', data, 16)[0]  # 661
b0_data = data[84:84+b0len]
print(f"Block 0: {b0len} compressed bytes")
print(f"First 32 bytes: {b0_data[:32].hex()}")

def apack_decompress(src, max_out=65536, msb_first=False, verbose=False):
    """Python aPLib decompressor with configurable bit order."""
    src_pos = 0
    out = bytearray()
    tag = 0
    bits_left = 0
    R0 = -1
    LWM = 0
    
    def getbit():
        nonlocal tag, bits_left, src_pos
        if bits_left == 0:
            if src_pos >= len(src):
                return 0
            tag = src[src_pos]
            src_pos += 1
            bits_left = 8
        if msb_first:
            bit = (tag >> 7) & 1
            tag = (tag << 1) & 0xFF
        else:
            bit = tag & 1
            tag >>= 1
        bits_left -= 1
        return bit
    
    def getbyte():
        nonlocal src_pos
        if src_pos >= len(src):
            return 0
        b = src[src_pos]
        src_pos += 1
        return b
    
    def getgamma2():
        result = 1
        while True:
            result = (result << 1) | getbit()
            if not getbit():
                break
        return result
    
    # First byte is always literal
    out.append(getbyte())
    
    iterations = 0
    while iterations < 200000:
        iterations += 1
        if len(out) >= max_out:
            break
            
        if getbit():
            if getbit():
                if getbit():
                    # 111: single byte, 4-bit offset
                    offs = 0
                    for _ in range(4):
                        offs = (offs << 1) | getbit()
                    
                    if offs != 0:
                        if len(out) < offs:
                            if verbose: print(f"  ERROR at out={len(out)}: 111 offs={offs}")
                            return out
                        out.append(out[-offs])
                    else:
                        out.append(0x00)
                    LWM = 0
                else:
                    # 110: short match
                    b = getbyte()
                    if b == 0:
                        if verbose: print(f"  END at src={src_pos}, out={len(out)}")
                        break
                    
                    length = 2 + (b & 1)
                    offs = b >> 1
                    
                    if len(out) < offs or offs == 0:
                        if verbose: print(f"  ERROR at out={len(out)}: 110 offs={offs}")
                        return out
                    
                    R0 = offs
                    for _ in range(length):
                        out.append(out[-offs])
                    LWM = 1
            else:
                # 10: medium/long match
                offs = getgamma2()
                
                if (LWM == 0) and (offs == 2):
                    offs = R0
                    length = getgamma2()
                else:
                    if LWM == 0:
                        offs -= 3
                    else:
                        offs -= 2
                    offs = (offs << 8) | getbyte()
                    length = getgamma2()
                    
                    if offs >= 32000: length += 1
                    if offs >= 1280: length += 1
                    if offs < 128: length += 2
                    
                    R0 = offs
                
                if offs < 0 or len(out) < offs or offs == 0:
                    if verbose: print(f"  ERROR at out={len(out)}: 10 offs={offs}, R0={R0}")
                    return out
                
                for _ in range(length):
                    out.append(out[-offs])
                LWM = 1
        else:
            out.append(getbyte())
            LWM = 0
    
    return out

# Test both bit orders
for mode, msb in [("LSB-first", False), ("MSB-first", True)]:
    print(f"\n--- {mode} ---")
    result = apack_decompress(b0_data, 65536, msb_first=msb, verbose=True)
    print(f"Decompressed: {len(result)} bytes")
    if len(result) > 20:
        printable = ''.join(chr(b) if 32 <= b < 127 else '.' for b in result[:200])
        print(f"Text: {printable}")
    elif len(result) > 0:
        print(f"Hex: {result.hex()}")
        printable = ''.join(chr(b) if 32 <= b < 127 else '.' for b in result[:64])
        print(f"Text: {printable}")

# Try multiple variants of the decompressor to find the right one
print("\n--- Testing aPLib variants ---")

def apack_variant(src, max_out=65536, lwm_after_111=0, sub_lwm0=3, sub_lwm1=2):
    """MSB-first aPLib with configurable parameters."""
    src_pos = 0
    out = bytearray()
    tag = 0
    bits_left = 0
    R0 = -1
    LWM = 0
    
    def getbit():
        nonlocal tag, bits_left, src_pos
        if bits_left == 0:
            if src_pos >= len(src):
                return 0
            tag = src[src_pos]
            src_pos += 1
            bits_left = 8
        bit = (tag >> 7) & 1
        tag = (tag << 1) & 0xFF
        bits_left -= 1
        return bit
    
    def getbyte():
        nonlocal src_pos
        if src_pos >= len(src):
            return 0
        b = src[src_pos]
        src_pos += 1
        return b
    
    def getgamma2():
        result = 1
        while True:
            result = (result << 1) | getbit()
            if not getbit():
                break
        return result
    
    out.append(getbyte())
    
    for _ in range(500000):
        if len(out) >= max_out:
            break
            
        if getbit():
            if getbit():
                if getbit():
                    # 111
                    offs = 0
                    for _ in range(4):
                        offs = (offs << 1) | getbit()
                    if offs != 0:
                        if len(out) < offs:
                            return out
                        out.append(out[-offs])
                    else:
                        out.append(0x00)
                    LWM = lwm_after_111
                else:
                    # 110
                    b = getbyte()
                    if b == 0:
                        break
                    length = 2 + (b & 1)
                    offs = b >> 1
                    if len(out) < offs or offs == 0:
                        return out
                    R0 = offs
                    for _ in range(length):
                        out.append(out[-offs])
                    LWM = 1
            else:
                # 10
                offs = getgamma2()
                
                if (LWM == 0) and (offs == 2):
                    offs = R0
                    length = getgamma2()
                else:
                    if LWM == 0:
                        offs -= sub_lwm0
                    else:
                        offs -= sub_lwm1
                    offs = (offs << 8) | getbyte()
                    length = getgamma2()
                    
                    if offs >= 32000: length += 1
                    if offs >= 1280: length += 1
                    if offs < 128: length += 2
                    
                    R0 = offs
                
                if offs < 0 or (offs > 0 and len(out) < offs) or offs == 0:
                    return out
                
                for _ in range(length):
                    out.append(out[-offs])
                LWM = 1
        else:
            out.append(getbyte())
            LWM = 0
    
    return out

# Test different combos
best_len = 0
best_params = None
for lwm111 in [0, 1]:
    for sub0 in [2, 3]:
        for sub1 in [1, 2]:
            result = apack_variant(b0_data, 65536, lwm111, sub0, sub1)
            desc = f"lwm_111={lwm111} sub_lwm0={sub0} sub_lwm1={sub1}"
            if len(result) > best_len:
                best_len = len(result)
                best_params = desc
            if len(result) > 87:
                printable = ''.join(chr(b) if 32<=b<127 else '.' for b in result[:80])
                print(f"  {desc}: {len(result)} bytes → {printable[:60]}")
            elif len(result) >= 80:
                print(f"  {desc}: {len(result)} bytes")

print(f"\nBest: {best_params} → {best_len} bytes")

# Also try a different gamma2 that reads continue bit FIRST
def apack_altgamma(src, max_out=65536):
    """MSB-first aPLib with alternative gamma2 (read continue first)."""
    src_pos = 0
    out = bytearray()
    tag = 0
    bits_left = 0
    R0 = -1
    LWM = 0
    
    def getbit():
        nonlocal tag, bits_left, src_pos
        if bits_left == 0:
            if src_pos >= len(src): return 0
            tag = src[src_pos]; src_pos += 1; bits_left = 8
        bit = (tag >> 7) & 1
        tag = (tag << 1) & 0xFF
        bits_left -= 1
        return bit
    
    def getbyte():
        nonlocal src_pos
        if src_pos >= len(src): return 0
        b = src[src_pos]; src_pos += 1; return b
    
    def getgamma2_alt():
        """Alternative: read continue bit first, then data bit."""
        result = 1
        while getbit():
            result = (result << 1) | getbit()
        return result + 1  # shift to start at 2
    
    out.append(getbyte())
    
    for _ in range(500000):
        if len(out) >= max_out: break
        if getbit():
            if getbit():
                if getbit():
                    offs = 0
                    for _ in range(4):
                        offs = (offs << 1) | getbit()
                    if offs != 0:
                        if len(out) < offs: return out
                        out.append(out[-offs])
                    else:
                        out.append(0x00)
                    LWM = 0
                else:
                    b = getbyte()
                    if b == 0: break
                    length = 2 + (b & 1)
                    offs = b >> 1
                    if len(out) < offs or offs == 0: return out
                    R0 = offs
                    for _ in range(length):
                        out.append(out[-offs])
                    LWM = 1
            else:
                offs = getgamma2_alt()
                if (LWM == 0) and (offs == 2):
                    offs = R0
                    length = getgamma2_alt()
                else:
                    if LWM == 0: offs -= 3
                    else: offs -= 2
                    offs = (offs << 8) | getbyte()
                    length = getgamma2_alt()
                    if offs >= 32000: length += 1
                    if offs >= 1280: length += 1
                    if offs < 128: length += 2
                    R0 = offs
                if offs < 0 or (offs > 0 and len(out) < offs) or offs == 0: return out
                for _ in range(length):
                    out.append(out[-offs])
                LWM = 1
        else:
            out.append(getbyte())
            LWM = 0
    return out

result = apack_altgamma(b0_data, 65536)
print(f"\nAlt gamma2 (continue-first): {len(result)} bytes")
if len(result) > 50:
    printable = ''.join(chr(b) if 32<=b<127 else '.' for b in result[:80])
    print(f"  → {printable[:60]}")
