; Fast planar masked blitter - 16x16 sprites using interleaved data format
; Optimized for VGA hardware bit mask with minimal overhead
;
; BUILD INCREMENTALLY - TEST EACH STEP

BITS 16

SECTION _TEXT CLASS=CODE PUBLIC ALIGN=2

; ============================================================================
; EXPORTS
; ============================================================================
GLOBAL _retro_fast_masked_blit
GLOBAL retro_fast_masked_blit_

GLOBAL _retro_vram_save_16x16
GLOBAL retro_vram_save_16x16_

GLOBAL _retro_vram_restore_16x16
GLOBAL retro_vram_restore_16x16_

; ============================================================================
; VGA CONSTANTS
; ============================================================================
VGA_SEQ_INDEX       equ 0x3C4
VGA_SEQ_DATA        equ 0x3C5
VGA_GC_INDEX        equ 0x3CE
VGA_GC_DATA         equ 0x3CF
VGA_MAP_MASK        equ 0x02
VGA_GC_MODE         equ 0x05
VGA_BIT_MASK        equ 0x08

SCREEN_STRIDE       equ 40      ; 320 pixels / 8

; ============================================================================
; FAST MASKED BLIT - Interleaved Format (MINIMAL TEST VERSION)
; ============================================================================
; void retro_fast_masked_blit(uint16_t dest_offset, 
;                             const uint8_t __far *sprite_data);
;
; Stack frame (large model, far call):
;   [bp+0]  = saved BP
;   [bp+2]  = return IP
;   [bp+4]  = return CS
;   [bp+6]  = dest_offset (word)
;   [bp+8]  = sprite_data offset (word)
;   [bp+10] = sprite_data segment (word)
; ============================================================================

retro_fast_masked_blit_:
_retro_fast_masked_blit:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    
    ; Get dest_offset into BX (while DS is still valid)
    mov bx, [bp+6]
    
    ; Setup ES = VGA segment
    mov ax, 0xA000
    mov es, ax
    
    ; Load sprite data far pointer into DS:SI
    mov si, [bp+8]          ; offset
    mov ax, [bp+10]         ; segment
    mov ds, ax
    
    ; Setup GC: index = BIT_MASK, stays set
    mov dx, VGA_GC_INDEX
    mov al, VGA_BIT_MASK
    out dx, al
    
    ; Setup Sequencer: index = MAP_MASK, stays set
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    
    ; ===== PLANE 0 =====
    mov dx, VGA_SEQ_DATA
    mov al, 0x01
    out dx, al
    
    mov di, bx              ; dest offset
    mov cx, 16              ; 16 rows
    
.plane0_row:
    ; Read mask byte 0, set bit mask
    lodsb                   ; AL = mask[0], SI++
    mov dx, VGA_GC_DATA
    out dx, al
    
    ; Read dest to fill latches, then write pixel
    mov al, [es:di]         ; latch
    lodsb                   ; AL = pixel[0], SI++
    stosb                   ; write, DI++
    
    ; Read mask byte 1, set bit mask
    lodsb                   ; AL = mask[1], SI++
    mov dx, VGA_GC_DATA
    out dx, al
    
    ; Read dest, write pixel
    mov al, [es:di]         ; latch
    lodsb                   ; AL = pixel[1], SI++
    mov [es:di], al         ; write (no auto-increment)
    
    ; Next row: DI += stride - 1 (stosb already added 1)
    add di, SCREEN_STRIDE - 1
    
    loop .plane0_row
    
    ; ===== PLANE 1 =====
    mov dx, VGA_SEQ_DATA
    mov al, 0x02
    out dx, al
    
    mov di, bx
    mov cx, 16
    
.plane1_row:
    lodsb
    mov dx, VGA_GC_DATA
    out dx, al
    mov al, [es:di]
    lodsb
    stosb
    lodsb
    mov dx, VGA_GC_DATA
    out dx, al
    mov al, [es:di]
    lodsb
    mov [es:di], al
    add di, SCREEN_STRIDE - 1
    loop .plane1_row
    
    ; ===== PLANE 2 =====
    mov dx, VGA_SEQ_DATA
    mov al, 0x04
    out dx, al
    
    mov di, bx
    mov cx, 16
    
.plane2_row:
    lodsb
    mov dx, VGA_GC_DATA
    out dx, al
    mov al, [es:di]
    lodsb
    stosb
    lodsb
    mov dx, VGA_GC_DATA
    out dx, al
    mov al, [es:di]
    lodsb
    mov [es:di], al
    add di, SCREEN_STRIDE - 1
    loop .plane2_row
    
    ; ===== PLANE 3 =====
    mov dx, VGA_SEQ_DATA
    mov al, 0x08
    out dx, al
    
    mov di, bx
    mov cx, 16
    
.plane3_row:
    lodsb
    mov dx, VGA_GC_DATA
    out dx, al
    mov al, [es:di]
    lodsb
    stosb
    lodsb
    mov dx, VGA_GC_DATA
    out dx, al
    mov al, [es:di]
    lodsb
    mov [es:di], al
    add di, SCREEN_STRIDE - 1
    loop .plane3_row
    
    ; Reset bit mask to 0xFF
    mov dx, VGA_GC_INDEX
    mov al, VGA_BIT_MASK
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0xFF
    out dx, al
    
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf                    ; FAR return for large model


; ============================================================================
; VRAM SAVE 16x16 - Write Mode 1
; ============================================================================
; void retro_vram_save_16x16(uint16_t screen_offset, uint16_t scratch_offset);
;
; Stack frame (large model):
;   [bp+6] = screen_offset (source)
;   [bp+8] = scratch_offset (destination)
; ============================================================================

retro_vram_save_16x16_:
_retro_vram_save_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push cx
    
    ; Both segments point to VGA
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; Enable all planes for write
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    mov dx, VGA_SEQ_DATA
    mov al, 0x0F
    out dx, al
    
    ; Set Write Mode 1
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x01
    out dx, al
    
    mov si, [bp+6]          ; screen offset (source)
    mov di, [bp+8]          ; scratch offset (dest)
    mov cx, 16              ; 16 rows
    
.save_row:
    movsb                   ; copy byte 0 (latches all planes)
    movsb                   ; copy byte 1
    add si, SCREEN_STRIDE - 2   ; next source row
    ; DI already advanced by 2
    loop .save_row
    
    ; Restore Write Mode 0
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x00
    out dx, al
    
    pop cx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf


; ============================================================================
; VRAM RESTORE 16x16 - Write Mode 1
; ============================================================================
; void retro_vram_restore_16x16(uint16_t scratch_offset, uint16_t screen_offset);
;
; Stack frame (large model):
;   [bp+6] = scratch_offset (source)
;   [bp+8] = screen_offset (destination)
; ============================================================================

retro_vram_restore_16x16_:
_retro_vram_restore_16x16:
    push bp
    mov bp, sp
    push ds
    push es
    push si
    push di
    push cx
    
    ; Both segments point to VGA
    mov ax, 0xA000
    mov ds, ax
    mov es, ax
    
    ; Enable all planes
    mov dx, VGA_SEQ_INDEX
    mov al, VGA_MAP_MASK
    out dx, al
    mov dx, VGA_SEQ_DATA
    mov al, 0x0F
    out dx, al
    
    ; Set Write Mode 1
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x01
    out dx, al
    
    mov si, [bp+6]          ; scratch offset (source)
    mov di, [bp+8]          ; screen offset (dest)
    mov cx, 16              ; 16 rows
    
.restore_row:
    movsb                   ; copy byte 0
    movsb                   ; copy byte 1
    add di, SCREEN_STRIDE - 2   ; next dest row
    ; SI already advanced by 2
    loop .restore_row
    
    ; Restore Write Mode 0
    mov dx, VGA_GC_INDEX
    mov al, VGA_GC_MODE
    out dx, al
    mov dx, VGA_GC_DATA
    mov al, 0x00
    out dx, al
    
    pop cx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf

