ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_ENGINE = $(OBJDIR)/engine
LIB_NAME = $(LIBDIR)/retro_sprite.lib
RESPFILE = $(OBJDIR_ENGINE)/retro_sprite.rsp

OBJS = $(OBJDIR_ENGINE)/vga.obj $(OBJDIR_ENGINE)/debug_serial.obj $(OBJDIR_ENGINE)/debug_visual.obj &
	$(OBJDIR_ENGINE)/font.obj $(OBJDIR_ENGINE)/font_blit.obj $(OBJDIR_ENGINE)/modex.obj &
	$(OBJDIR_ENGINE)/modex_surface.obj $(OBJDIR_ENGINE)/tile_blit.obj $(OBJDIR_ENGINE)/modex_band_scroller.obj &
	$(OBJDIR_ENGINE)/sprite_blit.obj $(OBJDIR_ENGINE)/modex_sprite.obj $(OBJDIR_ENGINE)/keyboard.obj &
	$(OBJDIR_ENGINE)/viewport.obj $(OBJDIR_ENGINE)/actor.obj $(OBJDIR_ENGINE)/modex_tilemap.obj &
	$(OBJDIR_ENGINE)/modex_tile_animation.obj $(OBJDIR_ENGINE)/animation.obj $(OBJDIR_ENGINE)/collision.obj &
	$(OBJDIR_ENGINE)/fast_collide.obj $(OBJDIR_ENGINE)/shmup_collide.obj $(OBJDIR_ENGINE)/camera.obj &
	$(OBJDIR_ENGINE)/projectile.obj $(OBJDIR_ENGINE)/bullet_pattern.obj $(OBJDIR_ENGINE)/entity.obj &
	$(OBJDIR_ENGINE)/powerup.obj $(OBJDIR_ENGINE)/npc.obj $(OBJDIR_ENGINE)/level.obj &
	$(OBJDIR_ENGINE)/world.obj $(OBJDIR_ENGINE)/palette.obj $(OBJDIR_ENGINE)/vram_assets.obj &
	$(OBJDIR_ENGINE)/vram_cache.obj $(OBJDIR_ENGINE)/composite_actor.obj $(OBJDIR_ENGINE)/path.obj &
	$(OBJDIR_ENGINE)/spawn.obj $(OBJDIR_ENGINE)/sprite_batch.obj $(OBJDIR_ENGINE)/sprite_batch_asm.obj &
	$(OBJDIR_ENGINE)/sprite_batch_386_asm.obj $(OBJDIR_ENGINE)/file_loader.obj $(OBJDIR_ENGINE)/cpu.obj &
	$(OBJDIR_ENGINE)/pack.obj $(OBJDIR_ENGINE)/unpack.obj &
	$(OBJDIR_ENGINE)/cpu_detect.obj $(OBJDIR_ENGINE)/compiled_sprite.obj $(OBJDIR_ENGINE)/compiled_sprite_asm.obj &
	$(OBJDIR_ENGINE)/pageflip.obj $(OBJDIR_ENGINE)/pageflip_layout.obj $(OBJDIR_ENGINE)/pageflip_sprite.obj &
	$(OBJDIR_ENGINE)/depth_scene.obj $(OBJDIR_ENGINE)/depth_sprite.obj $(OBJDIR_ENGINE)/sprite_load.obj &
	$(OBJDIR_ENGINE)/mod_player.obj $(OBJDIR_ENGINE)/mod_mixer.obj $(OBJDIR_ENGINE)/mod_tracker.obj &
	$(OBJDIR_ENGINE)/gus.obj $(OBJDIR_ENGINE)/gus_update.obj $(OBJDIR_ENGINE)/opl.obj &
	$(OBJDIR_ENGINE)/lzh.obj $(OBJDIR_ENGINE)/apack.obj $(OBJDIR_ENGINE)/a2m_loader.obj &
	$(OBJDIR_ENGINE)/a2m_player.obj $(OBJDIR_ENGINE)/pcm_stream.obj $(OBJDIR_ENGINE)/pcm_mix.obj $(OBJDIR_ENGINE)/rad_player.obj $(OBJDIR_ENGINE)/rad_file.obj $(OBJDIR_ENGINE)/splitscreen.obj &
	$(OBJDIR_ENGINE)/modex_vram.obj $(OBJDIR_ENGINE)/ring_scroll.obj $(OBJDIR_ENGINE)/ring_scroll_asm.obj $(OBJDIR_ENGINE)/line_scroll_asm.obj

all: .SYMBOLIC prebuild $(LIB_NAME)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_ENGINE)
	-mkdir -p $(LIBDIR)

$(OBJDIR_ENGINE)/sprite_load.obj: engine/src/sprite/sprite_load.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/sprite/sprite_load.c

$(OBJDIR_ENGINE)/pack.obj: engine/src/file/pack.c engine/include/retro/pack.h
	$(CC) $(CFLAGS_386) -fo=$@ engine/src/file/pack.c

$(OBJDIR_ENGINE)/unpack.obj: engine/asm/file/unpack.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/file/unpack.asm

$(OBJDIR_ENGINE)/vga.obj: engine/src/vga/vga.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/vga/vga.c

$(OBJDIR_ENGINE)/splitscreen.obj: engine/src/vga/splitscreen.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/vga/splitscreen.c

$(OBJDIR_ENGINE)/debug_serial.obj: engine/src/debug/debug_serial.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/debug/debug_serial.c

$(OBJDIR_ENGINE)/debug_visual.obj: engine/src/debug/debug_visual.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/debug/debug_visual.c

$(OBJDIR_ENGINE)/ring_scroll.obj: engine/src/modex/ring_scroll.c engine/include/retro/ring_scroll.h
	$(CC) $(CFLAGS_386) -fo=$@ engine/src/modex/ring_scroll.c

$(OBJDIR_ENGINE)/ring_scroll_asm.obj: engine/asm/modex/ring_scroll.asm engine/asm/modex/ring_layout.inc engine/asm/modex/draw_list.inc
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/modex/ring_scroll.asm

$(OBJDIR_ENGINE)/line_scroll_asm.obj: engine/asm/modex/line_scroll.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/modex/line_scroll.asm

$(OBJDIR_ENGINE)/font.obj: engine/src/font/font.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/font/font.c

$(OBJDIR_ENGINE)/font_blit.obj: engine/asm/font/font_blit.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/font/font_blit.asm

$(OBJDIR_ENGINE)/modex.obj: engine/src/modex/modex.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex.c

$(OBJDIR_ENGINE)/modex_vram.obj: engine/src/modex/modex_vram.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex_vram.c

$(OBJDIR_ENGINE)/modex_surface.obj: engine/src/modex/modex_surface.c &
	engine/include/retro/modex_surface.h engine/include/retro/modex_blit.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex_surface.c

$(OBJDIR_ENGINE)/tile_blit.obj: engine/asm/modex/tile_blit.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/modex/tile_blit.asm

$(OBJDIR_ENGINE)/modex_band_scroller.obj: &
	engine/src/modex/modex_band_scroller.c &
	engine/include/retro/modex_band_scroller.h &
	engine/include/retro/modex_blit.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex_band_scroller.c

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

$(OBJDIR_ENGINE)/modex_tilemap.obj: engine/src/modex/modex_tilemap.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex_tilemap.c

$(OBJDIR_ENGINE)/modex_tile_animation.obj: engine/src/modex/modex_tile_animation.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/modex/modex_tile_animation.c

$(OBJDIR_ENGINE)/animation.obj: engine/src/animation/animation.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/animation/animation.c

$(OBJDIR_ENGINE)/collision.obj: engine/src/collision/collision.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/collision/collision.c

$(OBJDIR_ENGINE)/fast_collide.obj: engine/src/collision/fast_collide.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/collision/fast_collide.c

$(OBJDIR_ENGINE)/shmup_collide.obj: engine/src/collision/shmup_collide.c &
	engine/include/retro/shmup_collide.h engine/include/retro/fast_collide.h &
	engine/include/retro/projectile.h engine/include/retro/spawn.h &
	engine/include/retro/composite_types.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/collision/shmup_collide.c

$(OBJDIR_ENGINE)/camera.obj: engine/src/camera/camera.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/camera/camera.c

$(OBJDIR_ENGINE)/projectile.obj: engine/src/projectile/projectile.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/projectile/projectile.c

$(OBJDIR_ENGINE)/bullet_pattern.obj: engine/src/projectile/bullet_pattern.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/projectile/bullet_pattern.c

$(OBJDIR_ENGINE)/entity.obj: engine/src/entity/entity.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/entity/entity.c

$(OBJDIR_ENGINE)/powerup.obj: engine/src/entity/powerup.c engine/include/retro/powerup.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/entity/powerup.c

$(OBJDIR_ENGINE)/npc.obj: engine/src/entity/npc.c &
	engine/include/retro/npc.h engine/include/retro/path.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/entity/npc.c

$(OBJDIR_ENGINE)/level.obj: engine/src/level/level.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/level/level.c

$(OBJDIR_ENGINE)/world.obj: engine/src/world/world.c &
	engine/include/retro/world.h engine/include/retro/level.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/world/world.c

$(OBJDIR_ENGINE)/palette.obj: engine/src/palette/palette.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/palette/palette.c

$(OBJDIR_ENGINE)/vram_assets.obj: engine/src/vram/vram_assets.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/vram/vram_assets.c

$(OBJDIR_ENGINE)/vram_cache.obj: engine/src/vram/vram_cache.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/vram/vram_cache.c

$(OBJDIR_ENGINE)/composite_actor.obj: engine/src/composite/composite_actor.c &
	engine/include/retro/composite_actor.h engine/include/retro/composite_types.h &
	engine/include/retro/sprite_batch.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/composite/composite_actor.c

$(OBJDIR_ENGINE)/path.obj: engine/src/path/path.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/path/path.c

$(OBJDIR_ENGINE)/spawn.obj: engine/src/spawn/spawn.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/spawn/spawn.c

$(OBJDIR_ENGINE)/sprite_batch.obj: engine/src/sprite/sprite_batch.c &
	engine/include/retro/sprite_batch.h engine/include/retro/modex_blit.h &
	engine/include/retro/modex_sprite_blit.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/sprite/sprite_batch.c

$(OBJDIR_ENGINE)/sprite_batch_asm.obj: engine/asm/modex/sprite_batch.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/modex/sprite_batch.asm

$(OBJDIR_ENGINE)/sprite_batch_386_asm.obj: engine/asm/modex/sprite_batch_386.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/modex/sprite_batch_386.asm

$(OBJDIR_ENGINE)/cpu.obj: engine/src/cpu/cpu.c engine/include/retro/cpu.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/cpu/cpu.c

$(OBJDIR_ENGINE)/cpu_detect.obj: engine/asm/cpu/cpu_detect.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/cpu/cpu_detect.asm

$(OBJDIR_ENGINE)/file_loader.obj: engine/src/file/file_loader.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/file/file_loader.c

$(OBJDIR_ENGINE)/compiled_sprite.obj: engine/src/sprite/compiled_sprite.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/sprite/compiled_sprite.c

$(OBJDIR_ENGINE)/compiled_sprite_asm.obj: engine/asm/modex/compiled_sprite.asm engine/asm/modex/draw_list.inc
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/modex/compiled_sprite.asm

$(OBJDIR_ENGINE)/pageflip.obj: engine/src/pageflip/pageflip.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/pageflip/pageflip.c

$(OBJDIR_ENGINE)/pageflip_layout.obj: engine/src/pageflip/pageflip_layout.c &
	engine/include/retro/pageflip.h engine/include/retro/vram_cache.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/pageflip/pageflip_layout.c

$(OBJDIR_ENGINE)/pageflip_sprite.obj: engine/src/sprite/pageflip_sprite.c &
	engine/include/retro/pageflip_sprite.h engine/include/retro/sprite_batch.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/sprite/pageflip_sprite.c

$(OBJDIR_ENGINE)/depth_scene.obj: engine/src/render/depth_scene.c &
	engine/include/retro/depth_scene.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/render/depth_scene.c

$(OBJDIR_ENGINE)/depth_sprite.obj: engine/src/render/depth_sprite.c &
	engine/include/retro/depth_sprite.h engine/include/retro/depth_scene.h &
	engine/include/retro/pageflip_sprite.h engine/include/retro/sprite_batch.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/render/depth_sprite.c

$(OBJDIR_ENGINE)/mod_player.obj: engine/src/audio/mod_player.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/audio/mod_player.c

$(OBJDIR_ENGINE)/mod_mixer.obj: engine/asm/audio/mod_mixer.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/audio/mod_mixer.asm

$(OBJDIR_ENGINE)/mod_tracker.obj: engine/asm/audio/mod_tracker.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/audio/mod_tracker.asm

$(OBJDIR_ENGINE)/gus.obj: engine/src/audio/gus.c engine/include/retro/gus.h
	$(CC) $(CFLAGS) -zu -fo=$@ engine/src/audio/gus.c

$(OBJDIR_ENGINE)/gus_update.obj: engine/asm/audio/gus_update.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/audio/gus_update.asm

$(OBJDIR_ENGINE)/opl.obj: engine/src/audio/opl.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/audio/opl.c

$(OBJDIR_ENGINE)/lzh.obj: engine/src/audio/lzh.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/audio/lzh.c

$(OBJDIR_ENGINE)/apack.obj: engine/src/audio/apack.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/audio/apack.c

$(OBJDIR_ENGINE)/a2m_loader.obj: engine/src/audio/a2m_loader.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/audio/a2m_loader.c

$(OBJDIR_ENGINE)/a2m_player.obj: engine/src/audio/a2m_player.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/audio/a2m_player.c

$(OBJDIR_ENGINE)/pcm_stream.obj: engine/src/audio/pcm_stream.c engine/include/retro/pcm_stream.h
	$(CC) $(CFLAGS) -fo=$@ engine/src/audio/pcm_stream.c

$(OBJDIR_ENGINE)/pcm_mix.obj: engine/asm/audio/pcm_mix.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/audio/pcm_mix.asm

$(OBJDIR_ENGINE)/rad_player.obj: engine/src/audio/rad_player.c
	$(CC) $(CFLAGS_FAST) -fo=$@ engine/src/audio/rad_player.c

$(OBJDIR_ENGINE)/rad_file.obj: engine/src/audio/rad_file.c
	$(CC) $(CFLAGS) -fo=$@ engine/src/audio/rad_file.c

$(LIB_NAME): $(OBJS)
	$(LIBTOOL) -q -n -b $@ $(OBJS)

clean: .SYMBOLIC
	$(RM) $(OBJDIR)/engine/pan_ring.obj $(OBJDIR)/engine/pan_asm.obj
	$(RM) $(OBJS)
	$(RM) $(LIB_NAME)

ci: .SYMBOLIC all
