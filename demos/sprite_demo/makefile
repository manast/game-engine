ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/sprite_demo
BINARY = $(BINDIR_OUT)/sprite_demo.exe
BINARY_MIN = $(BINDIR_OUT)/sprite_min.exe
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib

OBJS = $(OBJDIR_DEMO)/main.obj
OBJS_MIN = $(OBJDIR_DEMO)/main_minimal.obj

all: .SYMBOLIC prebuild $(BINARY)

minimal: .SYMBOLIC prebuild $(BINARY_MIN)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJDIR_DEMO)/main.obj: demos/sprite_demo/src/main.c
	$(CC) $(CFLAGS) -fo=$@ demos/sprite_demo/src/main.c

$(OBJDIR_DEMO)/main_minimal.obj: demos/sprite_demo/src/main_minimal.c
	$(CC) $(CFLAGS) -fo=$@ demos/sprite_demo/src/main_minimal.c

$(BINARY): $(OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file $(OBJS) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_MIN): $(OBJS_MIN) $(ENGINE_LIB)
	$(LD) name $(BINARY_MIN) system dos file $(OBJS_MIN) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJS)
	$(RM) $(BINARY)

ci: .SYMBOLIC all
