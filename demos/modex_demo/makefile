ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/modex_demo
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
# Third-party art that is not in the repository. Without it pageflip builds but
# needs its files in build/bin/ASSETS.
SHMUP_ASSETS = demos/shmup_pack/assets
ASSETS_DST = $(BINDIR_OUT)/ASSETS
MODTEST_ASSET = $(ASSETS_DST)/MODTEST.MOD

# Main demo
BINARY_MAIN = $(BINDIR_OUT)/modex.exe
OBJ_MAIN = $(OBJDIR_DEMO)/main.obj

# Current demos
BINARY_PARALLAX = $(BINDIR_OUT)/parallax.exe
BINARY_MODTEST = $(BINDIR_OUT)/modtest.exe
BINARY_RPGDEPTH = $(BINDIR_OUT)/rpgdepth.exe

OBJ_PARALLAX = $(OBJDIR_DEMO)/parallax_demo.obj
OBJ_MODTEST = $(OBJDIR_DEMO)/mod_test.obj
OBJ_RPGDEPTH = $(OBJDIR_DEMO)/topdown_depth.obj

all: .SYMBOLIC prebuild $(BINARY_MAIN)

demos: .SYMBOLIC all parallax rpgdepth pageflip demo1942 modtest filetest tilescrl pflip

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

# Main demo
$(OBJDIR_DEMO)/main.obj: demos/modex_demo/src/main.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/main.c

$(BINARY_MAIN): $(OBJ_MAIN) $(ENGINE_LIB)
	$(LD) name $(BINARY_MAIN) system dos file $(OBJ_MAIN) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Horizontal split-screen parallax technical demo
parallax: .SYMBOLIC prebuild $(BINARY_PARALLAX)

$(OBJDIR_DEMO)/parallax_demo.obj: demos/modex_demo/src/parallax_demo.c &
	engine/include/retro/modex_tilemap.h engine/include/retro/modex_blit.h &
	engine/include/retro/modex_band_scroller.h &
	engine/include/retro/modex_sprite_blit.h engine/include/retro/splitscreen.h &
	engine/include/retro/sprite_batch.h engine/include/retro/sprite_load.h &
	engine/include/retro/pageflip.h
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/parallax_demo.c

$(BINARY_PARALLAX): $(OBJ_PARALLAX) $(ENGINE_LIB)
	$(LD) name $(BINARY_PARALLAX) system dos file $(OBJ_PARALLAX) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Top-down 2.5D RPG depth and room lifecycle demo
rpgdepth: .SYMBOLIC prebuild $(BINARY_RPGDEPTH)

$(OBJDIR_DEMO)/topdown_depth.obj: demos/modex_demo/src/topdown_depth.c &
	engine/include/retro/depth_scene.h engine/include/retro/depth_sprite.h &
	engine/include/retro/font.h engine/include/retro/level.h &
	engine/include/retro/modex_surface.h engine/include/retro/modex_tilemap.h &
	engine/include/retro/npc.h engine/include/retro/pageflip.h &
	engine/include/retro/splitscreen.h engine/include/retro/sprite_batch.h &
	engine/include/retro/world.h
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/topdown_depth.c

$(BINARY_RPGDEPTH): $(OBJ_RPGDEPTH) $(ENGINE_LIB)
	$(LD) name $(BINARY_RPGDEPTH) system dos file $(OBJ_RPGDEPTH) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# MOD/SFX Sound Blaster validation harness
modtest: .SYMBOLIC prebuild $(MODTEST_ASSET) $(BINARY_MODTEST)

$(MODTEST_ASSET): tools/generate_mod_test.py
	-mkdir -p $(ASSETS_DST)
	python3 tools/generate_mod_test.py $(MODTEST_ASSET)

$(OBJDIR_DEMO)/mod_test.obj: demos/modex_demo/src/mod_test.c &
	engine/include/retro/mod_player.h engine/include/retro/keyboard.h
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/mod_test.c

$(BINARY_MODTEST): $(OBJ_MODTEST) $(ENGINE_LIB)
	$(LD) name $(BINARY_MODTEST) system dos file $(OBJ_MODTEST) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# File Loader test - loads tiles and sprites from disk
BINARY_FILETEST = $(BINDIR_OUT)/filetst.exe
OBJ_FILETEST = $(OBJDIR_DEMO)/test_file_loader.obj

filetest: .SYMBOLIC prebuild $(BINARY_FILETEST)

$(OBJDIR_DEMO)/test_file_loader.obj: demos/modex_demo/src/test_file_loader.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/test_file_loader.c

$(BINARY_FILETEST): $(OBJ_FILETEST) $(ENGINE_LIB)
	$(LD) name $(BINARY_FILETEST) system dos file $(OBJ_FILETEST) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Tilemap Scroll test - scrollable tilemap with file-loaded tiles
BINARY_TILESCRL = $(BINDIR_OUT)/tilescrl.exe
OBJ_TILESCRL = $(OBJDIR_DEMO)/test_tilemap_scroll.obj

tilescrl: .SYMBOLIC prebuild $(BINARY_TILESCRL)

$(OBJDIR_DEMO)/test_tilemap_scroll.obj: demos/modex_demo/src/test_tilemap_scroll.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/test_tilemap_scroll.c

$(BINARY_TILESCRL): $(OBJ_TILESCRL) $(ENGINE_LIB)
	$(LD) name $(BINARY_TILESCRL) system dos file $(OBJ_TILESCRL) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Page Flip demo - dual-page experimental architecture
BINARY_PAGEFLIP = $(BINDIR_OUT)/pageflip.exe
OBJ_PAGEFLIP = $(OBJDIR_DEMO)/shmup_pageflip.obj

pageflip: .SYMBOLIC prebuild $(BINARY_PAGEFLIP)
	-mkdir -p $(ASSETS_DST)
	-cp $(SHMUP_ASSETS)/tiles.bin $(ASSETS_DST)/TILES.BIN
	-cp $(SHMUP_ASSETS)/tiles.pal $(ASSETS_DST)/TILES.PAL
	-cp $(SHMUP_ASSETS)/stars.bin $(ASSETS_DST)/STARS.BIN
	-cp $(SHMUP_ASSETS)/stars.pal $(ASSETS_DST)/STARS.PAL

$(OBJDIR_DEMO)/shmup_pageflip.obj: demos/modex_demo/src/shmup_pageflip.c &
	engine/include/retro/modex_tilemap.h engine/include/retro/sprite_batch.h &
	engine/include/retro/pageflip_sprite.h engine/include/retro/composite_actor.h &
	engine/include/retro/composite_types.h
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/shmup_pageflip.c

$(BINARY_PAGEFLIP): $(OBJ_PAGEFLIP) $(ENGINE_LIB)
	$(LD) name $(BINARY_PAGEFLIP) system dos file $(OBJ_PAGEFLIP) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Minimal Page Flip test - just page flipping with a movable rectangle
BINARY_PFLIP = $(BINDIR_OUT)/pflip.exe
OBJ_PFLIP = $(OBJDIR_DEMO)/pageflip_minimal.obj

pflip: .SYMBOLIC prebuild $(BINARY_PFLIP)

$(OBJDIR_DEMO)/pageflip_minimal.obj: demos/modex_demo/src/pageflip_minimal.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/pageflip_minimal.c

$(BINARY_PFLIP): $(OBJ_PFLIP) $(ENGINE_LIB)
	$(LD) name $(BINARY_PFLIP) system dos file $(OBJ_PFLIP) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# 1942 demo - WWII Pacific vertical shooter
BINARY_1942 = $(BINDIR_OUT)/demo1942.exe
OBJ_1942 = $(OBJDIR_DEMO)/demo_1942.obj

demo1942: .SYMBOLIC prebuild $(BINARY_1942)

$(OBJDIR_DEMO)/demo_1942.obj: demos/modex_demo/src/demo_1942.c &
	engine/include/retro/modex_tilemap.h engine/include/retro/sprite_batch.h &
	engine/include/retro/pageflip_sprite.h engine/include/retro/composite_actor.h &
	engine/include/retro/composite_types.h engine/include/retro/shmup_collide.h &
	engine/include/retro/vram_cache.h engine/include/retro/powerup.h
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/demo_1942.c

$(BINARY_1942): $(OBJ_1942) $(ENGINE_LIB)
	$(LD) name $(BINARY_1942) system dos file $(OBJ_1942) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

clean: .SYMBOLIC
	rm -f $(OBJ_MAIN) $(BINARY_MAIN)
	rm -f $(OBJ_PARALLAX) $(BINARY_PARALLAX)
	rm -f $(OBJ_RPGDEPTH) $(BINARY_RPGDEPTH)
	rm -f $(OBJ_MODTEST) $(BINARY_MODTEST)
	rm -f $(MODTEST_ASSET)
	rm -f $(OBJ_FILETEST) $(BINARY_FILETEST) $(OBJ_TILESCRL) $(BINARY_TILESCRL)
	rm -f $(OBJ_PAGEFLIP) $(BINARY_PAGEFLIP) $(OBJ_PFLIP) $(BINARY_PFLIP)
	rm -f $(OBJ_1942) $(BINARY_1942)
