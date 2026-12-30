#!/usr/bin/env python3
"""
A2M to A2P Converter - Pre-processes Adlib Tracker II .A2M files
for fast loading on DOS 16-bit targets.

The .A2M format uses APACK (v9-11) or LZH (v12-14) compression, where
the songdata (B0) decompresses to ~481KB. On a 16-bit CPU this takes
minutes. This tool decompresses everything at build time and writes
an uncompressed .A2P file that the DOS loader reads directly.

Usage:
    python3 a2m_convert.py INPUT.A2M [OUTPUT.A2P]
    python3 a2m_convert.py INPUT.A2M              # writes INPUT.A2P

A2P File Format (v1):
    Header (16 bytes):
        [0x00] magic "A2P\x1A"     (4 bytes)
        [0x04] a2p_version          (u8 = 1)
        [0x05] orig_ffver           (u8, original A2M version)
        [0x06] num_patterns         (u8)
        [0x07] num_blocks           (u8)
        [0x08] songdata_size        (u16 LE, = 16308)
        [0x0A] reserved             (6 bytes, zeros)
    Songdata (songdata_size bytes):
        Raw a2m_songdata_t struct (packed, matches Watcom -zp1 layout)
    Pattern blocks:
        For each block (0..num_blocks-1):
            8 * nm_tracks * patt_len * 6 bytes of compact pattern data
"""

import struct
import sys
import os


# ============================================================================
# APACK (aPLib) Decompressor - AT2 variant
# ============================================================================

class BitReader:
    """MSB-first bit reader for aPLib compressed data."""
    def __init__(self, src):
        self.src = src
        self.pos = 0
        self.tag = 0
        self.bits_left = 0

    def getbit(self):
        if self.bits_left == 0:
            if self.pos >= len(self.src):
                return 0
            self.tag = self.src[self.pos]
            self.pos += 1
            self.bits_left = 8
        bit = (self.tag >> 7) & 1
        self.tag = (self.tag << 1) & 0xFF
        self.bits_left -= 1
        return bit

    def getbyte(self):
        if self.pos >= len(self.src):
            return 0
        b = self.src[self.pos]
        self.pos += 1
        return b

    def getgamma2(self):
        result = 1
        while True:
            result = (result << 1) | self.getbit()
            if not self.getbit():
                break
        return result


def apack_decompress(src, max_out):
    """
    Decompress aPLib data using AT2's variant:
    - MSB-first bit reading
    - Always subtract 3 from gamma2 offset
    - "10" command does NOT set LWM=1
    - "110" end-of-stream when byte==0
    """
    br = BitReader(src)
    out = bytearray()
    R0 = -1
    LWM = 0

    # First byte is always a literal
    out.append(br.getbyte())

    while len(out) < max_out:
        if br.getbit():
            if br.getbit():
                if br.getbit():
                    # 111: Single-byte copy with 4-bit offset
                    offs = 0
                    for _ in range(4):
                        offs = (offs << 1) | br.getbit()
                    if offs != 0:
                        if len(out) < offs:
                            raise ValueError(f"111: offset {offs} > output {len(out)}")
                        out.append(out[-offs])
                    else:
                        out.append(0)
                    LWM = 0
                else:
                    # 110: Short match
                    b = br.getbyte()
                    if b == 0:
                        break  # End of stream
                    length = 2 + (b & 1)
                    offs = b >> 1
                    if len(out) < offs or offs == 0:
                        raise ValueError(f"110: invalid offset {offs}")
                    R0 = offs
                    for _ in range(length):
                        out.append(out[-offs])
                    LWM = 1
            else:
                # 10: Medium/long match
                offs = br.getgamma2()
                if LWM == 0 and offs == 2:
                    offs = R0
                    length = br.getgamma2()
                else:
                    offs -= 3
                    offs = (offs << 8) | br.getbyte()
                    length = br.getgamma2()
                    if offs >= 32000:
                        length += 1
                    if offs >= 1280:
                        length += 1
                    if offs < 128:
                        length += 2
                    R0 = offs
                if offs <= 0 or len(out) < offs:
                    raise ValueError(f"10: invalid offset {offs}, output={len(out)}")
                for _ in range(length):
                    out.append(out[-offs])
                # AT2: "10" does NOT set LWM=1
        else:
            # 0: Literal byte
            out.append(br.getbyte())
            LWM = 0

    return bytes(out)


# ============================================================================
# A2M File Parsing
# ============================================================================

A2M_MAGIC = b"_A2module_"
A2M_HEADER_SIZE = 84  # 10 + 4 + 1 + 1 + 4 + 64

# AT2 pattern constants
FULL_TRACKS = 20
FULL_ROWS = 256
CELL_SIZE = 6
PATTERNS_PER_BLOCK = 8
PATTERN_STRIDE = FULL_TRACKS * FULL_ROWS * CELL_SIZE  # 30720
TRACK_STRIDE = FULL_ROWS * CELL_SIZE  # 1536
BLOCK_TOTAL = PATTERNS_PER_BLOCK * PATTERN_STRIDE  # 245760

# V11 B0 offsets (verified from FM63B_RV.A2M)
V11_B0_PATTERN_ORDER = 469021
V11_B0_TEMPO = 469149
V11_B0_SPEED = 469150
V11_B0_COMMON_FLAG = 469151
V11_B0_PATT_LEN = 469152
V11_B0_NM_TRACKS = 469154
V11_B0_MACRO_SPEEDUP = 469155
V11_B0_FLAG_4OP = 469157
V11_B0_LOCK_FLAGS = 469158
V11_B0_TOTAL = 481822

# V12-14 B0 offsets (from Pascal tFIXED_SONGDATA)
V14_B0_PATTERN_ORDER = 1124381
V14_B0_TEMPO = 1124509
V14_B0_SPEED = 1124510
V14_B0_COMMON_FLAG = 1124511
V14_B0_PATT_LEN = 1124512
V14_B0_NM_TRACKS = 1124514
V14_B0_MACRO_SPEEDUP = 1124515
V14_B0_FLAG_4OP = 1124517
V14_B0_LOCK_FLAGS = 1124518
V14_B0_TOTAL = 1137182


def parse_a2m_header(data):
    """Parse A2M file header. Returns dict with fields."""
    if len(data) < A2M_HEADER_SIZE:
        raise ValueError("File too small for A2M header")

    magic = data[0:10]
    if magic != A2M_MAGIC:
        raise ValueError(f"Bad magic: {magic!r}")

    crc32 = struct.unpack_from('<I', data, 10)[0]
    ffver = data[14]
    patts = data[15]
    b0len = struct.unpack_from('<I', data, 16)[0]

    b1len = []
    for i in range(16):
        bl = struct.unpack_from('<I', data, 20 + i * 4)[0]
        b1len.append(bl)

    num_blocks = 1 if patts == 0 else ((patts - 1) // PATTERNS_PER_BLOCK + 1)

    return {
        'crc32': crc32,
        'ffver': ffver,
        'patts': patts,
        'b0len': b0len,
        'b1len': b1len,
        'num_blocks': num_blocks,
    }


def get_b0_offsets(ffver):
    """Get B0 field offsets for the given file format version."""
    if ffver <= 11:
        return {
            'pattern_order': V11_B0_PATTERN_ORDER,
            'tempo': V11_B0_TEMPO,
            'speed': V11_B0_SPEED,
            'common_flag': V11_B0_COMMON_FLAG,
            'patt_len': V11_B0_PATT_LEN,
            'nm_tracks': V11_B0_NM_TRACKS,
            'macro_speedup': V11_B0_MACRO_SPEEDUP,
            'flag_4op': V11_B0_FLAG_4OP,
            'lock_flags': V11_B0_LOCK_FLAGS,
            'total': V11_B0_TOTAL,
        }
    else:
        return {
            'pattern_order': V14_B0_PATTERN_ORDER,
            'tempo': V14_B0_TEMPO,
            'speed': V14_B0_SPEED,
            'common_flag': V14_B0_COMMON_FLAG,
            'patt_len': V14_B0_PATT_LEN,
            'nm_tracks': V14_B0_NM_TRACKS,
            'macro_speedup': V14_B0_MACRO_SPEEDUP,
            'flag_4op': V14_B0_FLAG_4OP,
            'lock_flags': V14_B0_LOCK_FLAGS,
            'total': V14_B0_TOTAL,
        }


# ============================================================================
# C Struct Layout (a2m_songdata_t with -zp1 packing)
# ============================================================================

# Field offsets in the packed a2m_songdata_t struct:
#   0:     songname[43]
#   43:    composer[43]
#   86:    instr_names[255][43]  = 10965
#   11051: instr_data[255][14]   = 3570
#   14621: instr_macros[255][6]  = 1530
#   16151: pattern_order[128]
#   16279: tempo (u8)
#   16280: speed (u8)
#   16281: common_flag (u8)
#   16282: patt_len (u16 LE)
#   16284: nm_tracks (u8)
#   16285: macro_speedup (u16 LE)
#   16287: flag_4op (u8)
#   16288: lock_flags[20]
#   16308: end

SONGDATA_SIZE = 16308

C_OFF_SONGNAME = 0
C_OFF_COMPOSER = 43
C_OFF_INSTR_NAMES = 86
C_OFF_INSTR_DATA = 11051
C_OFF_INSTR_MACROS = 14621
C_OFF_PATTERN_ORDER = 16151
C_OFF_TEMPO = 16279
C_OFF_SPEED = 16280
C_OFF_COMMON_FLAG = 16281
C_OFF_PATT_LEN = 16282
C_OFF_NM_TRACKS = 16284
C_OFF_MACRO_SPEEDUP = 16285
C_OFF_FLAG_4OP = 16287
C_OFF_LOCK_FLAGS = 16288


def build_songdata(b0_data, offsets):
    """
    Extract songdata fields from decompressed B0 and build the
    a2m_songdata_t struct in packed binary format.
    """
    sd = bytearray(SONGDATA_SIZE)

    # First 14621 bytes: songname + composer + instr_names + instr_data
    # These are contiguous in both Pascal and C struct layouts
    first_block = min(14621, len(b0_data))
    sd[0:first_block] = b0_data[0:first_block]

    # Bytes 14621-16150: instr_macros (1530 bytes) - leave as zeros
    # (macros not supported yet, and Pascal's tREGISTER_TABLE is huge)

    # Pattern order (128 bytes)
    po_off = offsets['pattern_order']
    if po_off + 128 <= len(b0_data):
        sd[C_OFF_PATTERN_ORDER:C_OFF_PATTERN_ORDER + 128] = b0_data[po_off:po_off + 128]

    # Tempo
    t_off = offsets['tempo']
    if t_off < len(b0_data):
        sd[C_OFF_TEMPO] = b0_data[t_off]

    # Speed
    s_off = offsets['speed']
    if s_off < len(b0_data):
        sd[C_OFF_SPEED] = b0_data[s_off]

    # Common flag
    cf_off = offsets['common_flag']
    if cf_off < len(b0_data):
        sd[C_OFF_COMMON_FLAG] = b0_data[cf_off]

    # Pattern length (u16 LE)
    pl_off = offsets['patt_len']
    if pl_off + 2 <= len(b0_data):
        sd[C_OFF_PATT_LEN:C_OFF_PATT_LEN + 2] = b0_data[pl_off:pl_off + 2]

    # Number of tracks
    nt_off = offsets['nm_tracks']
    if nt_off < len(b0_data):
        sd[C_OFF_NM_TRACKS] = b0_data[nt_off]

    # Macro speedup (u16 LE)
    ms_off = offsets['macro_speedup']
    if ms_off + 2 <= len(b0_data):
        sd[C_OFF_MACRO_SPEEDUP:C_OFF_MACRO_SPEEDUP + 2] = b0_data[ms_off:ms_off + 2]

    # Flag 4op
    f4_off = offsets['flag_4op']
    if f4_off < len(b0_data):
        sd[C_OFF_FLAG_4OP] = b0_data[f4_off]

    # Lock flags (20 bytes)
    lf_off = offsets['lock_flags']
    if lf_off + 20 <= len(b0_data):
        sd[C_OFF_LOCK_FLAGS:C_OFF_LOCK_FLAGS + 20] = b0_data[lf_off:lf_off + 20]

    return bytes(sd)


def extract_compact_patterns(b1_data, nm_tracks, patt_len):
    """
    Extract compact pattern data from decompressed B1 block.

    AT2 stores: 8 patterns × 20 tracks × 256 rows × 6 bytes = 245760 bytes
    Compact:    8 patterns × nm_tracks × patt_len × 6 bytes

    Layout is tracks-major: pattern → track → row
    """
    compact_size = PATTERNS_PER_BLOCK * nm_tracks * patt_len * CELL_SIZE
    compact = bytearray(compact_size)

    for p in range(PATTERNS_PER_BLOCK):
        for t in range(nm_tracks):
            # Source: AT2 layout
            src_off = p * PATTERN_STRIDE + t * TRACK_STRIDE
            # Destination: compact layout
            dst_off = (p * nm_tracks + t) * patt_len * CELL_SIZE
            # Copy patt_len rows
            nbytes = patt_len * CELL_SIZE
            if src_off + nbytes <= len(b1_data):
                compact[dst_off:dst_off + nbytes] = b1_data[src_off:src_off + nbytes]

    return bytes(compact)


# ============================================================================
# A2P File Writing
# ============================================================================

A2P_MAGIC = b"A2P\x1A"
A2P_VERSION = 1
A2P_HEADER_SIZE = 16


def write_a2p(output_path, header, songdata_bytes, pattern_blocks):
    """Write the A2P file."""
    nm_tracks = songdata_bytes[C_OFF_NM_TRACKS]
    patt_len = struct.unpack_from('<H', songdata_bytes, C_OFF_PATT_LEN)[0]

    # Apply defaults for validation
    if nm_tracks == 0:
        nm_tracks = 9
    if patt_len == 0:
        patt_len = 64

    with open(output_path, 'wb') as f:
        # A2P Header (16 bytes)
        a2p_hdr = bytearray(A2P_HEADER_SIZE)
        a2p_hdr[0:4] = A2P_MAGIC
        a2p_hdr[4] = A2P_VERSION
        a2p_hdr[5] = header['ffver']
        a2p_hdr[6] = header['patts']
        a2p_hdr[7] = header['num_blocks']
        struct.pack_into('<H', a2p_hdr, 8, SONGDATA_SIZE)
        # bytes 10-15: reserved (zeros)
        f.write(a2p_hdr)

        # Songdata
        f.write(songdata_bytes)

        # Pattern blocks
        for block_data in pattern_blocks:
            f.write(block_data)

    total_size = A2P_HEADER_SIZE + SONGDATA_SIZE
    for b in pattern_blocks:
        total_size += len(b)

    return total_size


# ============================================================================
# Main Conversion
# ============================================================================

def convert_a2m_to_a2p(input_path, output_path):
    """Convert an A2M file to A2P format."""
    print(f"Reading {input_path}...")
    with open(input_path, 'rb') as f:
        data = f.read()

    print(f"  File size: {len(data)} bytes")

    # Parse header
    header = parse_a2m_header(data)
    print(f"  Version: {header['ffver']}")
    print(f"  Patterns: {header['patts']}")
    print(f"  Blocks: {header['num_blocks']}")
    print(f"  B0 compressed: {header['b0len']} bytes")

    if header['ffver'] < 9 or header['ffver'] > 14:
        raise ValueError(f"Unsupported A2M version {header['ffver']} (need 9-14)")

    if header['ffver'] >= 12:
        raise ValueError(f"LZH compression (v{header['ffver']}) not yet supported. "
                        f"Only APACK (v9-11) is supported.")

    offsets = get_b0_offsets(header['ffver'])

    # Decompress B0 (songdata)
    b0_src = data[A2M_HEADER_SIZE:A2M_HEADER_SIZE + header['b0len']]
    print(f"  Decompressing B0 ({header['b0len']} -> ~{offsets['total']} bytes)...")
    b0_data = apack_decompress(b0_src, offsets['total'])
    print(f"  B0 decompressed: {len(b0_data)} bytes")

    # Extract songdata
    songdata = build_songdata(b0_data, offsets)

    # Read back key fields for display
    tempo = songdata[C_OFF_TEMPO]
    speed = songdata[C_OFF_SPEED]
    patt_len = struct.unpack_from('<H', songdata, C_OFF_PATT_LEN)[0]
    nm_tracks = songdata[C_OFF_NM_TRACKS]

    if patt_len == 0:
        patt_len = 64
    if nm_tracks == 0:
        nm_tracks = 9

    songname = songdata[1:songdata[0] + 1].decode('ascii', errors='replace') if songdata[0] > 0 else ""
    print(f"  Song: {songname!r}")
    print(f"  Tempo={tempo} Speed={speed} PattLen={patt_len} Tracks={nm_tracks}")

    # Decompress pattern blocks
    pattern_blocks = []
    offset = A2M_HEADER_SIZE + header['b0len']

    for i in range(header['num_blocks']):
        b1len = header['b1len'][i]
        if b1len == 0:
            # Empty block - write zeros
            block_size = PATTERNS_PER_BLOCK * nm_tracks * patt_len * CELL_SIZE
            pattern_blocks.append(bytes(block_size))
            continue

        b1_src = data[offset:offset + b1len]
        print(f"  Decompressing B1[{i}] ({b1len} -> {BLOCK_TOTAL} bytes)...")
        b1_data = apack_decompress(b1_src, BLOCK_TOTAL)
        print(f"  B1[{i}] decompressed: {len(b1_data)} bytes")

        compact = extract_compact_patterns(b1_data, nm_tracks, patt_len)
        pattern_blocks.append(compact)
        print(f"  B1[{i}] compact: {len(compact)} bytes")

        offset += b1len

    # Write A2P file
    print(f"\nWriting {output_path}...")
    total_size = write_a2p(output_path, header, songdata, pattern_blocks)
    print(f"  Output size: {total_size} bytes")

    # Summary
    print(f"\nConversion complete:")
    print(f"  {input_path} ({len(data)} bytes, v{header['ffver']})")
    print(f"  -> {output_path} ({total_size} bytes, pre-processed)")
    print(f"  Ratio: {total_size / len(data):.1f}x (uncompressed for instant DOS loading)")


def main():
    if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'):
        print("Usage: a2m_convert.py INPUT.A2M [OUTPUT.A2P]")
        print("Converts A2M files to pre-processed A2P format for fast DOS loading.")
        sys.exit(0 if sys.argv[1:] else 1)

    input_path = sys.argv[1]
    if len(sys.argv) >= 3:
        output_path = sys.argv[2]
    else:
        base, _ = os.path.splitext(input_path)
        output_path = base + '.A2P'

    if not os.path.exists(input_path):
        print(f"Error: {input_path} not found", file=sys.stderr)
        sys.exit(1)

    try:
        convert_a2m_to_a2p(input_path, output_path)
    except Exception as e:
        print(f"Error: {e}", file=sys.stderr)
        sys.exit(1)


if __name__ == '__main__':
    main()
