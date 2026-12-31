# Skipstone: side-scrolling shooter

ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/games/skipstone
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
BINARY = $(BINDIR_OUT)/skip.exe
OBJS = $(OBJDIR_DEMO)/main.obj $(OBJDIR_DEMO)/game.obj $(OBJDIR_DEMO)/front.obj &
	$(OBJDIR_DEMO)/sound.obj $(OBJDIR_DEMO)/lake.obj $(OBJDIR_DEMO)/data.obj
SRC = games/skipstone/src
SHARED = $(SRC)/skip.h $(SRC)/art.h $(SRC)/effects.h $(SRC)/tune.h

all: .SYMBOLIC prebuild $(BINARY)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJDIR_DEMO)/main.obj: $(SRC)/main.c $(SHARED) &
		engine/include/retro/ring_scroll.h engine/include/retro/line_scroll.h &
		engine/include/retro/compiled_sprite.h
	$(CC) $(CFLAGS_386) -fo=$@ $(SRC)/main.c

$(OBJDIR_DEMO)/game.obj: $(SRC)/game.c $(SHARED)
	$(CC) $(CFLAGS_386) -fo=$@ $(SRC)/game.c

$(OBJDIR_DEMO)/front.obj: $(SRC)/front.c $(SHARED)
	$(CC) $(CFLAGS_386) -fo=$@ $(SRC)/front.c

$(OBJDIR_DEMO)/sound.obj: $(SRC)/sound.c $(SHARED) engine/include/retro/pcm_stream.h
	$(CC) $(CFLAGS_386) -fo=$@ $(SRC)/sound.c

$(OBJDIR_DEMO)/lake.obj: $(SRC)/lake.asm
	$(NASM) $(ASMFLAGS) -o $@ $(SRC)/lake.asm

# data.asm names the files in games/skipstone/data
$(OBJDIR_DEMO)/data.obj: $(SRC)/data.asm $(SRC)/art.h $(SRC)/tune.h $(SRC)/effects.h
	$(NASM) $(ASMFLAGS) -o $@ $(SRC)/data.asm

# main.c reads the sprites from the end of the program file
$(BINARY): $(OBJS) $(ENGINE_LIB) games/skipstone/data/sprites.bin
	$(LD) name $(BINARY) system dos file {$(OBJS)} library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet
	cat games/skipstone/data/sprites.bin >> $(BINARY)

clean: .SYMBOLIC
	$(RM) $(OBJS) $(BINARY)
