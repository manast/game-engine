ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_ENGINE = $(OBJDIR)/engine
LIB_NAME = $(LIBDIR)/retro_sprite.lib
RESPFILE = $(OBJDIR_ENGINE)/retro_sprite.rsp

OBJS = $(OBJDIR_ENGINE)/sprite_engine.obj $(OBJDIR_ENGINE)/sprite_cache.obj &
	$(OBJDIR_ENGINE)/sprite_sheet.obj $(OBJDIR_ENGINE)/vga.obj &
	$(OBJDIR_ENGINE)/debug_serial.obj $(OBJDIR_ENGINE)/masked_blit.obj &
	$(OBJDIR_ENGINE)/fast_blit.obj $(OBJDIR_ENGINE)/sprite_convert.obj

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

$(OBJDIR_ENGINE)/masked_blit.obj: engine/asm/sprite/masked_blit.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/sprite/masked_blit.asm

$(OBJDIR_ENGINE)/fast_blit.obj: engine/asm/sprite/fast_blit.asm
	$(NASM) $(ASMFLAGS) -o $@ engine/asm/sprite/fast_blit.asm

$(LIB_NAME): $(OBJS)
	$(LIBTOOL) -q -n -b $@ $(OBJS)

clean: .SYMBOLIC
	$(RM) $(OBJS)
	$(RM) $(LIB_NAME)

ci: .SYMBOLIC all
