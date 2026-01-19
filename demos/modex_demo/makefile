ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/modex_demo
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib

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

OBJ_TEST1 = $(OBJDIR_DEMO)/test1_init.obj
OBJ_TEST2 = $(OBJDIR_DEMO)/test2_pixel.obj
OBJ_TEST3 = $(OBJDIR_DEMO)/test3_sprite.obj
OBJ_TEST4 = $(OBJDIR_DEMO)/test4_masked.obj
OBJ_TEST5 = $(OBJDIR_DEMO)/test5_scroll.obj
OBJ_TEST5B = $(OBJDIR_DEMO)/test5b_simple.obj
OBJ_RUFF = $(OBJDIR_DEMO)/ruff_scroll.obj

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

clean: .SYMBOLIC
	rm -f $(OBJ_MAIN) $(BINARY_MAIN)
	rm -f $(OBJ_TEST1) $(OBJ_TEST2) $(OBJ_TEST3) $(OBJ_TEST4) $(OBJ_TEST5) $(OBJ_TEST5B)
	rm -f $(BINARY_TEST1) $(BINARY_TEST2) $(BINARY_TEST3) $(BINARY_TEST4) $(BINARY_TEST5) $(BINARY_TEST5B)
