# Benchmark Demo Makefile

ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/benchmark
BINARY_VRAM = $(BINDIR_OUT)/benchvram.exe
BINARY_MIN = $(BINDIR_OUT)/benchmin.exe
BINARY_BATCH = $(BINDIR_OUT)/batchbm.exe
BINARY_RING = $(BINDIR_OUT)/ringtest.exe
BINARY_VERT = $(BINDIR_OUT)/ringvert.exe
BINARY_PAN = $(BINDIR_OUT)/ringpan.exe
BINARY_RING124 = $(BINDIR_OUT)/ring124.exe
BINARY_TILES = $(BINDIR_OUT)/tilesize.exe
BINARY_PACK = $(BINDIR_OUT)/packtest.exe
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib

OBJS_VRAM = $(OBJDIR_DEMO)/bench_vram_ram.obj
OBJS_MIN = $(OBJDIR_DEMO)/bench_minimal.obj $(OBJDIR_DEMO)/bench_asm.obj
OBJS_BATCH = $(OBJDIR_DEMO)/bench_sprite_batch.obj
OBJS_RING = $(OBJDIR_DEMO)/test_ring_scroll.obj $(OBJDIR_DEMO)/test_ring_strips.obj
OBJS_VERT = $(OBJDIR_DEMO)/test_ring_vertical.obj
OBJS_PAN = $(OBJDIR_DEMO)/test_pan.obj $(PAN_OBJS)
OBJS_RING124 = $(OBJDIR_DEMO)/test_ring124.obj
OBJS_TILES = $(OBJDIR_DEMO)/bench_tile_size.obj $(OBJDIR_DEMO)/bench_tile_edge.obj
OBJS_PACK = $(OBJDIR_DEMO)/test_pack.obj

all: .SYMBOLIC prebuild $(BINARY_VRAM) $(BINARY_MIN) $(BINARY_BATCH) $(BINARY_RING) $(BINARY_VERT) $(BINARY_RING124) $(BINARY_PAN) $(BINARY_PACK) $(BINARY_TILES)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJDIR_DEMO)/bench_vram_ram.obj: demos/benchmark/src/bench_vram_ram.c
	$(CC) $(CFLAGS) -fo=$@ demos/benchmark/src/bench_vram_ram.c

$(OBJDIR_DEMO)/bench_minimal.obj: demos/benchmark/src/bench_minimal.c
	$(CC) $(CFLAGS) -fo=$@ demos/benchmark/src/bench_minimal.c

$(OBJDIR_DEMO)/bench_sprite_batch.obj: demos/benchmark/src/bench_sprite_batch.c &
		engine/include/retro/sprite_batch.h engine/include/retro/modex_sprite_blit.h
	$(CC) $(CFLAGS) -fo=$@ demos/benchmark/src/bench_sprite_batch.c

$(OBJDIR_DEMO)/test_ring_strips.obj: demos/benchmark/src/test_ring_strips.asm &
		engine/asm/modex/ring_strips.inc engine/asm/modex/ring_layout.inc
	$(NASM) $(ASMFLAGS) -o $@ demos/benchmark/src/test_ring_strips.asm

$(OBJDIR_DEMO)/test_ring_scroll.obj: demos/benchmark/src/test_ring_scroll.c &
		engine/include/retro/ring_strips.h engine/include/retro/ring_scroll.h engine/include/retro/line_scroll.h
	$(CC) $(CFLAGS) -dTEST_STRIPS -fo=$@ demos/benchmark/src/test_ring_scroll.c

$(OBJS_VERT): demos/benchmark/src/test_ring_vertical.c &
		engine/include/retro/ring_scroll.h engine/include/retro/line_scroll.h
	$(CC) $(CFLAGS_386) -fo=$@ demos/benchmark/src/test_ring_vertical.c

# A 200-line viewport with 52 rows of vertical travel. Only this test
# links the taller variant. Keep the standard library at 200 rows.
!include engine/ring_pan.mk

$(OBJDIR_DEMO)/test_pan.obj: demos/benchmark/src/test_ring_scroll.c engine/include/retro/ring_scroll.h
	$(CC) $(CFLAGS) -dSKY_ROWS=$(PAN_ROWS) -dRETRO_RING_MAX_ROWS=$(PAN_ROWS) -fo=$@ demos/benchmark/src/test_ring_scroll.c

$(BINARY_PAN): $(OBJS_PAN) $(ENGINE_LIB)
	$(LD) name $(BINARY_PAN) system dos file {$(OBJS_PAN)} library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Check a second height in the complete scroller, including both games' layout.
$(OBJS_RING124): demos/benchmark/src/test_ring_scroll.c &
		engine/include/retro/ring_scroll.h engine/include/retro/line_scroll.h
	$(CC) $(CFLAGS) -dSKY_ROWS=124 -fo=$@ demos/benchmark/src/test_ring_scroll.c

$(OBJDIR_DEMO)/test_pack.obj: demos/benchmark/src/test_pack.c engine/include/retro/pack.h
	$(CC) $(CFLAGS) -fo=$@ demos/benchmark/src/test_pack.c

$(OBJDIR_DEMO)/bench_asm.obj: demos/benchmark/src/bench_asm.asm
	$(NASM) $(ASMFLAGS) -o $@ demos/benchmark/src/bench_asm.asm

$(BINARY_VRAM): $(OBJS_VRAM)
	$(LD) name $(BINARY_VRAM) system dos file $(OBJS_VRAM) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_MIN): $(OBJS_MIN)
	$(LD) name $(BINARY_MIN) system dos file {$(OBJS_MIN)} libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_BATCH): $(OBJS_BATCH) $(ENGINE_LIB)
	$(LD) name $(BINARY_BATCH) system dos file $(OBJS_BATCH) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_RING): $(OBJS_RING) $(ENGINE_LIB)
	$(LD) name $(BINARY_RING) system dos file {$(OBJS_RING)} library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_VERT): $(OBJS_VERT) $(ENGINE_LIB)
	$(LD) name $(BINARY_VERT) system dos file $(OBJS_VERT) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_RING124): $(OBJS_RING124) $(ENGINE_LIB)
	$(LD) name $(BINARY_RING124) system dos file $(OBJS_RING124) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(OBJDIR_DEMO)/bench_tile_size.obj: demos/benchmark/src/bench_tile_size.c engine/include/retro/modex.h
	$(CC) $(CFLAGS) -fo=$@ demos/benchmark/src/bench_tile_size.c

$(OBJDIR_DEMO)/bench_tile_edge.obj: demos/benchmark/src/bench_tile_edge.asm
	$(NASM) $(ASMFLAGS) -o $@ demos/benchmark/src/bench_tile_edge.asm

$(BINARY_TILES): $(OBJS_TILES) $(ENGINE_LIB)
	$(LD) name $(BINARY_TILES) system dos file {$(OBJS_TILES)} library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_PACK): $(OBJS_PACK) $(ENGINE_LIB)
	$(LD) name $(BINARY_PACK) system dos file $(OBJS_PACK) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJS_TILES)
	$(RM) $(BINARY_TILES)
	$(RM) $(OBJS_VRAM)
	$(RM) $(OBJS_MIN)
	$(RM) $(OBJS_BATCH)
	$(RM) $(BINARY_VRAM)
	$(RM) $(BINARY_MIN)
	$(RM) $(BINARY_BATCH)
	$(RM) $(OBJS_RING)
	$(RM) $(BINARY_RING)
	$(RM) $(OBJS_VERT)
	$(RM) $(BINARY_VERT)
	$(RM) $(OBJS_RING124)
	$(RM) $(BINARY_RING124)
	$(RM) $(OBJDIR_DEMO)/test_pan.obj
	$(RM) $(BINARY_PAN)
	$(RM) $(OBJS_PACK)
	$(RM) $(BINARY_PACK)

ci: .SYMBOLIC all
