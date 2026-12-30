# Skipstone: side-scrolling shooter

ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/games/skipstone
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
BINARY = $(BINDIR_OUT)/skip.exe
OBJS = $(OBJDIR_DEMO)/main.obj $(OBJDIR_DEMO)/data.obj
DATA = games/skipstone/data

all: .SYMBOLIC prebuild $(BINARY)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJDIR_DEMO)/main.obj: games/skipstone/src/main.c games/skipstone/src/art.h &
		engine/include/retro/ring_scroll.h engine/include/retro/line_scroll.h &
		engine/include/retro/compiled_sprite.h
	$(CC) $(CFLAGS_386) -fo=$@ games/skipstone/src/main.c

$(OBJDIR_DEMO)/data.obj: games/skipstone/src/data.asm $(DATA)/sky0.bin $(DATA)/sky1.bin &
		$(DATA)/water.bin $(DATA)/ground.bin $(DATA)/sprite0.bin &
		$(DATA)/sprite1.bin $(DATA)/palette.bin
	$(NASM) $(ASMFLAGS) -o $@ games/skipstone/src/data.asm

$(BINARY): $(OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file {$(OBJS)} library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJS) $(BINARY)
