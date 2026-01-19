ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/sprite_demo
BINARY = $(BINDIR_OUT)/sprite_demo.exe
BINARY_MIN = $(BINDIR_OUT)/sprite_min.exe
BINARY_BATCH = $(BINDIR_OUT)/sprite_batch.exe
BINARY_SHOW = $(BINDIR_OUT)/showcase.exe
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib

OBJS = $(OBJDIR_DEMO)/main.obj
OBJS_MIN = $(OBJDIR_DEMO)/main_minimal.obj
OBJS_BATCH = $(OBJDIR_DEMO)/main_batch.obj
OBJS_SHOW = $(OBJDIR_DEMO)/main_showcase.obj

all: .SYMBOLIC prebuild $(BINARY)

minimal: .SYMBOLIC prebuild $(BINARY_MIN)

batch: .SYMBOLIC prebuild $(BINARY_BATCH)

showcase: .SYMBOLIC prebuild $(BINARY_SHOW)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJDIR_DEMO)/main.obj: demos/sprite_demo/src/main.c
	$(CC) $(CFLAGS) -fo=$@ demos/sprite_demo/src/main.c

$(OBJDIR_DEMO)/main_minimal.obj: demos/sprite_demo/src/main_minimal.c
	$(CC) $(CFLAGS) -fo=$@ demos/sprite_demo/src/main_minimal.c

$(OBJDIR_DEMO)/main_batch.obj: demos/sprite_demo/src/main_batch.c
	$(CC) $(CFLAGS) -fo=$@ demos/sprite_demo/src/main_batch.c

$(OBJDIR_DEMO)/main_showcase.obj: demos/sprite_demo/src/main_showcase.c
	$(CC) $(CFLAGS) -fo=$@ demos/sprite_demo/src/main_showcase.c

$(BINARY): $(OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file $(OBJS) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_MIN): $(OBJS_MIN) $(ENGINE_LIB)
	$(LD) name $(BINARY_MIN) system dos file $(OBJS_MIN) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_BATCH): $(OBJS_BATCH) $(ENGINE_LIB)
	$(LD) name $(BINARY_BATCH) system dos file $(OBJS_BATCH) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_SHOW): $(OBJS_SHOW) $(ENGINE_LIB)
	$(LD) name $(BINARY_SHOW) system dos file $(OBJS_SHOW) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJS)
	$(RM) $(BINARY)

ci: .SYMBOLIC all
