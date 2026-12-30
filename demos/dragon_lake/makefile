# Dragon Lake: showcase of the scrolling and compiled sprite engine

ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/dragon_lake
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
BINARY = $(BINDIR_OUT)/dragon.exe
OBJS = $(OBJDIR_DEMO)/main.obj $(OBJDIR_DEMO)/data.obj
DATA = demos/dragon_lake/data

all: .SYMBOLIC prebuild $(BINARY)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJDIR_DEMO)/main.obj: demos/dragon_lake/src/main.c demos/dragon_lake/src/art.h &
		engine/include/retro/ring_scroll.h engine/include/retro/line_scroll.h &
		engine/include/retro/compiled_sprite.h
	$(CC) $(CFLAGS_386) -fo=$@ demos/dragon_lake/src/main.c

$(OBJDIR_DEMO)/data.obj: demos/dragon_lake/src/data.asm $(DATA)/sky0.bin $(DATA)/sky1.bin &
		$(DATA)/water.bin $(DATA)/ground.bin $(DATA)/sprite0.bin &
		$(DATA)/sprite1.bin $(DATA)/palette.bin
	$(NASM) $(ASMFLAGS) -o $@ demos/dragon_lake/src/data.asm

$(BINARY): $(OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file {$(OBJS)} library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJS) $(BINARY)
