ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/sb_demo
BINARY = $(BINDIR_OUT)/sbdemo.exe
BINARY_CHECK = $(BINDIR_OUT)/mixcheck.exe
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
ASSETS_DST = $(BINDIR_OUT)/ASSETS
MODTEST_ASSET = $(ASSETS_DST)/MODTEST.MOD

OBJS = $(OBJDIR_DEMO)/main.obj
CHECK_OBJS = $(OBJDIR_DEMO)/mixer_check.obj

all: .SYMBOLIC prebuild $(MODTEST_ASSET) $(BINARY)

check: .SYMBOLIC prebuild $(BINARY_CHECK)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(MODTEST_ASSET): tools/generate_mod_test.py
	-mkdir -p $(ASSETS_DST)
	python3 tools/generate_mod_test.py $(MODTEST_ASSET)

$(OBJDIR_DEMO)/main.obj: demos/sb_demo/src/main.c &
	engine/include/retro/mod_player.h engine/include/retro/keyboard.h
	$(CC) $(CFLAGS) -fo=$@ demos/sb_demo/src/main.c

$(OBJDIR_DEMO)/mixer_check.obj: demos/sb_demo/src/mixer_check.c
	$(CC) $(CFLAGS) -fo=$@ demos/sb_demo/src/mixer_check.c

$(BINARY): $(OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file $(OBJS) library $(ENGINE_LIB) &
		libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

$(BINARY_CHECK): $(CHECK_OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY_CHECK) system dos file $(CHECK_OBJS) library $(ENGINE_LIB) &
		libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	$(RM) $(OBJS) $(CHECK_OBJS)
	$(RM) $(BINARY)
	$(RM) $(BINARY_CHECK)
	$(RM) $(MODTEST_ASSET)