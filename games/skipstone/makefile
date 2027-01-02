# Skipstone: side-scrolling shooter

ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/games/skipstone
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
BINARY = $(BINDIR_OUT)/skip.exe
OBJS = $(OBJDIR_DEMO)/main.obj $(OBJDIR_DEMO)/game.obj $(OBJDIR_DEMO)/front.obj $(OBJDIR_DEMO)/label.obj &
	$(OBJDIR_DEMO)/sound.obj $(OBJDIR_DEMO)/lake.obj $(OBJDIR_DEMO)/sky.obj $(OBJDIR_DEMO)/stage.obj
SRC = games/skipstone/src
SHARED = $(SRC)/skip.h $(SRC)/art.h $(SRC)/newart.h $(SRC)/effects.h $(SRC)/tune.h $(SRC)/packed.h
PACK = games/skipstone/data/skip.pak

all: .SYMBOLIC prebuild $(BINARY)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJDIR_DEMO)/main.obj: $(SRC)/main.c $(SRC)/dive.inc $(SHARED) games/skipstone/makefile &
		engine/include/retro/ring_scroll.h engine/include/retro/ring_strips.h &
		engine/include/retro/line_scroll.h &
		engine/include/retro/compiled_sprite.h
	$(CC) $(CFLAGS_386) -fo=$@ $(SRC)/main.c

$(OBJDIR_DEMO)/game.obj: $(SRC)/game.c $(SRC)/late_waves.inc $(SRC)/late_actions.inc $(SRC)/signatures.inc $(SHARED)
	$(CC) $(CFLAGS_386) -fo=$@ $(SRC)/game.c

$(OBJDIR_DEMO)/front.obj: $(SRC)/front.c $(SHARED)
	$(CC) $(CFLAGS_386) -fo=$@ $(SRC)/front.c

$(OBJDIR_DEMO)/sound.obj: $(SRC)/sound.c $(SHARED) engine/include/retro/pcm_stream.h
	$(CC) $(CFLAGS_386) -fo=$@ $(SRC)/sound.c

$(OBJDIR_DEMO)/lake.obj: $(SRC)/lake.asm
	$(NASM) $(ASMFLAGS) -o $@ $(SRC)/lake.asm

$(OBJDIR_DEMO)/sky.obj: $(SRC)/sky.asm engine/asm/modex/ring_strips.inc engine/asm/modex/ring_layout.inc
	$(NASM) $(ASMFLAGS) -o $@ $(SRC)/sky.asm

$(OBJDIR_DEMO)/label.obj: $(SRC)/label.c $(SHARED)
	$(CC) $(CFLAGS_386) -fo=$@ $(SRC)/label.c

$(OBJDIR_DEMO)/stage.obj: $(SRC)/stage.c $(SRC)/dive_load.inc $(SHARED) games/skipstone/makefile &
		engine/include/retro/ring_scroll.h engine/include/retro/pack.h
	$(CC) $(CFLAGS_386) -fo=$@ $(SRC)/stage.c

# stage.c reads the pack from the end of the program file. make_pack.py makes it.
$(BINARY): $(OBJS) $(ENGINE_LIB) $(PACK)
	$(LD) name $(BINARY) system dos file {$(OBJS)} library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet
	cat $(PACK) >> $(BINARY)

# Only the standalone camera study uses the 252-row variant.
!include engine/ring_pan.mk
CAVERN = $(BINDIR_OUT)/cavern.exe
STUDY = $(OBJDIR_DEMO)/cavern
cavern: .SYMBOLIC prebuild $(CAVERN)

$(STUDY).obj: games/skipstone/cavern/cavern.c $(SRC)/art.h engine/include/retro/ring_scroll.h
	$(CC) $(CFLAGS_386) -dRETRO_RING_MAX_ROWS=$(PAN_ROWS) -fo=$@ games/skipstone/cavern/cavern.c

$(CAVERN): $(STUDY).obj $(STUDY).dat $(PAN_OBJS) $(ENGINE_LIB)
	$(LD) name $(CAVERN) system dos file {$(STUDY).obj $(PAN_OBJS)} library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet
	cat $(STUDY).dat >> $(CAVERN)

clean: .SYMBOLIC
	$(RM) $(STUDY).obj $(STUDY).dat $(CAVERN)
	$(RM) $(OBJS) $(BINARY)
