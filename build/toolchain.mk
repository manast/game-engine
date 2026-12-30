# Open Watcom Toolchain Configuration for DOS 16-bit
# This file is included by all makefiles

# Watcom path from environment variable (set by exportVarsForDOS.sh)
WATCOM = $(%WATCOM)

# Compiler: wcc for 16-bit real mode DOS
CC = wcc
# Flags: ml = large memory model, 0 = 8086 target, s = remove stack checks,
#        oc = disable call/ret optimization, os = optimize for space,
#        zc = place strings in code segment, zp1 = pack structs on 1-byte boundary
# -zu: SS is not always DGROUP. modex_draw_list() points SS:SP at the draw list,
# so everything that an interrupt handler calls has to be compiled with it.
CFLAGS = -ml -0 -s -zu -oc -os -zc -zp1 -i=engine/include
# ISR-critical code: prefer speed over size
CFLAGS_FAST = -ml -0 -s -zu -oc -ot -zc -zp1 -i=engine/include

# Code that only runs after retro_require_386() has passed
CFLAGS_386 = -ml -3 -s -zu -oc -ot -zc -zp1 -i=engine/include

# Linker. The 2 KB default stack is too small: sprite and MOD loading keep
# 1-4 KB buffers in locals, and stack checks are off (-s).
LD = wlink option stack=8192

# Library tool
LIBTOOL = wlib

# NASM assembler for 16-bit real mode
NASM = nasm
ASMFLAGS = -f obj -DMODEL_LARGE -Ox -w-label-redef-late -iengine/asm/modex/

# Output directories
OBJDIR = build/obj
LIBDIR = build/lib
BINDIR_OUT = build/bin

# Remove command
RM = rm -f
