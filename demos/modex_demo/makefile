ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/modex_demo
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
SHMUP_ASSETS = demos/shmup_pack/assets
ASSETS_DST = $(BINDIR_OUT)/ASSETS
MODTEST_ASSET = $(ASSETS_DST)/MODTEST.MOD

# Main demo
BINARY_MAIN = $(BINDIR_OUT)/modex.exe
OBJ_MAIN = $(OBJDIR_DEMO)/main.obj

# Test binaries
BINARY_TEST1 = $(BINDIR_OUT)/mx_test1.exe
BINARY_TEST2 = $(BINDIR_OUT)/mx_test2.exe
BINARY_TEST3 = $(BINDIR_OUT)/mx_test3.exe
BINARY_TEST4 = $(BINDIR_OUT)/mx_test4.exe
BINARY_TEST5 = $(BINDIR_OUT)/mx_test5.exe
BINARY_TEST5B = $(BINDIR_OUT)/mx_tst5b.exe
BINARY_RUFF = $(BINDIR_OUT)/ruff.exe
BINARY_PARALLAX = $(BINDIR_OUT)/parallax.exe
BINARY_MODTEST = $(BINDIR_OUT)/modtest.exe
BINARY_RPGDEPTH = $(BINDIR_OUT)/rpgdepth.exe

OBJ_TEST1 = $(OBJDIR_DEMO)/test1_init.obj
OBJ_TEST2 = $(OBJDIR_DEMO)/test2_pixel.obj
OBJ_TEST3 = $(OBJDIR_DEMO)/test3_sprite.obj
OBJ_TEST4 = $(OBJDIR_DEMO)/test4_masked.obj
OBJ_TEST5 = $(OBJDIR_DEMO)/test5_scroll.obj
OBJ_TEST5B = $(OBJDIR_DEMO)/test5b_simple.obj
OBJ_RUFF = $(OBJDIR_DEMO)/ruff_scroll.obj
OBJ_PARALLAX = $(OBJDIR_DEMO)/parallax_demo.obj
OBJ_MODTEST = $(OBJDIR_DEMO)/mod_test.obj
OBJ_RPGDEPTH = $(OBJDIR_DEMO)/topdown_depth.obj

all: .SYMBOLIC prebuild $(BINARY_MAIN)

tests: .SYMBOLIC prebuild $(BINARY_TEST1) $(BINARY_TEST2) $(BINARY_TEST3) $(BINARY_TEST4) $(BINARY_TEST5) $(BINARY_TEST5B)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

# Main demo
$(OBJDIR_DEMO)/main.obj: demos/modex_demo/src/main.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/main.c

$(BINARY_MAIN): $(OBJ_MAIN) $(ENGINE_LIB)
	$(LD) name $(BINARY_MAIN) system dos file $(OBJ_MAIN) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Test 1: Init
$(OBJDIR_DEMO)/test1_init.obj: demos/modex_demo/src/test1_init.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/test1_init.c

$(BINARY_TEST1): $(OBJ_TEST1) $(ENGINE_LIB)
	$(LD) name $(BINARY_TEST1) system dos file $(OBJ_TEST1) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Test 2: Pixel
$(OBJDIR_DEMO)/test2_pixel.obj: demos/modex_demo/src/test2_pixel.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/test2_pixel.c

$(BINARY_TEST2): $(OBJ_TEST2) $(ENGINE_LIB)
	$(LD) name $(BINARY_TEST2) system dos file $(OBJ_TEST2) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Test 3: Sprite
$(OBJDIR_DEMO)/test3_sprite.obj: demos/modex_demo/src/test3_sprite.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/test3_sprite.c

$(BINARY_TEST3): $(OBJ_TEST3) $(ENGINE_LIB)
	$(LD) name $(BINARY_TEST3) system dos file $(OBJ_TEST3) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Test 4: Masked
$(OBJDIR_DEMO)/test4_masked.obj: demos/modex_demo/src/test4_masked.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/test4_masked.c

$(BINARY_TEST4): $(OBJ_TEST4) $(ENGINE_LIB)
	$(LD) name $(BINARY_TEST4) system dos file $(OBJ_TEST4) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Test 5: Tile Scroll
$(OBJDIR_DEMO)/test5_scroll.obj: demos/modex_demo/src/test5_scroll.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/test5_scroll.c

$(BINARY_TEST5): $(OBJ_TEST5) $(ENGINE_LIB)
	$(LD) name $(BINARY_TEST5) system dos file $(OBJ_TEST5) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Test 5b: Simplified Tile
$(OBJDIR_DEMO)/test5b_simple.obj: demos/modex_demo/src/test5b_simple.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/test5b_simple.c

$(BINARY_TEST5B): $(OBJ_TEST5B) $(ENGINE_LIB)
	$(LD) name $(BINARY_TEST5B) system dos file $(OBJ_TEST5B) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Ruff scroll demo
# Note: tile_blit functions are now in the engine library
ruff: .SYMBOLIC prebuild $(BINARY_RUFF)

$(OBJDIR_DEMO)/ruff_scroll.obj: demos/modex_demo/src/ruff_scroll.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/ruff_scroll.c

$(BINARY_RUFF): $(OBJ_RUFF) $(ENGINE_LIB)
	$(LD) name $(BINARY_RUFF) system dos file $(OBJ_RUFF) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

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

# Tilemap test - minimal tilemap validation
BINARY_TILEMAP = $(BINDIR_OUT)/tiletst.exe
OBJ_TILEMAP = $(OBJDIR_DEMO)/test_tilemap.obj

tilemap: .SYMBOLIC prebuild $(BINARY_TILEMAP)

$(OBJDIR_DEMO)/test_tilemap.obj: demos/modex_demo/src/test_tilemap.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/test_tilemap.c

$(BINARY_TILEMAP): $(OBJ_TILEMAP) $(ENGINE_LIB)
	$(LD) name $(BINARY_TILEMAP) system dos file $(OBJ_TILEMAP) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Frame demo - clean architecture reference
BINARY_FRAME = $(BINDIR_OUT)/framedmo.exe
OBJ_FRAME = $(OBJDIR_DEMO)/frame_demo.obj

frame: .SYMBOLIC prebuild $(BINARY_FRAME)

$(OBJDIR_DEMO)/frame_demo.obj: demos/modex_demo/src/frame_demo.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/frame_demo.c

$(BINARY_FRAME): $(OBJ_FRAME) $(ENGINE_LIB)
	$(LD) name $(BINARY_FRAME) system dos file $(OBJ_FRAME) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Shmup demo - vertical shoot em up
BINARY_SHMUP = $(BINDIR_OUT)/shmup.exe
OBJ_SHMUP = $(OBJDIR_DEMO)/shmup_demo.obj

shmup: .SYMBOLIC prebuild $(BINARY_SHMUP)

$(OBJDIR_DEMO)/shmup_demo.obj: demos/modex_demo/src/shmup_demo.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/shmup_demo.c

$(BINARY_SHMUP): $(OBJ_SHMUP) $(ENGINE_LIB)
	$(LD) name $(BINARY_SHMUP) system dos file $(OBJ_SHMUP) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Shmup demo 2 - vertical shoot em up with proper engine systems
BINARY_SHMUP2 = $(BINDIR_OUT)/shmup2.exe
OBJ_SHMUP2 = $(OBJDIR_DEMO)/shmup_demo2.obj

shmup2: .SYMBOLIC prebuild $(BINARY_SHMUP2)

$(OBJDIR_DEMO)/shmup_demo2.obj: demos/modex_demo/src/shmup_demo2.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/shmup_demo2.c

$(BINARY_SHMUP2): $(OBJ_SHMUP2) $(ENGINE_LIB)
	$(LD) name $(BINARY_SHMUP2) system dos file $(OBJ_SHMUP2) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

# Path test - keyframe-based path system test
BINARY_PATHTEST = $(BINDIR_OUT)/pathtst.exe
OBJ_PATHTEST = $(OBJDIR_DEMO)/path_test.obj

pathtest: .SYMBOLIC prebuild $(BINARY_PATHTEST)

$(OBJDIR_DEMO)/path_test.obj: demos/modex_demo/src/path_test.c
	$(CC) $(CFLAGS) -fo=$@ demos/modex_demo/src/path_test.c

$(BINARY_PATHTEST): $(OBJ_PATHTEST) $(ENGINE_LIB)
	$(LD) name $(BINARY_PATHTEST) system dos file $(OBJ_PATHTEST) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet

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
	cp $(SHMUP_ASSETS)/tiles.bin $(ASSETS_DST)/TILES.BIN
	cp $(SHMUP_ASSETS)/tiles.pal $(ASSETS_DST)/TILES.PAL
	cp $(SHMUP_ASSETS)/stars.bin $(ASSETS_DST)/STARS.BIN
	cp $(SHMUP_ASSETS)/stars.pal $(ASSETS_DST)/STARS.PAL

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
	rm -f $(OBJ_TEST1) $(OBJ_TEST2) $(OBJ_TEST3) $(OBJ_TEST4) $(OBJ_TEST5) $(OBJ_TEST5B)
	rm -f $(BINARY_TEST1) $(BINARY_TEST2) $(BINARY_TEST3) $(BINARY_TEST4) $(BINARY_TEST5) $(BINARY_TEST5B)
	rm -f $(OBJ_RUFF) $(BINARY_RUFF) $(OBJ_TILEMAP) $(BINARY_TILEMAP)
	rm -f $(OBJ_PARALLAX) $(BINARY_PARALLAX)
	rm -f $(OBJ_RPGDEPTH) $(BINARY_RPGDEPTH)
	rm -f $(OBJ_MODTEST) $(BINARY_MODTEST)
	rm -f $(MODTEST_ASSET)
	rm -f $(OBJ_FRAME) $(BINARY_FRAME) $(OBJ_SHMUP) $(BINARY_SHMUP)
	rm -f $(OBJ_SHMUP2) $(BINARY_SHMUP2) $(OBJ_PATHTEST) $(BINARY_PATHTEST)
	rm -f $(OBJ_FILETEST) $(BINARY_FILETEST) $(OBJ_TILESCRL) $(BINARY_TILESCRL)
	rm -f $(OBJ_PAGEFLIP) $(BINARY_PAGEFLIP) $(OBJ_PFLIP) $(BINARY_PFLIP)
	rm -f $(OBJ_1942) $(BINARY_1942)
