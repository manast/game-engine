ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/starter_game
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
BINARY = $(BINDIR_OUT)/starter.exe
OBJECT = $(OBJDIR_DEMO)/main.obj

all: .SYMBOLIC prebuild $(BINARY)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJECT): demos/starter_game/src/main.c
	$(CC) $(CFLAGS) -fo=$@ demos/starter_game/src/main.c

$(BINARY): $(OBJECT) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file $(OBJECT) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJECT) $(BINARY)
