# Shmup Pack Demo Makefile
# Vertical shooter using Space Shooter asset pack

ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/shmup_pack
BINARY = $(BINDIR_OUT)/shmup.exe
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
ASSETS_SRC = demos/shmup_pack/assets
ASSETS_DST = $(BINDIR_OUT)/ASSETS

OBJS = $(OBJDIR_DEMO)/main.obj

all: .SYMBOLIC prebuild $(BINARY) copy_assets

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)
	-mkdir -p $(ASSETS_DST)

$(OBJDIR_DEMO)/main.obj: demos/shmup_pack/src/main.c
	$(CC) $(CFLAGS) -fo=$@ demos/shmup_pack/src/main.c

$(BINARY): $(OBJS) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file $(OBJS) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

copy_assets: .SYMBOLIC
	cp $(ASSETS_SRC)/tiles.bin $(ASSETS_DST)/TILES.BIN
	cp $(ASSETS_SRC)/tiles.pal $(ASSETS_DST)/TILES.PAL
	cp $(ASSETS_SRC)/player.bin $(ASSETS_DST)/PLAYER.BIN
	cp $(ASSETS_SRC)/player.pal $(ASSETS_DST)/PLAYER.PAL

clean: .SYMBOLIC
	$(RM) $(OBJS)
	$(RM) $(BINARY)
	$(RM) -r $(ASSETS_DST)
