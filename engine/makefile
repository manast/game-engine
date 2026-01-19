ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_ENGINE = $(OBJDIR)/engine
LIB_NAME = $(LIBDIR)/retro_sprite.lib
RESPFILE = $(OBJDIR_ENGINE)/retro_sprite.rsp

OBJS = $(OBJDIR_ENGINE)/sprite_engine.obj $(OBJDIR_ENGINE)/sprite_cache.obj &
	$(OBJDIR_ENGINE)/sprite_sheet.obj $(OBJDIR_ENGINE)/vga.obj &
	$(OBJDIR_ENGINE)/debug_serial.obj $(OBJDIR_ENGINE)/debug_visual.obj &
	$(OBJDIR_ENGINE)/masked_blit.obj &
	$(OBJDIR_ENGINE)/fast_blit.obj $(OBJDIR_ENGINE)/sprite_convert.obj &
	$(OBJDIR_ENGINE)/font.obj $(OBJDIR_ENGINE)/font_blit.obj &
	$(OBJDIR_ENGINE)/tilemap.obj $(OBJDIR_ENGINE)/tilemap_cache.obj &
	$(OBJDIR_ENGINE)/tilemap_draw.obj $(OBJDIR_ENGINE)/tilemap_horizontal.obj &
	$(OBJDIR_ENGINE)/tilemap_scroll.obj $(OBJDIR_ENGINE)/tilemap_validate.obj &
	$(OBJDIR_ENGINE)/tilemap_vertical.obj $(OBJDIR_ENGINE)/overlay.obj &
	$(OBJDIR_ENGINE)/modex.obj $(OBJDIR_ENGINE)/tile_blit.obj &
	$(OBJDIR_ENGINE)/modex_scroll.obj $(OBJDIR_ENGINE)/modex_frame.obj &
	$(OBJDIR_ENGINE)/sprite_blit.obj $(OBJDIR_ENGINE)/modex_sprite.obj &
	$(OBJDIR_ENGINE)/keyboard.obj $(OBJDIR_ENGINE)/viewport.obj &
	$(OBJDIR_ENGINE)/actor.obj $(OBJDIR_ENGINE)/sprite_manager.obj &
	$(OBJDIR_ENGINE)/modex_tilemap.obj $(OBJDIR_ENGINE)/animation.obj &
	$(OBJDIR_ENGINE)/collision.obj $(OBJDIR_ENGINE)/camera.obj &
	$(OBJDIR_ENGINE)/projectile.obj $(OBJDIR_ENGINE)/entity.obj &
	$(OBJDIR_ENGINE)/level.obj $(OBJDIR_ENGINE)/palette.obj &
	$(OBJDIR_ENGINE)/modex_cache.obj $(OBJDIR_ENGINE)/vram_assets.obj &
	$(OBJDIR_ENGINE)/composite_actor.obj $(OBJDIR_ENGINE)/path.obj &
	$(OBJDIR_ENGINE)/spawn.obj $(OBJDIR_ENGINE)/sprite_batch.obj &
	$(OBJDIR_ENGINE)/sprite_batch_asm.obj

all: .SYMBOLIC prebuild $(LIB_NAME)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_ENGINE)
	-mkdir -p $(LIBDIR)

$(OBJDIR_ENGINE)/sprite_engine.obj: engine/src/sprite/sprite_engine.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/sprite/sprite_engine.c

$(OBJDIR_ENGINE)/sprite_cache.obj: engine/src/sprite/sprite_cache.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/sprite/sprite_cache.c

$(OBJDIR_ENGINE)/sprite_sheet.obj: engine/src/sprite/sprite_sheet.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/sprite/sprite_sheet.c

$(OBJDIR_ENGINE)/sprite_convert.obj: engine/src/sprite/sprite_convert.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/sprite/sprite_convert.c

$(OBJDIR_ENGINE)/vga.obj: engine/src/vga/vga.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/vga/vga.c

$(OBJDIR_ENGINE)/debug_serial.obj: engine/src/debug/debug_serial.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/debug/debug_serial.c

$(OBJDIR_ENGINE)/debug_visual.obj: engine/src/debug/debug_visual.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/debug/debug_visual.c

$(OBJDIR_ENGINE)/masked_blit.obj: engine/asm/sprite/masked_blit.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/sprite/masked_blit.asm

$(OBJDIR_ENGINE)/fast_blit.obj: engine/asm/sprite/fast_blit.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/sprite/fast_blit.asm

$(OBJDIR_ENGINE)/font.obj: engine/src/font/font.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/font/font.c

$(OBJDIR_ENGINE)/font_blit.obj: engine/asm/font/font_blit.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/font/font_blit.asm

$(OBJDIR_ENGINE)/tilemap.obj: engine/src/tilemap/tilemap.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/tilemap/tilemap.c

$(OBJDIR_ENGINE)/tilemap_cache.obj: engine/src/tilemap/tilemap_cache.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/tilemap/tilemap_cache.c

$(OBJDIR_ENGINE)/tilemap_draw.obj: engine/src/tilemap/tilemap_draw.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/tilemap/tilemap_draw.c

$(OBJDIR_ENGINE)/tilemap_horizontal.obj: engine/src/tilemap/tilemap_horizontal.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/tilemap/tilemap_horizontal.c

$(OBJDIR_ENGINE)/tilemap_scroll.obj: engine/src/tilemap/tilemap_scroll.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/tilemap/tilemap_scroll.c

$(OBJDIR_ENGINE)/tilemap_validate.obj: engine/src/tilemap/tilemap_validate.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/tilemap/tilemap_validate.c

$(OBJDIR_ENGINE)/tilemap_vertical.obj: engine/src/tilemap/tilemap_vertical.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/tilemap/tilemap_vertical.c

$(OBJDIR_ENGINE)/overlay.obj: engine/src/overlay/overlay.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/overlay/overlay.c

$(OBJDIR_ENGINE)/modex.obj: engine/src/modex/modex.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex.c

$(OBJDIR_ENGINE)/tile_blit.obj: engine/asm/modex/tile_blit.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/modex/tile_blit.asm

$(OBJDIR_ENGINE)/modex_scroll.obj: engine/src/modex/modex_scroll.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex_scroll.c

$(OBJDIR_ENGINE)/modex_frame.obj: engine/src/modex/modex_frame.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex_frame.c

$(OBJDIR_ENGINE)/sprite_blit.obj: engine/asm/modex/sprite_blit.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/modex/sprite_blit.asm

$(OBJDIR_ENGINE)/modex_sprite.obj: engine/src/modex/modex_sprite.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex_sprite.c

$(OBJDIR_ENGINE)/keyboard.obj: engine/src/input/keyboard.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/input/keyboard.c

$(OBJDIR_ENGINE)/viewport.obj: engine/src/viewport/viewport.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/viewport/viewport.c

$(OBJDIR_ENGINE)/actor.obj: engine/src/actor/actor.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/actor/actor.c

$(OBJDIR_ENGINE)/sprite_manager.obj: engine/src/sprite/sprite_manager.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/sprite/sprite_manager.c

$(OBJDIR_ENGINE)/modex_tilemap.obj: engine/src/modex/modex_tilemap.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex_tilemap.c

$(OBJDIR_ENGINE)/animation.obj: engine/src/animation/animation.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/animation/animation.c

$(OBJDIR_ENGINE)/collision.obj: engine/src/collision/collision.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/collision/collision.c

$(OBJDIR_ENGINE)/camera.obj: engine/src/camera/camera.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/camera/camera.c

$(OBJDIR_ENGINE)/projectile.obj: engine/src/projectile/projectile.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/projectile/projectile.c

$(OBJDIR_ENGINE)/entity.obj: engine/src/entity/entity.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/entity/entity.c

$(OBJDIR_ENGINE)/level.obj: engine/src/level/level.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/level/level.c

$(OBJDIR_ENGINE)/palette.obj: engine/src/palette/palette.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/palette/palette.c

$(OBJDIR_ENGINE)/modex_cache.obj: engine/src/modex/modex_cache.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex_cache.c

$(OBJDIR_ENGINE)/vram_assets.obj: engine/src/vram/vram_assets.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/vram/vram_assets.c

$(OBJDIR_ENGINE)/composite_actor.obj: engine/src/composite/composite_actor.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/composite/composite_actor.c

$(OBJDIR_ENGINE)/path.obj: engine/src/path/path.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/path/path.c

$(OBJDIR_ENGINE)/spawn.obj: engine/src/spawn/spawn.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/spawn/spawn.c

$(OBJDIR_ENGINE)/sprite_batch.obj: engine/src/sprite/sprite_batch.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/sprite/sprite_batch.c

$(OBJDIR_ENGINE)/sprite_batch_asm.obj: engine/asm/modex/sprite_batch.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/modex/sprite_batch.asm

$(LIB_NAME): $(OBJS)
	$(LIBTOOL) -q -n -b $@ $(OBJS)

clean: .SYMBOLIC
	$(RM) $(OBJS)
	$(RM) $(LIB_NAME)

ci: .SYMBOLIC all
