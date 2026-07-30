ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/gus_demo
BINARY = $(BINDIR_OUT)/gusdemo.exe
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
ASSETS_DST = $(BINDIR_OUT)/ASSETS
MODTEST_ASSET = $(ASSETS_DST)/MODTEST.MOD

OBJS = $(OBJDIR_DEMO)/main.obj

all: .SYMBOLIC prebuild $(MODTEST_ASSET) $(BINARY)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(MODTEST_ASSET): tools/generate_mod_test.py
	-mkdir -p $(ASSETS_DST)
	python3 tools/generate_mod_test.py $(MODTEST_ASSET)

$(OBJDIR_DEMO)/main.obj: demos/gus_demo/src/main.c &
	engine/include/retro/gus.h engine/include/retro/mod_player.h &
	engine/include/retro/keyboard.h
	$(CC) $(CFLAGS) -fo=$@ demos/gus_demo/src/main.c

$(BINARY): $(OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file $(OBJS) library $(ENGINE_LIB) &
		libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJS)
	$(RM) $(BINARY)
	$(RM) $(MODTEST_ASSET)