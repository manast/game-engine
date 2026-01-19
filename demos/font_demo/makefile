ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/font_demo
BINARY = $(BINDIR_OUT)/font_demo.exe
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib

OBJS = $(OBJDIR_DEMO)/main_new.obj

all: .SYMBOLIC prebuild $(BINARY)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJDIR_DEMO)/main_new.obj: demos/font_demo/src/main_new.c
	$(CC) $(CFLAGS) -fo=$@ demos/font_demo/src/main_new.c

$(BINARY): $(OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file $(OBJS) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJS)
	$(RM) $(BINARY)

ci: .SYMBOLIC all
