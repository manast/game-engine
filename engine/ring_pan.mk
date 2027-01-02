# Optional taller build. Link these objects before the regular library.
# Every caller using the ring must have the same RETRO_RING_MAX_ROWS.
PAN_ROWS = 252
PAN_OBJS = $(OBJDIR)/engine/pan_ring.obj $(OBJDIR)/engine/pan_asm.obj

$(OBJDIR)/engine/pan_ring.obj: engine/src/modex/ring_scroll.c engine/include/retro/ring_scroll.h
	$(CC) $(CFLAGS_386) -dRETRO_RING_MAX_ROWS=$(PAN_ROWS) -fo=$@ engine/src/modex/ring_scroll.c

$(OBJDIR)/engine/pan_asm.obj: engine/asm/modex/ring_scroll.asm engine/asm/modex/ring_layout.inc engine/asm/modex/draw_list.inc
	$(NASM) $(ASMFLAGS) -DRETRO_RING_MAX_ROWS=$(PAN_ROWS) -o $@ engine/asm/modex/ring_scroll.asm
