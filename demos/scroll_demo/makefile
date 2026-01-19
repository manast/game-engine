ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/scroll_demo
BINARY = $(BINDIR_OUT)/scroll_demo.exe
BINARY_INF = $(BINDIR_OUT)/scroll_inf.exe
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib

OBJS = $(OBJDIR_DEMO)/main.obj
OBJS_INF = $(OBJDIR_DEMO)/main_infinite.obj

all: .SYMBOLIC prebuild $(BINARY)

infinite: .SYMBOLIC prebuild $(BINARY_INF)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJDIR_DEMO)/main.obj: demos/scroll_demo/src/main.c
	$(CC) $(CFLAGS) -fo=$@ demos/scroll_demo/src/main.c

$(OBJDIR_DEMO)/main_infinite.obj: demos/scroll_demo/src/main_infinite.c
	$(CC) $(CFLAGS) -fo=$@ demos/scroll_demo/src/main_infinite.c

$(BINARY): $(OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file $(OBJS) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_INF): $(OBJS_INF) $(ENGINE_LIB)
	$(LD) name $(BINARY_INF) system dos file $(OBJS_INF) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJS)
	$(RM) $(BINARY)

ci: .SYMBOLIC all
