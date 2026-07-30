# Benchmark Demo Makefile

ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/benchmark
BINARY = $(BINDIR_OUT)/benchmark.exe
BINARY_VRAM = $(BINDIR_OUT)/benchvram.exe
BINARY_MIN = $(BINDIR_OUT)/benchmin.exe
BINARY_BATCH = $(BINDIR_OUT)/batchbm.exe
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib

OBJS = $(OBJDIR_DEMO)/main.obj
OBJS_VRAM = $(OBJDIR_DEMO)/bench_vram_ram.obj
OBJS_MIN = $(OBJDIR_DEMO)/bench_minimal.obj $(OBJDIR_DEMO)/bench_asm.obj
OBJS_BATCH = $(OBJDIR_DEMO)/bench_sprite_batch.obj

all: .SYMBOLIC prebuild $(BINARY) $(BINARY_VRAM) $(BINARY_MIN) $(BINARY_BATCH)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJDIR_DEMO)/main.obj: demos/benchmark/src/main.c
	$(CC) $(CFLAGS) -fo=$@ demos/benchmark/src/main.c

$(OBJDIR_DEMO)/bench_vram_ram.obj: demos/benchmark/src/bench_vram_ram.c
	$(CC) $(CFLAGS) -fo=$@ demos/benchmark/src/bench_vram_ram.c

$(OBJDIR_DEMO)/bench_minimal.obj: demos/benchmark/src/bench_minimal.c
	$(CC) $(CFLAGS) -fo=$@ demos/benchmark/src/bench_minimal.c

$(OBJDIR_DEMO)/bench_sprite_batch.obj: demos/benchmark/src/bench_sprite_batch.c &
		engine/include/retro/sprite_batch.h engine/include/retro/modex_sprite_blit.h
	$(CC) $(CFLAGS) -fo=$@ demos/benchmark/src/bench_sprite_batch.c

$(OBJDIR_DEMO)/bench_asm.obj: demos/benchmark/src/bench_asm.asm
	$(NASM) $(ASMFLAGS) -o $@ demos/benchmark/src/bench_asm.asm

$(BINARY): $(OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file $(OBJS) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_VRAM): $(OBJS_VRAM)
	$(LD) name $(BINARY_VRAM) system dos file $(OBJS_VRAM) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_MIN): $(OBJS_MIN)
	$(LD) name $(BINARY_MIN) system dos file {$(OBJS_MIN)} libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_BATCH): $(OBJS_BATCH) $(ENGINE_LIB)
	$(LD) name $(BINARY_BATCH) system dos file $(OBJS_BATCH) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJS)
	$(RM) $(OBJS_VRAM)
	$(RM) $(OBJS_MIN)
	$(RM) $(OBJS_BATCH)
	$(RM) $(BINARY)
	$(RM) $(BINARY_VRAM)
	$(RM) $(BINARY_MIN)
	$(RM) $(BINARY_BATCH)

ci: .SYMBOLIC all
